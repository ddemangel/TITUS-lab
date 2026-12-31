// Latency of a single signed order. Wait for its response before sending
// another one. The cold and resident tests use exactly the same executable.
const {spawn,spawnSync} = require('node:child_process')
const fs = require('node:fs')
const os = require('node:os')
const path = require('node:path')
const {once} = require('node:events')
const {createInterface} = require('node:readline')
const assert = require('node:assert/strict')
const root = path.resolve(__dirname, '../..')
const cli = path.resolve(process.argv[2] || 'bin/titus')
const tmp = fs.mkdtempSync(path.join(fs.realpathSync(os.tmpdir()),'titus lines '))
const windows = process.platform === 'win32'
const src = path.join(root,'titus/apps/orders/lines.titus')
const clock = process.hrtime.bigint
const cycles = Number(process.env.TITUS_SAMPLES || 11)
assert(Number.isInteger(cycles) && cycles >= 3 && cycles <= 501)
function check(cmd, args, input, ok=true) {
  const p = spawnSync(cmd,args,{input, timeout:30000, encoding:'utf8', cwd:tmp, maxBuffer:4<<20})
  if(p.error) throw p.error
  if(p.signal) throw Error(p.signal)
  assert.equal(p.status===0,ok,cmd+' '+args+' '+p.stderr)
  if(!ok) assert.match(p.stderr,/TITUS error/)
  return p.stdout.replaceAll('\r\n','\n')
}
function start(exe) {
  const child = spawn(exe,[],{cwd:tmp,stdio:['pipe','pipe','inherit']})
  const done = once(child,'close')
  const output = createInterface({input:child.stdout,crlfDelay:Infinity})[Symbol.asyncIterator]()
  const timer = setTimeout(()=>child.kill(),30000)
  return {
    async transact(message) {
      child.stdin.write(message+'\n')
      const row = await output.next()
      assert.equal(row.done,false)
      assert.equal(row.value,message)
    },
    async stop() {
      child.stdin.end()
      const [code] = await done
      clearTimeout(timer)
      assert.equal(code,0)
      assert.equal((await output.next()).done,true)
    }
  }
}
function median(arr) {
  return [...arr].sort((a,b)=>a-b)[Math.floor(arr.length/2)]/1e6
}
async function latency(exe) {
  const worker=start(exe)
  const cold=[], warm=[]
  try {
    await worker.transact('warm-up')
    for(let i=0;i<cycles;i++) {
      const msg='commande '+i+' | 2 carnets'
      for(const onceOnly of i%2?[true,false]:[false,true]) {
        const begin=clock()
        const proc=onceOnly?start(exe):worker
        await proc.transact(msg)
        const ns=Number(clock()-begin)
        if(onceOnly) await proc.stop()
        ;(onceOnly?cold:warm).push(ns)
      }
      console.log(['line',i+1,cold.at(-1),warm.at(-1)].join('\t'))
    }
  } finally { await worker.stop() }
  console.log('Per-order median to reply, ms. New process',median(cold),'resident',median(warm))
}
async function test(){
  const raw=fs.readFileSync(src,'utf8')
  const file=path.join(tmp,'order.titus')
  const executable=name=>path.join(tmp,name+(windows?'.exe':''))
  const msg='42 | 2 carnets\nété 東京\n42 | 2 carnets\n'
  const modes=['run','direct','c11']
  if(process.argv.includes('--llvm'))modes.push('llvm')
  for(const mode of modes){
    // Keep distinct paths until all child processes and their pipes close.
    const exe=executable('order-'+mode)
    const target=mode==='direct'?[]:['--target',mode]
    if(mode!=='run')check(cli,['build',src,...target,'-o',exe])
    const call=(input,ok)=>mode==='run'?check(cli,['run',src],input,ok):check(exe,[],input,ok)
    assert.equal(call(msg),msg)
    assert.equal(call('abc\r\n'),'abc\n')
    assert.equal(call(''),'')
    for(const bad of ['\n','partial','a\0b\n','a\rb\n',Buffer.from([255,10]),'x'.repeat(1048577)+'\n'])
      assert.equal(call(bad,false),'')
    if(mode==='direct')await latency(exe)
    console.log(mode,'record boundaries, fresh keys and signed readback passed')
  }
  const exe=executable('denied')
  for(const bad of [raw.replace('allow input "stdin"',''),raw.replace('"stdin"','"other"')]){
    fs.writeFileSync(file,bad)
    for(const cmd of [['check',file],['emit',file,'--target','llvm'],['run',file],['build',file,'-o',exe],['build',file,'--target','llvm','-o',exe]])check(cli,cmd,'',false)
    assert(!fs.existsSync(exe))
  }
  check(cli,['play'],raw,false)
  const ir=check(cli,['emit',src,'--target','llvm'])
  for(const s of ['define i32 @main','@fn1','@rt_stmt','@r_sign','@r_verify','@r_zLineReply'])assert(ir.includes(s),s)
}
test().finally(()=>fs.rmSync(tmp,{recursive:true,force:true,maxRetries:10,retryDelay:100})).catch(e=>{console.error(e);process.exitCode=1})
