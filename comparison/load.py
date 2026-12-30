"""Concurrent signed shop. Time individual verified HTTP calls, never key generation."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from math import ceil
import json
import os
from pathlib import Path
import random
import sqlite3
import subprocess
import tempfile
import threading
from time import perf_counter_ns

from continuous import ROOT, GENERATOR, build, post, serve, check


def resident_kib(pid):
    try:
        for line in Path(f'/proc/{pid}/status').read_text().splitlines():
            if line.startswith('VmRSS:'):
                return int(line.split()[1])
    except OSError:
        pass
    return ''


def run_trial(exe, packets, n, clients, wal, probe, deliveries=2, monitor=False):
    env = dict(os.environ)
    if wal:
        env['TITUS_SQLITE_JOURNAL'] = 'wal'
    db = exe.parent/'shop.db'
    with subprocess.Popen([exe], stdout=subprocess.PIPE, env=env) as proc:
        try:
            address = proc.stdout.readline().strip()
            if not address.startswith(b'TITUS API http://127.0.0.1:'):
                raise RuntimeError('Shop failed to start')
            port = int(address.split(b':')[-1])
            samples = []
            stop = threading.Event()
            def sample():
                while not stop.wait(1):
                    samples.append((perf_counter_ns()-start,resident_kib(proc.pid)))
            def sender(index):
                rows = []
                for i in range(index, n, clients):
                    for k in range(deliveries):
                        tag = 'applied' if k==0 else 'replay'
                        t = perf_counter_ns()
                        post(port, packets[i], tag)
                        done = perf_counter_ns()
                        rows.append((done, done-t, tag))
                return rows
            with ThreadPoolExecutor(max_workers=clients) as workers:
                start = perf_counter_ns()
                if monitor:
                    sampler = threading.Thread(target=sample)
                    sampler.start()
                try:
                    rows = sorted(row for group in workers.map(sender, range(clients)) for row in group)
                finally:
                    if monitor:
                        stop.set()
                        sampler.join()
            if len(rows) != deliveries*n:
                raise RuntimeError('missing results')
            if probe:
                # The server must recognize a receipt even while a second
                # connection holds the writer slot. The probe is not timed.
                with closing(sqlite3.connect(db)) as con:
                    con.execute('BEGIN IMMEDIATE')
                    post(port, packets[0], 'replay')
                    con.rollback()
            bad = json.loads(packets[0])
            bad['payload'] = json.loads(packets[-1])['payload']
            post(port, json.dumps(bad).encode(), 'invalid signature', 403)
            post(port, packets[-1], 'order conflict or invalid request', 409)
            if proc.wait(timeout=15):
                raise RuntimeError('server failed to exit')
        finally:
            if proc.poll() is None:
                proc.kill()
    with closing(sqlite3.connect(db.as_uri()+'?mode=ro', uri=True)) as con:
        mode = con.execute('PRAGMA journal_mode').fetchone()[0]
        if mode != ('wal' if wal else 'delete'):
            raise RuntimeError('Unexpected journal mode '+mode)
        if con.execute('PRAGMA quick_check').fetchone() != ('ok',):
            raise RuntimeError('SQLite quick_check failed')
    return start, rows, samples


def summary(start, rows):
    ns = rows[-1][0] - start
    def quantile(q,tag=None):
        data = sorted(r[1] for r in rows if not tag or r[2]==tag)
        return data[ceil(len(data)*q)-1] if data else ''
    return (len(rows), ns, round(1e9*len(rows)/ns, 2),
            quantile(.50),quantile(.95),quantile(.99),quantile(.50,'applied'),quantile(.50,'replay'))


def measure(cli, reference, n, clients, rounds, windows, deliveries=2, wal_only=False, memory=None):
    if not (4 <= n <= 20000 and 1 <= clients <= min(n,16) and 1 <= rounds <= 101 and 1 <= windows <= n and 2 <= deliveries and n*deliveries <= 99997):
        raise ValueError('invalid workload')
    if 'TITUS_SQLITE_JOURNAL' in os.environ:
        raise ValueError('unset TITUS_SQLITE_JOURNAL before comparing modes')
    original = (ROOT / 'titus/apps/shop/server.titus').read_text(encoding='utf-8')
    code = original.replace(':8765', ':0').replace('650, 10)', f'650, {2*n})')
    rng = random.Random(1414)
    with tempfile.TemporaryDirectory(prefix='signed shop ') as wd:
        folder = Path(wd).resolve()
        gen = build(cli, folder, 'prepare', GENERATOR.replace('COUNT', str(n)))
        packets = subprocess.check_output([gen],timeout=180).splitlines()
        if len(packets)!=n+1:
            raise RuntimeError('missing signed packets')
        variants = [('current',cli,False),('current-wal',cli,True)]
        if reference:
            variants.append(('reference',reference,False))
        if wal_only:
            variants = [('current-wal',cli,True)]
        bins = {}
        for label,compiler,wal in variants:
            path = folder / label
            path.mkdir()
            (path/'buyer.pub').write_bytes((folder/'buyer.pub').read_bytes())
            count = deliveries*n + 2 + int(label!='reference')
            bins[label] = tuple(build(compiler,path,'shop'+str(i),code.replace('handle, 0)', f'handle, {i})'))
                                for i in (count,1))
        print('trial\tposition\tbuild\tclients\twindow\trequests\telapsed_ns\trps\tp50_ns\tp95_ns\tp99_ns\tapply_p50_ns\treplay_p50_ns')
        for trial in range(1, rounds+1):
            rng.shuffle(variants)
            for position,(label,compiler,wal) in enumerate(variants,1):
                exe, restart = bins[label]
                db = exe.parent/'shop.db'
                for path in exe.parent.glob('shop.db*'):
                    path.unlink()
                start, rows, samples = run_trial(exe,packets,n,clients,wal,label!='reference',deliveries,memory is not None)
                if memory is not None:
                    with memory.open('a', encoding='utf-8') as f:
                        for when,kib in samples:
                            print(trial,label,when,kib,sep='\t',file=f)
                check(db,n)
                serve(restart,packets,n,restart=True)
                check(db,n)
                print(trial,position,label,clients,'all',*summary(start,rows),sep='\t',flush=True)
                if windows > 1:
                    for part in range(windows):
                        lo,hi = len(rows)*part//windows,len(rows)*(part+1)//windows
                        print(trial,position,label,clients,part+1,*summary(start if not lo else rows[lo-1][0],rows[lo:hi]),sep='\t',flush=True)


if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('compiler',type=Path)
    args.add_argument('--reference',type=Path)
    args.add_argument('--orders',type=int,default=128)
    args.add_argument('--clients',type=int,default=4)
    args.add_argument('--rounds',type=int,default=1)
    args.add_argument('--windows',type=int,default=1)
    args.add_argument('--deliveries',type=int,default=2)
    args.add_argument('--wal-only',action='store_true')
    args.add_argument('--memory',type=Path,help='New Linux RSS samples file, once per second')
    a = args.parse_args()
    if a.memory:
        with a.memory.open('x',encoding='utf-8') as f:
            print('trial\tbuild\telapsed_ns\trss_kib',file=f)
    measure(a.compiler.resolve(),a.reference.resolve() if a.reference else None,a.orders,a.clients,a.rounds,a.windows,a.deliveries,a.wal_only,a.memory)
