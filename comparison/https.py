"""Native client/server tests with disposable private identities."""
from contextlib import contextmanager, closing
from pathlib import Path
import hashlib, http.client, json, os, secrets, socket, ssl, subprocess, sys, tempfile

ROOT=Path(__file__).resolve().parents[1]
t=Path(sys.argv[1]).resolve()
win=os.name=='nt'
exe='.exe' if win else ''
openssl='openssl'
if sys.platform=='darwin':
    openssl=str(Path(subprocess.check_output(['brew','--prefix','openssl@3'],text=True).strip())/'bin/openssl')
def run(*cmd,env=None,ok=True):
    p=subprocess.run(cmd,cwd=folder,env=env,capture_output=True,timeout=25)
    if (p.returncode==0)!=ok:raise RuntimeError((str(cmd[0]),p.returncode,p.stderr[:350],p.stdout[:200]))
    return p.stdout.replace(b'\r\n',b'\n')
def build(name,code,mode):
    src=folder/(name+'.titus')
    src.write_text(code,encoding='utf-8')
    if mode=='run':return [t,'run',src]
    dest=folder/(name+'-'+mode+exe)
    run(t,'build',src,*(['--target','c11'] if mode=='c11' else []),'-o',dest)
    return [dest]
def certs():
    (folder/'openssl.cnf').write_text('[req]\ndistinguished_name=dn\nprompt=no\n[dn]\nCN=test\n[ca_ext]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\nsubjectKeyIdentifier=hash\n')
    env=dict(os.environ,OPENSSL_CONF=str(folder/'openssl.cnf'))
    for i,name in enumerate(('ca','server','wrong','buyer','reader','unlisted'),1):
        key=name+'.key'
        cert=name+'.pem'
        req=[openssl,'req','-new','-newkey','ec','-pkeyopt','ec_paramgen_curve:prime256v1','-nodes','-keyout',key,'-subj','/CN='+name]
        if name=='ca':
            run(*req,'-x509','-days','1','-extensions','ca_ext','-out',cert,env=env)
        else:
            run(*req,'-out',name+'.csr',env=env)
            profile='clientAuth'
            if name in ('server','wrong'):
                address='127.0.0.1' if name=='server' else '127.0.0.2'
                profile='serverAuth\nsubjectAltName=IP:'+address
            (folder/'leaf.cnf').write_text('basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage='+profile+'\n')
            run(openssl,'x509','-req','-in',name+'.csr','-CA','ca.pem','-CAkey','ca.key','-set_serial',str(i),'-days','1','-extfile','leaf.cnf','-out',cert,env=env)
        (folder/key).chmod(0o600)
    if win:
        # Apply the same user-only security descriptor as a TITUS key.
        save=build('fixture','allow key "demo.pem"\na = signing_keys()\nsave_key("demo.pem", a.private)\n','run')
        run(*save,env=dict(os.environ,TITUS_KEY_PASSWORD=secrets.token_hex(32)))
        run('pwsh','-NoProfile','-NonInteractive','-Command',
            "$ErrorActionPreference='Stop'; $a=Get-Acl -LiteralPath 'demo.pem'; Get-ChildItem -Filter '*.key' | ForEach-Object { Set-Acl -LiteralPath $_.FullName -AclObject $a }")
def fingerprint(name):
    der=ssl.PEM_cert_to_DER_cert((folder/(name+'.pem')).read_text())
    return hashlib.sha256(der).hexdigest()
def config(side,name,origin):
    prefix='TITUS_TLS_'+side+'_'
    env={k:v for k,v in os.environ.items() if not k.startswith('TITUS_TLS_')}
    env.update({prefix+'ORIGIN':origin,prefix+'CERT':str(folder/(name+'.pem')),prefix+'KEY':str(folder/(name+'.key')),
                'TITUS_TLS_'+('CLIENT' if side=='SERVER' else 'SERVER')+'_CA':str(folder/'ca.pem')})
    if side=='SERVER':
        env['TITUS_TLS_ROLES']=fingerprint('reader')+'=reader,'+fingerprint('buyer')+'=buyer'
    return env
@contextmanager
def serve(args,env,scheme):
    with subprocess.Popen(args,cwd=folder,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
        try:
            info=p.stdout.readline().strip()
            if not info.startswith(('TITUS API '+scheme+'://127.0.0.1:').encode()):
                raise RuntimeError((info,p.stderr.read(350)))
            yield info.decode().split()[-1]
        finally:
            if p.poll() is None:p.terminate()
            p.wait(timeout=5)
def tls_test(mode):
    src=(ROOT/'selfhost/tests/identity.titus').read_text(encoding='utf-8')
    server=build('service',src,mode)
    conf=config('SERVER','server','https://127.0.0.1:0')
    run(*server,env=dict(conf,TITUS_TLS_ROLES=conf['TITUS_TLS_ROLES']+','+fingerprint('reader')+'=admin'),ok=False)
    with serve(server,conf,'https') as base:
        port=int(base.rsplit(':',1)[1])
        code='allow network "'+base+'"\nprint get_json("'+base+'/who")\ntry\n  print post_json("'+base+'/orders", "reader")\ncatch err\n  print "denied"\n'
        request=build('request',code,mode)
        buyer=config('CLIENT','buyer',base)
        with closing(socket.create_connection(('127.0.0.1',port),timeout=3)) as slow:
            slow.sendall(b'\x16')
            if run(*request,env=buyer)!=('buyer\n'+fingerprint('buyer')+'\n').encode():
                raise RuntimeError('wrong verified peer')
        run(*request,env=config('CLIENT','unlisted',base),ok=False)
        run(*request,env=dict(buyer,TITUS_TLS_SERVER_CA=str(folder/'reader.pem')),ok=False)
        run(*request,env=dict(buyer,TITUS_TLS_CLIENT_ORIGIN=base+'1'),ok=False)
        run(*request,env=dict(buyer,TITUS_TLS_CLIENT_KEY=str(folder/'reader.key')),ok=False)
        if not win:
            path=folder/'buyer.key'
            path.chmod(0o644)
            try:run(*request,env=buyer,ok=False)
            finally:path.chmod(0o600)
        ctx=ssl.create_default_context(cafile=str(folder/'ca.pem'))
        try:
            with closing(http.client.HTTPSConnection('127.0.0.1',port,context=ctx,timeout=4)) as c:
                c.request('GET','/who')
                c.getresponse().read()
        except (OSError,http.client.HTTPException):pass
        else:raise RuntimeError('anonymous request accepted')
        ctx.load_cert_chain(str(folder/'reader.pem'),str(folder/'reader.key'))
        with closing(http.client.HTTPSConnection('127.0.0.1',port,context=ctx,timeout=4)) as c:
            c.request('POST','/orders',b'{"role":"buyer"}',{'Content-Type':'application/json','X-Role':'buyer','X-Peer':fingerprint('buyer')})
            reply=c.getresponse()
            if reply.status!=403 or json.loads(reply.read())!='forbidden':raise RuntimeError('wrong role decision')
        if run(*request,env=config('CLIENT','reader',base))!=b'reader\ndenied\n':raise RuntimeError('failed recovery')
    with serve(server,config('SERVER','wrong','https://127.0.0.1:0'),'https') as origin:
        client=build('wrongip','allow network "'+origin+'"\ntry\n  print get_json("'+origin+'/who")\ncatch err\n  print "rejected"\n',mode)
        if run(*client,env=config('CLIENT','buyer',origin))!=b'rejected\n':raise RuntimeError('IP mismatch')
    print(mode,'native mTLS, identities, IP, role, trust, file permissions and partial TLS OK',flush=True)
def http_test(mode):
    src='allow listen "http://127.0.0.1:0"\nfunction handle(r)\n  return r.path\nserve_json("http://127.0.0.1:0", handle, 0)\n'
    cmd=build('public',src,mode)
    with serve(cmd,os.environ,'http') as origin:
        port=int(origin.rsplit(':',1)[1])
        with closing(socket.create_connection(('127.0.0.1',port),timeout=3)) as a,closing(socket.create_connection(('127.0.0.1',port),timeout=3)) as b:
            a.sendall(b'GET /late HTTP/1.1\r\n')
            b.sendall(f'POST /body HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Type: application/json\r\nContent-Length: 4\r\n\r\nn'.encode())
            with closing(http.client.HTTPConnection('127.0.0.1',port,timeout=3)) as c:
                c.request('GET','/fast')
                if json.loads(c.getresponse().read())!='/fast':raise RuntimeError('fast client blocked')
            a.sendall(f'Host: 127.0.0.1:{port}\r\n\r\n'.encode())
            b.sendall(b'ull')
            for sock,expected in [(a,'/late'),(b,'/body')]:
                response=http.client.HTTPResponse(sock)
                response.begin()
                if json.loads(response.read())!=expected:raise RuntimeError('lost slow client')
    print(mode,'HTTP partial headers and bodies, out-of-order completion OK',flush=True)
with tempfile.TemporaryDirectory(prefix='titus mTLS ') as tmp:
    folder=Path(tmp).resolve()
    certs()
    for mode in ('run','direct','c11'):
        http_test(mode)
        tls_test(mode)
