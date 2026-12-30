"""Private cross-platform runner. Nothing from this directory ships in the CLI."""
from pathlib import Path
import tempfile, os, sys, shutil, secrets, subprocess, http.client, json
from continuous import measure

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

for name in ['orders','batch','shop','database','api','stream']:
    result=run(t,'demo',name)
    if not result:raise RuntimeError('Empty demo '+name)
    if name=='shop':
        lines=result.decode().splitlines()
        if lines.count('applied')!=1 or lines.count('replay')!=2 or lines[-1]!='8' or b'HTTP 403' not in result or b'HTTP 409' not in result:
            raise RuntimeError(result[:500])
    report(f'Integrated {name} demo OK')

for mode in ('run','direct','c11'):
    with tempfile.TemporaryDirectory(prefix='titus tests ') as wd:
        tmp=Path(wd)
        for sample,expected in [('dynamic',(root/'selfhost/tests/expected/dynamic.txt').read_bytes()),('reduction',(root/'selfhost/tests/expected/reduction.txt').read_bytes()),('values',(root/'selfhost/tests/expected/values.txt').read_bytes()),('propagate',(root/'selfhost/tests/expected/propagate.txt').read_bytes()),('compress',b'zlib ok\n'),('batch',b'batch passed\n')]:
            eq(run(*build(root/f'selfhost/tests/{sample}.titus',mode)),expected)
        report(f'{mode} checked sums, function recovery, zlib, batch signing, verification, encryption, decryption OK')
        # Exercise plain text, escape boundaries, surrogate pairs and
        # rejection of invalid input on the same JSON path as the shop.
        payloads = ["", "café", "東京", "📚", "x"*6618, "one\ttwo\nthree",
                    "a"+chr(92)+'"b', "é"*4096+chr(92)+"fin", chr(1)+chr(31)]
        valid = [json.dumps({"value":v}, ensure_ascii=escape)
                 for escape in (True,False) for v in payloads]
        rejected = ['"unterminated', '"raw'+chr(1)+'"', r'"\uD800"', r'"\uDC00"',
                    r'"\q"', r'{"k":true,"\u006b":false}', '["a"]more', '"a'+chr(92)]
        (tmp/'valid.txt').write_bytes('\n'.join(valid).encode())
        (tmp/'bad.txt').write_bytes('\n'.join(rejected).encode())
        sample = write('jsoncheck', '''allow read "valid.txt"
allow read "bad.txt"
for each line in read_lines("valid.txt")
  data = json_parse(line)
  print json_text(data.value)
for each bad in read_lines("bad.txt")
  try
    print json_parse(bad)
  catch issue
    print "rejected"
''')
        lines = run(*build(sample,mode)).splitlines()
        if [json.loads(v) for v in lines[:len(valid)]] != payloads*2 or lines[len(valid):] != [b'rejected']*len(rejected):
            raise ValueError('JSON round trip or rejection changed')
        report(f'{mode} 18 JSON strings and eight malformed inputs checked')
        # Check that recovery does not mutate earlier objects or truncate a file.
        (tmp/'corrupt.txt').write_bytes(b'\xff')
        (tmp/'keys.txt').write_bytes('clé "é"\n東京\npath\\tail\n'.encode('utf-8'))
        sample=write('recoverio', '''allow read "keys.txt"
allow read "corrupt.txt"
allow read "missing.txt"
allow write "keys.txt"
function missing()
  return read_text("missing.txt")
for each k in read_lines("keys.txt")
  original = put(object(), k, "yes")
  ensure(text(original[k]) == "yes", "escaped key")
  ensure(keys(original)[0] == k, "different key")
  ensure(len(remove(original,k)) == 0, "could not delete")
  ensure(has_key(original,k), "mutated")
try
  print missing()
catch issue
  print "missing"
try
  print read_text("corrupt.txt")
catch issue
  print "utf8"
try
  write_text("keys.txt", "overwrite")
catch issue
  print "exclusive"
print len(read_lines("keys.txt"))
''')
        eq(run(*build(sample,mode)),b'missing\nutf8\nexclusive\n3\n')
        sample=write('origins','''allow network "http://127.0.0.1:8555"
url = "https://127.0.0.1:8555/"
try
  print get_json(url)
catch e
  print e
''')
        if b'permission denied for network origin' not in run(*build(sample,mode)):
            raise ValueError('dynamic origin was not checked')
        report(f'{mode} invalid and absent files, exclusive writes, escaped keys, dynamic origins OK')
        for src in (root/'titus/apps/database').iterdir():
            if src.name in ('import.titus','list.titus','items.csv'):shutil.copyfile(src,tmp/src.name)
        imp=build(tmp/'import.titus',mode)
        ls=build(tmp/'list.titus',mode)
        run(*imp)
        eq(run(*ls),'1 | Carnet, A5 × 2\n2 | O\'Neil × 4\n3 | 東京 × 1\n'.encode())
        run(*imp)
        if not (tmp/'stock.db').stat().st_size: raise ValueError('empty disk database')
        report(f'{mode} two-process persistent SQLite OK')
        if mode=='run':
            snapshot=tmp/'snapshot.db'
            backup=(tmp/'stock.db').read_bytes()
            snapshot.write_bytes(backup)
            eq(run(t,'check',tmp/'import.titus','--against',snapshot),b'OK\n')
            changed=write('changed',(tmp/'import.titus').read_text().replace('name TEXT','name INTEGER'))
            run(t,'check',changed,'--against',snapshot,'--json',expect=False)
            run(t,'check',tmp/'import.titus','--against',tmp/'absent.db',expect=False)
            if (tmp/'absent.db').exists() or snapshot.read_bytes()!=backup:raise ValueError('snapshot changed')
            report('read-only SQL layout check, missing and changed backups OK')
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
        else:
            passwd=tmp/'secret'
            # Apply the same user-owned protected ACL as the key file before
            # populating the secret. An elevated account can otherwise create
            # an Administrators-owned file even with a user-only allow entry.
            passwd.touch()
            env=dict(os.environ,TITUS_KEY_PASSWORD_FILE=str(passwd))
            run('pwsh','-NoProfile','-NonInteractive','-Command',
                "$ErrorActionPreference='Stop'; $p=$env:TITUS_KEY_PASSWORD_FILE; "
                "$key=Join-Path (Split-Path $p) 'identity.pem'; "
                "$acl=Get-Acl -LiteralPath $key; Set-Acl -LiteralPath $p -AclObject $acl; "
                "$actual=Get-Acl -LiteralPath $p; "
                "if ($actual.Owner -ne $acl.Owner -or !$actual.AreAccessRulesProtected) { throw 'Private ACL required' }",
                env=env)
            passwd.write_bytes((pw+'\r\n').encode('ascii'))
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
        compact=build(one,'direct')[0]
        if b'TITUS-ABI-14-S01' not in compact.read_bytes():raise RuntimeError('missing compact header')
        eq(run(compact),b'first\n')
        report(f'compact executable {compact.stat().st_size} bytes')
        eq(run(t,'parallel','-j','2',one,two,one),b'first\nsecond\nfirst\n')
        eq(run(t,'parallel','-j','2',one,tmp/'import.titus',expect=False),b'')
        eq(run(t,'play',data=b'print 7 * 3\n'),b'21\n')
        for case in (b'allow database "disk.db"\nx = database("disk.db")\n',b'use x\nprint 1\n'):
            run(t,'play',data=case,expect=False)
        forbidden = [
            'allow read "../data"', 'allow write "name:stream"',
            'allow network "http://example.org"', 'print read_text("not-granted")',
            'try\n  print read_text("denied")\ncatch e\n  print e',
            'allow network "http://127.0.0.1:8555"\nprint get_json("https://127.0.0.1:8555/")',
            'allow network "https://127.0.0.1:8555"\nprint get_json("http://127.0.0.1:8555/")',
            'allow listen "https://0.0.0.0:0"'
        ]
        for i,bad in enumerate(forbidden):
            src=write('denied'+str(i),bad+'\n')
            for command in [['check'],['run'],['emit'],['build']]:
                run(t,*command,src,*(['-o',tmp/'no-output'] if command==['build'] else []),expect=False)
                if (tmp/'no-output').exists():raise ValueError('unexpected executable')
        report('play and ordered parallel workers, rejects disk grants and invalid capabilities OK')
        large=write('large','print len("'+('x'*2200000)+'")\n')
        eq(run(*build(large,'direct')),b'2200000\n')
        report('direct executable with a 2,200,000-byte literal OK')

# An invalid or oversized length must never allocate that payload. A local
# administrator can increase the limit without changing any source grant.
with tempfile.TemporaryDirectory(prefix='local policy ') as wd:
    tmp=Path(wd)
    service=write('limit', '''allow listen "http://127.0.0.1:0"
function handle(request)
  return "ready"
serve_json("http://127.0.0.1:0", handle, 1)
''')
    for configured,status in [(None,413),('2097152',200)]:
        env=dict(os.environ)
        env.pop('TITUS_HTTP_MAX_BYTES',None)
        if configured:env['TITUS_HTTP_MAX_BYTES']=configured
        with subprocess.Popen([t,'run',service],env=env,stdout=subprocess.PIPE) as proc:
            try:
                port=int(proc.stdout.readline().strip().split(b':')[-1])
                con=http.client.HTTPConnection('127.0.0.1',port,timeout=10)
                length=1048580
                con.putrequest('POST','/test')
                con.putheader('Content-Type','application/json')
                con.putheader('Content-Length',str(length))
                con.endheaders()
                if status==200:con.send(b' '*1048576+b'null')
                response=con.getresponse()
                if response.status!=status:raise ValueError((response.status,status))
                response.read()
                con.close()
                if proc.wait(timeout=10):raise RuntimeError('HTTP limit test failed')
            finally:
                if proc.poll() is None:proc.kill()
report('1 MiB default rejected excess bytes, 2 MiB policy accepted valid input')

# Native server, one fresh buyer and a second process after restart.
measure(t)
