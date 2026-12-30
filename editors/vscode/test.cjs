// Verify registration, trust checks and CLI invocation through a small VS Code host double.
const assert=require("node:assert/strict");
const path=require("node:path"),Module=require("node:module"),fs=require("node:fs");
const commands={}, tasks=[], errors=[];
let captured="";
const channel={clear(){captured="";},show(){},append(s){captured+=s;},appendLine(s){captured+=s+"\n";}};
const fixture=path.resolve(__dirname,"../../titus/apps/orders/main.titus");
const doc={languageId:"titus",uri:{scheme:"file",fsPath:fixture},isDirty:false};
const vscode={
  workspace:{isTrusted:true,getWorkspaceFolder:()=>undefined,getConfiguration:()=>({get:()=>process.env.TEST_TITUS || "titus"})},
  window:{createOutputChannel:()=>channel,activeTextEditor:{document:doc,selection:{isEmpty:true}},showErrorMessage:m=>errors.push(m)},
  commands:{registerCommand:(name,fn)=>commands[name]=fn},
  ProcessExecution:class {constructor(exe,args,opts){Object.assign(this,{exe,args,opts});}},
  Task:class {constructor(def,scope,name,source,proc){this.proc=proc;}},
  TaskScope:{Global:1},tasks:{executeTask:async t=>tasks.push(t)}
};
const original=Module._load;
Module._load=(n,...a)=>n==="vscode"?vscode:original(n,...a);
const extension=require("./extension.cjs");
Module._load=original;
const context={subscriptions:[]};
extension.activate(context);
(async()=>{
 assert.equal(context.subscriptions.length,7);
 for(const cmd of ["run","check","build"]) {
   await commands["titus."+cmd]();
   const proc=tasks.at(-1).proc;
   assert.deepEqual(proc.args,cmd==="build"?[cmd,fixture,"-o",fixture.slice(0,-6)+(process.platform==="win32"?".exe":"")]:[cmd,fixture]);
   if(cmd!=="build" && process.env.TEST_TITUS) {
     const out=require("node:child_process").execFileSync(proc.exe,proc.args,proc.opts).toString();
     assert(out.includes(cmd==="run"?"2 carnets":"OK"));
   }
 }
 doc.uri.fsPath=path.resolve(__dirname,"../../examples/quickstart/04_orders_with_signature.titus");
 await commands["titus.verify"]();
 const verify = tasks.at(-1).proc;
 assert.deepEqual(verify.args, ["check",doc.uri.fsPath,"--json"]);
 if(process.env.TEST_TITUS) {
   const result=require("node:child_process").execFileSync(verify.exe,verify.args,verify.opts);
   assert(JSON.parse(result.toString()).ok);
 }
 if(process.env.TEST_TITUS){
   doc.getText=sel=>sel?'print 7 * 6':'print 3 * 7';
   doc.isDirty=true;
   doc.save=()=>{throw new Error("play must not save");};
   await commands["titus.play"]();
   assert.equal(captured.trim(),"21");
   vscode.window.activeTextEditor.selection.isEmpty=false;
   await commands["titus.play"]();
   assert.equal(captured.trim(),"42");
   doc.getText=()=> 'allow write "file"\nwrite_text("file", "denied")';
   await commands["titus.play"]();
   assert.match(captured,/permission denied/);
 }
 vscode.workspace.isTrusted=false;
 await commands["titus.play"]();assert.equal(errors.length,1);
 await commands["titus.run"]();assert.equal(errors.length,2);assert.equal(tasks.length,4);
 vscode.workspace.isTrusted=true;doc.isDirty=true;doc.save=async()=>false;
 await commands["titus.run"]();assert.equal(tasks.length,4);
 for(const file of ["syntax.json","language.json","snippets.json","package.json"])JSON.parse(fs.readFileSync(path.join(__dirname,file)));
 console.log("PASS VS Code host double • five commands, trusted workspace, save cancellation, JSON assets");
})().catch(err=>{console.error(err);process.exitCode=1;});
