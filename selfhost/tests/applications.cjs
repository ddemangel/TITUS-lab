// Cross-platform parity, encrypted key round trips and an independent BigInt
// decimal oracle. All on-disk examples operate inside a temporary directory.
const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
const {spawnSync}=require('node:child_process')
const {randomBytes}=require('node:crypto')
const assert=require('node:assert/strict')
const root=path.resolve(__dirname,'../..')
const cli=path.resolve(process.argv[2]||'bin/titus')
const win=process.platform==='win32'
const temp=fs.mkdtempSync(path.join(fs.realpathSync(os.tmpdir()),'TITUS apps '))
const modes=['run','direct','c11']
if(process.argv.includes('--llvm'))modes.push('llvm')
const read=file=>fs.readFileSync(path.join(root,file),'utf8').replaceAll('\r\n','\n')
let uid=0
function run(cmd, ok=true, env={},input='') {
  const result=spawnSync(cmd[0],cmd.slice(1),{encoding:'utf8',cwd:temp,env:{...process.env,...env},input,timeout:60000,maxBuffer:8<<20})
  if(result.error)throw result.error
  if(result.signal)throw Error(result.signal)
  assert.equal(result.status===0,ok,cmd.join(' ')+' '+result.stderr.slice(-600))
  if(!ok)assert.match(result.stderr,/TITUS error/)
  return result.stdout.replaceAll('\r\n','\n')
}
function build(mode,source) {
  const file=path.join(temp,String(++uid))
  fs.writeFileSync(file+'.titus',source)
  if(mode==='run')return [cli,'run',file+'.titus']
  const output=file+(win?'.exe':'.app')
  const args=mode==='direct'?[]:['--target',mode]
  run([cli,'build',file+'.titus',...args,'-o',output])
  return [output]
}
const rand=()=>randomBytes(32).toString('hex')
function persist(mode){
  const keyfile=path.join(temp,'secret')
  const save=build(mode,read('examples/save.titus')), load=build(mode,read('examples/load.titus'))
  const password=rand(), key={TITUS_KEY_PASSWORD:password}, file={TITUS_KEY_PASSWORD_FILE:keyfile}
  run(save,true,key)
  run(save,false,key)
  run(load,false,{TITUS_KEY_PASSWORD:rand()})
  fs.writeFileSync(keyfile,'',{mode:0o600,flag:'wx'})
  if(win)run(['pwsh','-NoProfile','-NonInteractive','-Command',"$ErrorActionPreference='Stop'; $p=$env:TITUS_KEY_PASSWORD_FILE; $k=Join-Path (Split-Path $p) 'identity.pem'; Set-Acl -LiteralPath $p -AclObject (Get-Acl -LiteralPath $k)"],true,file)
  fs.writeFileSync(keyfile,password+'\r\n')
  assert.equal(run(load,true,file),'True\n')
  run(load,false,{...key,...file})
  if(!win){
    fs.chmodSync(keyfile,0o644)
    run(load,false,file)
    fs.chmodSync(keyfile,0o600)
    fs.symlinkSync(keyfile,keyfile+'.link')
    run(load,false,{TITUS_KEY_PASSWORD_FILE:keyfile+'.link'})
    fs.unlinkSync(keyfile+'.link')
  }
  for(const name of ['identity.pem','recipient.pem','secret'])fs.unlinkSync(path.join(temp,name))
}
function data(mode){
  const src=read('titus/apps/database/import.titus')
  fs.writeFileSync(path.join(temp,'items.csv'),read('titus/apps/database/items.csv'))
  run(build(mode,src))
  const db=path.join(temp,'stock.db')
  const before=fs.readFileSync(db)
  assert(before.length>0)
  run(build(mode,read('titus/apps/database/list.titus')))
  const file=path.join(temp,'check.titus')
  fs.writeFileSync(file,src)
  assert.equal(run([cli,'check',file,'--against',db]),'OK\n')
  fs.writeFileSync(file,src.replace('name TEXT','name INTEGER'))
  run([cli,'check',file,'--against',db],false)
  run([cli,'check',file,'--against',db+'.absent'],false)
  assert(!fs.existsSync(db+'.absent'))
  assert(before.equals(fs.readFileSync(db)))
  fs.unlinkSync(db)
}
let seed=316n
function choice(n){
  seed=(6364136223846793005n*seed+1442695040888963407n)%18446744073709551616n
  return seed%n
}
function decimal(n,d){
  if(!d)return 'precision'
  const value=n*10n**28n
  if(value%d)return 'precision'
  let q=value/d
  const sign=q<0n?'-':''
  if(q<0n)q=-q
  if(q>=10n**66n)return 'precision'
  const s=q.toString().padStart(29,'0')
  let fraction=s.slice(-28)
  while(fraction.endsWith('0'))fraction=fraction.slice(0,-1)
  return sign+s.slice(0,-28)+(fraction?'.'+fraction:'')
}
function atom(n,d){
  const x=decimal(n,d)
  return x.includes('.')?x:x+'.0'
}
function decimals(groups){
  for(let batch=0;batch<groups;batch++){
    let src='',expected=''
    for(let i=0;i<100;i++){
      const a=choice(2000000000000n)-1000000000000n,b=10n**choice(20n)
      const c=i%7?choice(2000000000000n)-1000000000000n:1n,d=i%7?10n**choice(20n):8n
      const answers=[[a*d+b*c,b*d],[a*d-b*c,b*d],[a*c,b*d],[a*d,b*c]]
      src+='try\n  print ('+atom(a,b)+') '+('+-*/'[i%4])+' ('+atom(c,d)+')\ncatch err\n  print "precision"\n'
      expected+=decimal(...answers[i%4])+'\n'
    }
    for(const mode of modes)assert.equal(run(build(mode,src)),expected,mode+' decimal group '+batch)
  }
  console.log(100*groups,'independent decimal cases per path',modes)
}
try{
  for(const demo of ['orders','stock','batch','shop','database','api','stream']){
    const out=run([cli,'demo',demo])
    assert(out.length)
    if(demo==='shop'){
      const lines=out.trim().split('\n')
      assert.equal(lines.at(-1),'8')
      assert.equal(lines.filter(x=>x==='applied').length,1)
      assert.equal(lines.filter(x=>x==='replay').length,2)
      assert(out.includes('HTTP 403')&&out.includes('HTTP 409'))
    }
  }
  for(const mode of modes) {
    for(const name of ['dynamic','reduction','values','propagate','batch','products','guard','columns','receipts','negative-decimal']){
      const src=read('selfhost/tests/'+name+'.titus')
      const expected=read('selfhost/tests/expected/'+name+'.txt')
      assert.equal(run(build(mode,src)),expected,mode+' '+name)
    }
    assert.equal(run(build(mode,read('selfhost/tests/compress.titus'))),'zlib ok\n')
    assert.equal(run(build(mode,'print "東京 ""oui"" \\test"\n')),'東京 "oui" \\test\n')
    run(build(mode,'x = 9223372036854775807\nprint x + 1\n'),false)
    persist(mode)
    data(mode)
    console.log(mode,'programs, SQLite, key permissions, overflow and recovery passed')
  }
  const big='a'.repeat(2200000)
  assert.equal(run(build('direct','print len("'+big+'")\n')),'2200000\n')
  for(const text of ['allow input "stdin"\nprint 1','allow write "out"\nwrite_text("out","data")','allow network "http://127.0.0.1:8000"\nprint 1'])run([cli,'play'],false,{},text+'\n')
  for(const text of ['print read_text("no-grant")','allow input "file"\nprint 1','allow network "http://example.org"\nprint 1']){
    const file=path.join(temp,'reject.titus')
    fs.writeFileSync(file,text+'\n')
    for(const args of [['check'],['run'],['build','--target','llvm','-o','denied'],['emit','--target','llvm']])run([cli,args[0],file,...args.slice(1)],false)
    assert(!fs.existsSync(path.join(temp,'denied')))
  }
  decimals(process.argv.includes('--full')?12:1)
}finally{fs.rmSync(temp,{recursive:true,force:true,maxRetries:10,retryDelay:100})}
