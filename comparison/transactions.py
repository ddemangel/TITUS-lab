"""Fresh-process latency and sequential transactions without any batch API."""
import argparse
from pathlib import Path
import os
import random
import secrets
import subprocess
import tempfile
from time import perf_counter_ns

from continuous import ROOT, build

SEAL = '''recipient = encryption_keys()
accepted = 0
for each index in range(0, 512)
  msg = "42 | 2 carnets | " + text(index)
  box = encrypt(msg, recipient.public)
  ensure(decrypt(box, recipient.private) == msg, "envelope mismatch")
  accepted = accepted + 1
print accepted
'''
CREATE = '''allow key "recipient.pem"
allow write "packet.txt"
allow write "sign.txt"
allow write "public.txt"
a = signing_keys()
r = encryption_keys()
save_key("recipient.pem", r.private)
msg = "TITUS | 1480 | 東京"
write_text("packet.txt", encrypt(msg, r.public))
write_text("sign.txt", sign(msg, a.private))
write_text("public.txt", a.public)
'''
OPEN = '''allow key "recipient.pem"
allow read "packet.txt"
allow read "sign.txt"
allow read "public.txt"
r = load_encryption_keys("recipient.pem")
msg = decrypt(read_text("packet.txt"), r.private)
proof = read_text("sign.txt")
public = read_text("public.txt")
ensure(verify(msg, proof, public), "bad signature")
ensure(not verify(msg + "0", proof, public), "modified signature")
print msg
'''


def interoperability(current, reference):
    for sender, receiver in ((current,reference),(reference,current)):
        with tempfile.TemporaryDirectory(prefix='order interop ') as wd:
            folder = Path(wd).resolve()
            env = dict(os.environ, TITUS_KEY_PASSWORD=secrets.token_hex(32))
            env.pop('TITUS_KEY_PASSWORD_FILE',None)
            send = build(sender,folder,'send',CREATE)
            read = build(receiver,folder,'receive',OPEN)
            subprocess.run([send],check=True,env=env,timeout=30)
            msg = subprocess.check_output([read],env=env,timeout=30)
            if msg.decode('utf-8').strip()!='TITUS | 1480 | 東京':
                raise RuntimeError('wrong signed plaintext')


def run(current,reference,rounds):
    if not 1 <= rounds <= 201:
        raise ValueError('invalid trial count')
    interoperability(current,reference)
    rng = random.Random(1415)
    files = ROOT/'bench'
    cases = [('orders',1,(files/'orders.titus').read_text(encoding='utf-8'),b'REFUS | 42 | 20 carnets\n1\n42 | 2 carnets\n'),
             ('session',128,(files/'session.titus').read_text(encoding='utf-8'),b'128\n'),
             ('seal',512,SEAL,b'512\n')]
    # Each order also gets a distinct signed and encrypted 128 KiB attachment.
    # Construct at runtime outside the order loop to keep the executable small.
    large=cases[1][2].replace("range(0, 128)","range(0, 32)")
    large=large.replace("accepted = 0", 'doc = "0123456789abcdef"\nfor each k in range(0, 13)\n  doc = doc + doc\nensure(len(doc) == 131072, "bad size")\naccepted = 0')
    large=large.replace(' + text(index)', ' + text(index) + doc')
    cases.append(('attachment',32,large,b'32\n'))
    with tempfile.TemporaryDirectory(prefix='single orders ') as wd:
        folder = Path(wd).resolve()
        builds = [('current',current),('reference',reference)]
        executables = {(label,name):build(cli,folder,label+name,source)
                       for label,cli in builds for name,_,source,_ in cases}
        print('case\ttrial\tposition\tbuild\tcount\telapsed_ns\tns_per_item')
        for trial in range(0,rounds+1):
            rng.shuffle(cases)
            for name,count,source,expected in cases:
                rng.shuffle(builds)
                for position,(label,_) in enumerate(builds,1):
                    start = perf_counter_ns()
                    out = subprocess.check_output([executables[label,name]],timeout=45)
                    elapsed = perf_counter_ns()-start
                    if out.replace(b'\r\n',b'\n')!=expected:
                        raise RuntimeError(f'{name} had unexpected output {out[:100]!r}')
                    if trial:
                        print(name,trial,position,label,count,elapsed,round(elapsed/count),sep='\t',flush=True)


if __name__=='__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('compiler',type=Path)
    args.add_argument('--reference',type=Path,required=True)
    args.add_argument('--rounds',type=int,default=31)
    a = args.parse_args()
    run(a.compiler.resolve(),a.reference.resolve(),a.rounds)
