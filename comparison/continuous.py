"""Loopback shop, signed requests and persistent receipts. Private test only."""
import argparse
from contextlib import closing
from http.client import HTTPConnection
import json
import os
from pathlib import Path
import random
import sqlite3
import subprocess
import tempfile
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
SUFFIX = '.exe' if os.name == 'nt' else ''
GENERATOR = '''allow write "buyer.pub"
type Order
  shop: text
  id: text
  sku: text
  qty: number
type Envelope
  payload: text
  proof: text
buyer = signing_keys()
write_text("buyer.pub", buyer.public)
messages = []
for each i in range(0, COUNT)
  append(messages, json_text(Order("stationery-v1", text(i), "A5", 2)))
append(messages, json_text(Order("stationery-v1", "0", "A5", 3)))
proofs = sign_many(messages, buyer.private, 4)
for each index in range(0, len(messages))
  print json_text(Envelope(messages[index], proofs[index]))
'''

def build(cli, folder, name, source):
    src = folder / (name + '.titus')
    src.write_text(source, encoding='utf-8')
    exe = folder / (name + SUFFIX)
    subprocess.run([cli, 'build', src, '-o', exe], check=True, timeout=30)
    return exe

def post(port, body, expected, status=200):
    with closing(HTTPConnection('127.0.0.1', port, timeout=10)) as conn:
        conn.request('POST', '/orders', body, {'Content-Type':'application/json'})
        response = conn.getresponse()
        data = response.read()
        if response.status != status or json.loads(data) != expected:
            raise ValueError(f'Unexpected HTTP {response.status}, expected {status} {expected}')

def serve(exe, packets, n, restart=False):
    with subprocess.Popen([exe], stdout=subprocess.PIPE) as proc:
        try:
            address = proc.stdout.readline().strip()
            if not address.startswith(b'TITUS API http://127.0.0.1:'):
                raise ValueError('Missing local server address')
            port = int(address.split(b':')[-1])
            if restart:
                post(port, packets[0], 'replay')
            else:
                start = perf_counter_ns()
                for body in packets[:n]:
                    post(port, body, 'applied')
                    post(port, body, 'replay')
                elapsed = perf_counter_ns() - start
                bad = json.loads(packets[0])
                bad['payload'] = json.loads(packets[-1])['payload']
                post(port, json.dumps(bad).encode(), 'invalid signature', 403)
                post(port, packets[-1], 'order conflict or invalid request', 409)
            if proc.wait(timeout=15):
                raise ValueError('Shop failed to exit cleanly')
        finally:
            if proc.poll() is None:
                proc.kill()
    if not restart:
        return elapsed

def check(db, n):
    with closing(sqlite3.connect(db.as_uri()+'?mode=ro', uri=True)) as con:
        sales = con.execute('select count(*),sum(qty),sum(total) from orders').fetchone()
        units = con.execute("select units from products where sku='A5'").fetchone()
        receipts = con.execute('select count(*) from __titus_once_v1').fetchone()
        if sales != (n, 2*n, 1300*n) or units != (0,) or receipts != (n,):
            raise ValueError((sales, units, receipts))

def measure(current, reference=None, n=32, rounds=1):
    if not 1 <= n <= 20000 or not 1 <= rounds <= 101:
        raise ValueError('Expected 1..20000 orders and 1..101 rounds')
    original = (ROOT / 'titus/apps/shop/server.titus').read_text(encoding='utf-8')
    server = original.replace(':8765', ':0').replace('650, 10)', f'650, {2*n})')
    rng = random.Random(1314)
    with tempfile.TemporaryDirectory(prefix='signed shop ') as wd:
        folder = Path(wd).resolve()
        generator = build(current, folder, 'prepare', GENERATOR.replace('COUNT', str(n)))
        packets = subprocess.check_output([generator],timeout=60).splitlines()
        if len(packets)!=n+1:
            raise ValueError('Missing signed packets')
        variants = [('current',current)]
        if reference:
            variants.append(('reference',reference))
        binaries = {}
        for label,cli in variants:
            for count in (2*n+2,1):
                source = server.replace('handle, 0)', f'handle, {count})')
                binaries[label,count] = build(cli,folder,f'{label}-{count}',source)
        db = folder/'shop.db'
        for trial in range(0 if reference else 1, rounds+1):
            rng.shuffle(variants)
            for position,(label,_) in enumerate(variants,1):
                db.unlink(missing_ok=True)
                ns = serve(binaries[label,2*n+2],packets,n)
                check(db,n)
                serve(binaries[label,1],packets,n,restart=True)
                check(db,n)
                if trial:
                    print('http',trial,position,label,n,ns,sep='\t',flush=True)
        print(f'Checked {n} sales, {n} retries, HTTP 403 and 409, restart and stock per trial')

if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('compiler',type=Path)
    args.add_argument('--reference',type=Path)
    args.add_argument('--orders',type=int,default=128)
    args.add_argument('--rounds',type=int,default=9)
    a = args.parse_args()
    measure(a.compiler.resolve(),a.reference.resolve() if a.reference else None,a.orders,a.rounds)
