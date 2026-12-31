// Concurrent authenticated deliveries, duplicate suppression and restart.
const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
const {spawn,execFileSync}=require('node:child_process')
const {once}=require('node:events')
const http=require('node:http')
const net=require('node:net')
const {createInterface}=require('node:readline')
const assert=require('node:assert/strict')
const root=path.resolve(__dirname,'../..')
const cli=path.resolve(process.argv[2]||'bin/titus')
const work=fs.mkdtempSync(path.join(fs.realpathSync(os.tmpdir()),'TITUS shop '))
const count=Number(process.env.TITUS_SALES||64), clients=Number(process.env.TITUS_CLIENTS||4)
assert(Number.isInteger(count)&&count>=4&&count<=20000)
assert(Number.isInteger(clients)&&clients>0&&clients<=16)
const options={cwd:work,encoding:'utf8',timeout:120000,maxBuffer:160<<20}
function build(name,src){
  const file=path.join(work,name+'.titus')
  const exe=path.join(work,name+(process.platform==='win32'?'.exe':''))
  fs.writeFileSync(file,src)
  const target=process.argv.includes('--llvm')?['--target','llvm']:[]
  execFileSync(cli,['build',file,...target,'-o',exe],options)
  return exe
}
function post(port,body,expected,status=200){
  return new Promise((resolve,reject)=>{
    const req=http.request({host:'127.0.0.1',port,path:'/orders',method:'POST',agent:false,timeout:10000,
      headers:{'Content-Type':'application/json','Content-Length':Buffer.byteLength(body)}},res=>{
      let data=''
      res.setEncoding('utf8')
      res.on('data',x=>{data+=x})
      res.on('error',reject)
      res.on('end',()=>{
        try{assert.equal(res.statusCode,status);assert.equal(JSON.parse(data),expected);resolve()}
        catch(error){reject(error)}
      })
    })
    req.on('error',reject)
    req.on('timeout',()=>req.destroy(new Error('request timeout')))
    req.end(body)
  })
}
async function serve(program,task) {
  const proc=spawn(program,[],{cwd:work,stdio:['ignore','pipe','inherit']})
  const done=once(proc,'close')
  const timer=setTimeout(()=>proc.kill(),180000)
  let partial
  try{
    const out=createInterface({input:proc.stdout,crlfDelay:Infinity})[Symbol.asyncIterator]()
    const origin=(await out.next()).value
    assert(origin.startsWith('TITUS API http://127.0.0.1:'))
    const port=Number(origin.split(':').at(-1))
    partial=net.createConnection(port,'127.0.0.1')
    partial.on('error',()=>{})
    await once(partial,'connect')
    partial.write('POST /orders HTTP/1.1\r\nHost: localhost\r\n')
    await task(port)
    partial.destroy()
    assert.equal((await done)[0],0)
  }finally{partial?.destroy();clearTimeout(timer);if(proc.exitCode===null)proc.kill()}
}
async function test(){
  const generate=build('buyer',
    'allow write "buyer.pub"\n'+
    'type Order\n  shop: text\n  id: text\n  sku: text\n  qty: number\n'+
    'type Envelope\n  payload: text\n  proof: text\n'+
    'buyer = signing_keys()\nwrite_text("buyer.pub", buyer.public)\nmessages = []\n'+
    'for each i in range(0, '+count+')\n  append(messages, json_text(Order("stationery-v1", text(i), "A5", 2)))\n'+
    'append(messages, json_text(Order("stationery-v1", "0", "A5", 3)))\n'+
    'proofs = sign_many(messages, buyer.private, 4)\nfor each i in range(0, len(messages))\n  print json_text(Envelope(messages[i], proofs[i]))\n')
  const packets=execFileSync(generate,[],options).trim().split(/\r?\n/)
  assert.equal(packets.length,count+1)
  const template=fs.readFileSync(path.join(root,'titus/apps/shop/server.titus'),'utf8')
    .replaceAll(':8765',':0').replace('650, 10)','650, '+2*count+')')
  const app=n=>build('shop'+n,template.replace('handle, 0)','handle, '+n+')'))
  const check=build('check','allow database "shop.db"\ndb = database("shop.db")\n'+
    'db sql\n  CREATE TABLE IF NOT EXISTS products (sku TEXT PRIMARY KEY, label TEXT, cents INTEGER, units INTEGER)\n'+
    'db sql\n  CREATE TABLE IF NOT EXISTS orders (id TEXT PRIMARY KEY, sku TEXT, qty INTEGER, total INTEGER, payload TEXT)\n'+
    'rows = db sql\n  SELECT qty, total FROM orders\nstock = db sql\n  SELECT units FROM products WHERE sku = \'A5\'\n'+
    'ensure(len(rows) == '+count+', "sale count")\nensure(len(stock) == 1 and stock[0].units == 0, "inventory")\n'+
    'for each row in rows\n  ensure(row.qty == 2 and row.total == 1300, "wrong sale")\nprint len(rows)\n')
  await serve(app(2*count+3),async port=>{
    await Promise.all(Array.from({length:clients},async(_,id)=>{
      for(let i=id;i<count;i+=clients){
        await post(port,packets[i],'applied')
        await post(port,packets[i],'replay')
      }
    }))
    const forged=JSON.parse(packets[0])
    forged.payload=JSON.parse(packets[count]).payload
    await post(port,JSON.stringify(forged),'invalid signature',403)
    await post(port,packets[count],'order conflict or invalid request',409)
  })
  assert.equal(execFileSync(check,[],options).trim(),String(count))
  await serve(app(2),port=>post(port,packets[0],'replay'))
  assert.equal(execFileSync(check,[],options).trim(),String(count))
  console.log(count,'sales, same number of replays, 403, 409, partial header, restart and stock verified')
}
test().finally(()=>fs.rmSync(work,{recursive:true,force:true,maxRetries:10,retryDelay:100})).catch(e=>{console.error(e);process.exitCode=1})
