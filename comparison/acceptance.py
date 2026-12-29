"""Private cross-platform runner. Nothing from this directory ships in the CLI."""
from pathlib import Path
import tempfile, os, sys, shutil, secrets, subprocess, http.client

root = Path(__file__).resolve().parents[1]
t = Path(sys.argv[1]).resolve()
win = os.name == 'nt'
suffix = '.exe' if win else ''
def run(*cmd, expect=True, data=None, env=None):
    p = subprocess.run(cmd, capture_output=True, input=data, timeout=45, env=env)
    if (p.returncode == 0) != expect:
        raise RuntimeError(f'{cmd} exit {p.returncode}: {p.stderr[:500]!r}')
    return p.stdout.replace(b'\r\n', b'\n')
def eq(actual, reference):
    if actual != reference: raise RuntimeError(f'{actual[:250]!r} differs from {reference[:250]!r}')
def build(src, mode):
    if mode=='run': return [t,'run',src]
    dest=tmp/(src.stem+' '+mode+suffix)
    run(t,'build',src,*(['--target','c11'] if mode=='c11' else []),'-o',dest)
    return [dest]
def write(name, data):
    p=tmp/(name+'.titus')
    p.write_text(data,encoding='utf-8')
    return p
def report(text): print(text, flush=True)

for mode in ('run','direct','c11'):
    with tempfile.TemporaryDirectory(prefix='titus tests ') as wd:
        tmp=Path(wd)
        for sample,expected in [('propagate',(root/'selfhost/tests/expected/propagate.txt').read_bytes()),('compress',b'zlib ok\n'),('batch',b'batch passed\n')]:
            eq(run(*build(root/f'selfhost/tests/{sample}.titus',mode)),expected)
        report(f'{mode} function recovery, zlib, batch signing, verification, encryption, decryption OK')
        for src in (root/'titus/apps/database').iterdir():
            if src.name in ('import.titus','list.titus','items.csv'):shutil.copyfile(src,tmp/src.name)
        imp=build(tmp/'import.titus',mode)
        ls=build(tmp/'list.titus',mode)
        run(*imp)
        eq(run(*ls),'1 | Carnet, A5 × 2\n2 | O\'Neil × 4\n3 | 東京 × 1\n'.encode())
        run(*imp)
        if not (tmp/'stock.db').stat().st_size: raise ValueError('empty disk database')
        report(f'{mode} two-process persistent SQLite OK')
        for name in ('save','load'): shutil.copyfile(root/f'examples/{name}.titus',tmp/f'{name}.titus')
        create=build(tmp/'save.titus',mode)
        load=build(tmp/'load.titus',mode)
        pw=secrets.token_hex(32)
        env=dict(os.environ,TITUS_KEY_PASSWORD=pw)
        run(*create,env=env)
        run(*create,env=env,expect=False)
        run(*load,env=dict(env,TITUS_KEY_PASSWORD=secrets.token_hex(32)),expect=False)
        if not win:
            passwd=tmp/'secret'
            passwd.touch(mode=0o600)
            passwd.write_text(pw+'\n')
            env2=dict(os.environ,TITUS_KEY_PASSWORD_FILE=str(passwd))
            run(*load,env=dict(env2,TITUS_KEY_PASSWORD=pw),expect=False)
            passwd.chmod(0o644)
            run(*load,env=env2,expect=False)
            passwd.chmod(0o600)
            link=tmp/'linked'
            link.symlink_to(passwd)
            run(*load,env=dict(env2,TITUS_KEY_PASSWORD_FILE=str(link)),expect=False)
            env=env2
        eq(run(*load,env=env),b'True\n')
        report(f'{mode} encrypted keys saved, exclusive create, wrong password rejected, reload OK')
        server=write('server',(root/'titus/apps/api/server.titus').read_text().replace(':8765',':0').replace('handle, 0)','handle, 3)'))
        with subprocess.Popen(build(server,mode),stdout=subprocess.PIPE,stderr=subprocess.PIPE) as proc:
            try:
                line=proc.stdout.readline().strip()
                if not line.startswith(b'TITUS API http://127.0.0.1:'):raise ValueError((line,proc.stderr.read(300)))
                port=int(line.split(b':')[-1])
                client=write('client',(root/'titus/apps/api/client.titus').read_text().replace(':8765',':'+str(port)))
                response=run(*build(client,mode))
                if b'Carnet' not in response or b'ready' not in response:raise ValueError(response[:500])
                if proc.wait(timeout=10):raise RuntimeError(proc.stderr.read(300))
            finally:
                if proc.poll() is None:proc.kill()
        report(f'{mode} ephemeral API, POST, two concurrent GETs OK')
        if mode!='run':continue
        one=write('one','print "first"\n')
        two=write('two','print "second"\n')
        eq(run(t,'parallel','-j','2',one,two,one),b'first\nsecond\nfirst\n')
        eq(run(t,'parallel','-j','2',one,tmp/'import.titus',expect=False),b'')
        eq(run(t,'play',data=b'print 7 * 3\n'),b'21\n')
        for case in (b'allow database "disk.db"\nx = database("disk.db")\n',b'use x\nprint 1\n'):
            run(t,'play',data=case,expect=False)
        report('play and ordered parallel workers, rejects disk grants OK')
        large=write('large','print len("'+('x'*2200000)+'")\n')
        eq(run(*build(large,'direct')),b'2200000\n')
        report('direct executable with a 2,200,000-byte literal OK')
