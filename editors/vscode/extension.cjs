const vscode = require("vscode");
const path = require("node:path");

function activate(context) {
  // Explicit editor command. The source goes to stdin, never to a shell,
  // a temp directory, web service or the terminal command history.
  const output = vscode.window.createOutputChannel("TITUS Play");
  let active;
  context.subscriptions.push(output, {dispose() { active?.kill(); }});
  context.subscriptions.push(vscode.commands.registerCommand("titus.play", async () => {
    const editor = vscode.window.activeTextEditor;
    const doc = editor?.document;
    if (!vscode.workspace.isTrusted || !doc || doc.languageId !== "titus" ||
        !["file", "untitled"].includes(doc.uri.scheme)) {
      return vscode.window.showErrorMessage("TITUS Play requires a trusted local TITUS buffer.");
    }
    const source = doc.getText(editor.selection.isEmpty ? undefined : editor.selection);
    if (!source.trim()) return;
    if (Buffer.byteLength(source) > 16 * 1024 * 1024)
      return vscode.window.showErrorMessage("TITUS Play input exceeds 16 MiB.");
    active?.kill();
    const exe = vscode.workspace.getConfiguration("titus").get("executable", "titus");
    output.clear();
    output.show(true);
    return new Promise(resolve => {
      const job = require("node:child_process").execFile(exe, ["play"],
        {timeout: 5000, maxBuffer: 1024 * 1024, windowsHide: true},
        (error, stdout, stderr) => {
          if (job === active) {
            active = undefined;
            output.append(stdout);
            if (stderr) output.append(stderr);
            if (error && !stderr) output.appendLine(error.message);
          }
          resolve();
        });
      active = job;
      // An early diagnostic can close stdin before the last chunk is sent.
      job.stdin?.on("error", err => {
        if (job === active && err.code !== "EPIPE") output.appendLine(err.message);
      });
      job.stdin?.end(source);
    });
  }));
  for (const command of ["run", "check", "build", "verify"]) {
    const action = vscode.commands.registerCommand("titus." + command, async () => {
      const doc = vscode.window.activeTextEditor?.document;
      if (!vscode.workspace.isTrusted || !doc || doc.languageId !== "titus" ||
          doc.uri.scheme !== "file" || !doc.uri.fsPath.endsWith(".titus")) {
        return vscode.window.showErrorMessage("TITUS requires a trusted local .titus file.");
      }
      if (doc.isDirty && !(await doc.save())) return;
      const exe = vscode.workspace.getConfiguration("titus").get("executable", "titus");
      const source = doc.uri.fsPath;
      const args = [command === "verify" ? "check" : command, source];
      if (command === "verify") args.push("--json");
      if (command === "build") args.push("-o",source.slice(0,-6)+(process.platform==="win32"?".exe":""));
      const execution = new vscode.ProcessExecution(exe, args, {cwd:path.dirname(source)});
      const task = new vscode.Task({type:"titus",command,file:source},
        vscode.workspace.getWorkspaceFolder(doc.uri) || vscode.TaskScope.Global,
        command + " " + path.basename(source), "TITUS", execution, []);
      await vscode.tasks.executeTask(task);
    });
    context.subscriptions.push(action);
  }
}
module.exports = {activate};
