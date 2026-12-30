// Run from any directory with Node.js and Pandoc. The output needs no server.
const fs = require('node:fs')
const path = require('node:path')
const {execFileSync} = require('node:child_process')
process.chdir(path.join(__dirname, '..'))
const read = file => fs.readFileSync(file, 'utf8')
const version = JSON.parse(read('selfhost/spec.json')).version
const esc = s => s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const sample = [
  ['examples/quickstart/01_sign_message.titus','Signer un message','Sign a message'],
  ['examples/quickstart/02_encrypt_note.titus','Chiffrer une note','Encrypt a note'],
  ['examples/quickstart/03_simple_shop.titus','Interroger SQLite','Query SQLite'],
  ['examples/quickstart/04_orders_with_signature.titus','Éviter une double vente','Prevent duplicate orders'],
  ['examples/invoice.titus','Calculer une facture','Calculate an invoice'],
  ['selfhost/tests/dynamic.titus','Modifier un objet et intercepter les erreurs','Edit an object and recover from errors'],
  ['bench/session.titus','Vérifier 128 commandes individuelles','Verify 128 individual orders'],
  ['bench/sum.titus','Additionner une liste','Sum a list']
]
function convert(input){
  const html = execFileSync('pandoc',['--from=gfm','--to=html5','--wrap=none','--no-highlight'], {input,encoding:'utf8'})
  return html.replaceAll('<table>', '<div class="scroll"><table>').replaceAll('</table>', '</table></div>')
    .replaceAll('href="deploy.md"', 'href="#secrets"')
    .replaceAll('href="index.html"', 'href="#start"')
    .replaceAll('href="../comparison/acceptance.py"', 'href="https://github.com/ddemangel/TITUS-lab/blob/ffb57c9769ede84b1ee73b08d0228d04c5008bc0/comparison/acceptance.py"')
}
function page(lang){
  const fr = lang === 'fr'
  const t = (a,b) => fr ? a : b
  const get = name => read('docs/'+name+'.md').split('## English\n')[1].split('## Français\n')[fr ? 1 : 0]
  const api = get('api').trim().split('\n### ')
  const deploy = get('deploy').split('### References')[0].trim().split('### ')
  const status = get('status').split('## GitHub Linguist')[0]
  const linguist = read('docs/status.md').split('## GitHub Linguist')[1].trim().split('\n\n')
  const sources = read('docs/deploy.md').split('### References / Références')[1]
  function part(id,group,title,body){
    return '<article data-id="'+id+'" data-group="'+esc(group)+'"><div class="kicker">'+esc(group)+'</div><h2>'+esc(title)+'</h2>'+body+'</article>'
  }
  const quick=t('Premiers pas','Get started'), ref=t('Référence','Reference'), ops=t('Déploiement','Deployment'), about=t('Suivi','Status')
  const items = (arr, ids, group) => arr.slice(1).map((md,i) => {
    const line=md.indexOf('\n')
    return part(ids[i],group,md.slice(0,line),convert(md.slice(line)))
  }).join('')
  if (api.length!==5 || deploy.length!==5) throw Error('Update the manual section list')
  const demo = sample.map(([file,a,b],i) => {
    const name=path.basename(file)
    return '<details'+(!i?' open':'')+'><summary>'+t(a,b)+'</summary><div class="file"><b>'+name+'</b><button type="button" class="save" data-file="'+name+'">'+t('Enregistrer','Save file')+' ↓</button></div><pre><code>'+esc(read(file))+'</code></pre></details>'
  }).join('')
  const start='<p class="lead">'+t('Choisis un exemple, enregistre son fichier dans le dossier du kit et lance-le dans ton terminal.','Pick a sample, save it in the kit directory and run it in your terminal.')+'</p>'+
    '<pre><code>./bin/titus run 01_sign_message.titus</code></pre><p>'+t('Dans PowerShell, utilise','In PowerShell, use')+
    ' <code>.\\bin\\titus.exe run 01_sign_message.titus</code>. '+t('Le premier exemple affiche <code>True</code> puis <code>False</code>. La signature ne correspond plus au message modifié.','The first example prints <code>True</code> then <code>False</code>. The signature no longer matches the edited message.')+'</p>'+
    '<p class="notice">'+t('Le navigateur affiche le code. TITUS l’exécute sur ta machine. Utilise des données de test.','The browser displays the code. TITUS runs it on your machine. Use test data.')+'</p>'+demo
  return '<div lang="'+lang+'" class="book"'+(fr?'':' hidden')+'>'+
    part('start',quick,t('Essayer TITUS','Try TITUS'),start)+
    part('syntax',quick,t('Écrire un programme','Write a program'),convert(api[0]))+
    items(api,['cli','data','errors','sql'],ref)+
    items(deploy,['install','secrets','http','isolation'],ops)+
    part('platforms',about,t('Plateformes et limites','Platforms and limits'),convert(status))+
    part('links',about,t('Références','References'),convert(sources+'\n\n### GitHub Linguist\n\n'+linguist[fr?1:0]))+'</div>'
}
// This function is embedded verbatim. Keep user input out of HTML.
function reader(){
  const one = selector => document.querySelector(selector)
  const all = selector => [...document.querySelectorAll(selector)]
  const field = one('input'), list = one('nav'), empty = one('#empty')
  const fold = value => value.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase()
  function show(shouldScroll){
    const [,code,section] = location.hash.match(/^#(fr|en)-([a-z]+)$/) || [null,'fr','start']
    const fr=code==='fr'
    const t=(a,b)=>fr?a:b
    document.documentElement.lang=code
    one('#title').textContent=t('Manuel hors ligne','Offline manual')
    field.placeholder=t('Rechercher une commande…','Search commands…')
    field.setAttribute('aria-label',field.placeholder)
    list.setAttribute('aria-label',t('Chapitres','Chapters'))
    const terms=fold(field.value).trim().split(/\s+/).filter(Boolean)
    const searching=terms.length>0
    const base='#'+code+'-'
    const books=all('.book')
    for(const book of books)book.hidden=book.lang!==code
    const pages=all('.book:not([hidden]) article')
    const selected=pages.find(p=>p.dataset.id===section)||pages[0]
    for(const link of all('header a[data-lang]')){
      link.href='#'+link.dataset.lang+'-'+selected.dataset.id
      link.setAttribute('aria-current',String(link.dataset.lang===code))
    }
    one('#brand').href=base+'start'
    list.replaceChildren()
    let last='',n=0
    for(const p of pages){
      const match = terms.every(q=>fold(p.textContent).includes(q))
      p.hidden=searching?!match:p!==selected
      if(!match) continue
      n++
      if(last!==p.dataset.group){
        last=p.dataset.group
        const title=document.createElement('b')
        title.textContent=last
        list.append(title)
      }
      const a=document.createElement('a')
      a.href=base+p.dataset.id
      a.textContent=p.querySelector('h2').textContent
      if(!searching&&p===selected)a.setAttribute('aria-current','page')
      list.append(a)
      for(const d of p.querySelectorAll('details'))d.open=searching?terms.some(q=>fold(d.textContent).includes(q)):d===p.querySelector('details')
    }
    empty.hidden=n>0
    empty.textContent=t('Aucun chapitre trouvé. Essaie « sum » ou « SQL ».','No chapters found. Try “sum” or “SQL”.')
    one('#counter').textContent=searching?n+t(' / 12 chapitres',' / 12 chapters'):''
    if(shouldScroll) window.scrollTo(0,0)
  }
  document.addEventListener('click',event=>{
    const button=event.target.closest('button.save')
    if(button){
      const code=button.closest('details').querySelector('code').textContent
      const a=document.createElement('a')
      a.href=URL.createObjectURL(new Blob([code],{type:'text/plain;charset=utf-8'}))
      a.download=button.dataset.file
      a.click()
      setTimeout(()=>URL.revokeObjectURL(a.href),3000)
      return
    }
    const a=event.target.closest('a')
    if(!a || !a.hash || !a.getAttribute('href').startsWith('#'))return
    const next=a.hash.match(/^#(start|secrets)$/)?'#'+document.documentElement.lang+'-'+a.hash.slice(1):a.hash
    field.value=''
    if(next===location.hash) show(true)
    else location.hash=next
    event.preventDefault()
  })
  window.addEventListener('hashchange',()=>{field.value='';show(true)})
  field.addEventListener('input',()=>show(false))
  show(false)
}
const html = `<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>TITUS ${esc(version)} · Manuel / Manual</title>
<style>
*{box-sizing:border-box}body{margin:0;color:#142d40;background:#f9faf7;font:16px/1.65 system-ui,sans-serif}
header{background:#102e40;color:#effbf9}header>div,#wrap{max-width:1220px;margin:auto;padding:0 4vw}
header>div{display:flex;align-items:center;gap:14px;min-height:74px}header a{color:inherit;text-decoration:none}
#brand{font-weight:900;font-size:23px;letter-spacing:.08em}#title{font-size:14px;color:#bed3dd}.ver{font:13px monospace;color:#8ef0d2}
.lang{margin-left:auto;display:flex;gap:4px}.lang a{font-size:13px;font-weight:650;padding:4px 10px;border-radius:4px}
.lang a[aria-current=true]{background:#99efd6;color:#102e40}
#wrap{display:grid;grid-template-columns:255px minmax(0,1fr);gap:clamp(24px,5vw,76px);align-items:start}
aside{padding:30px 0;position:sticky;top:0;max-height:100vh;overflow:auto}
input{width:100%;font:inherit;font-size:15px;border:1px solid #adbdc5;border-radius:7px;padding:10px 11px;background:white;color:#142d40}
#counter{font-size:13px;color:#526775}
nav b,.kicker{display:block;color:#07695e;font:bold 12px/1.4 system-ui;letter-spacing:.095em;text-transform:uppercase}
nav b{margin:20px 10px 6px}nav a{display:block;font-size:14px;line-height:1.35;color:#3c5161;padding:7px 10px;border-radius:5px;text-decoration:none}
nav a:hover,nav a[aria-current=page]{background:#dcefe9;color:#11594f}nav a[aria-current=page]{font-weight:700}
main{min-width:0;padding:40px 0 90px;overflow-wrap:anywhere}article+article{padding-top:14px}
h2{font-size:clamp(28px,3vw,40px);line-height:1.15;letter-spacing:-.03em;margin:10px 0 22px}
p{margin:14px 0}.lead{font-size:18px;line-height:1.55}.notice{font-size:14px;color:#415969;border-left:3px solid #168874;padding-left:13px;margin:20px 0 28px}
a{color:#006c62;text-underline-offset:3px}code,.file{font:14px/1.6 ui-monospace,Menlo,Consolas,monospace}
code{background:#e2eeed;color:#17474a;padding:2px 4px;border-radius:3px}pre{padding:18px;background:#102e40;color:#e3faf7;overflow:auto;border-radius:8px;line-height:1.4}
pre code{color:inherit;padding:0;background:transparent}details{background:#fff;margin:12px 0;border:1px solid #cfdddc;border-radius:8px;overflow:hidden}
summary{cursor:pointer;font-weight:650;padding:16px 18px}summary::marker{color:#14796d}
.file{display:flex;gap:10px;justify-content:space-between;align-items:center;padding:0 15px 14px;flex-wrap:wrap;font-size:13px;color:#46626e}
button{color:white;background:#06665b;font:600 14px system-ui;cursor:pointer;border:none;padding:9px 14px;border-radius:5px}
details pre{margin:0;border-radius:0}.scroll{overflow:auto}table{border-collapse:collapse;width:100%;text-align:left;background:#fff;font-size:15px}
th,td{border-bottom:1px solid #cfdddc;padding:12px;vertical-align:top}th{background:#deede9}td:first-child{width:31%}li{margin-bottom:12px}
:focus-visible{outline:3px solid #d48721;outline-offset:2px}
@media(max-width:780px){pre{white-space:pre-wrap;overflow-wrap:anywhere}#wrap{display:block}aside{position:static;padding:18px 0 0}nav{display:flex;gap:4px;overflow:auto;padding:10px 0}nav b,#title{display:none}nav a{white-space:nowrap;background:#ecf0ee}main{padding-top:15px}th,td{padding:9px;font-size:14px}td code{font-size:13px}header>div{min-height:60px}}
@media print{aside,header,button{display:none}#wrap{display:block}main{padding:0}article[hidden]{display:block}pre{white-space:pre-wrap}}
</style></head>
<body><header><div><a id="brand" href="#fr-start">TITUS</a><span class="ver">${esc(version)}</span><span id="title">Manuel hors ligne</span>
<div class="lang"><a lang="fr" data-lang="fr" href="#fr-start">FR</a><a lang="en" data-lang="en" href="#en-start">EN</a></div></div></header>
<div id="wrap"><aside><input type="search" autocomplete="off" placeholder="Rechercher une commande…" aria-label="Recherche"><div id="counter" role="status"></div><nav></nav></aside>
<main><p id="empty" hidden></p>${page('fr')}${page('en')}</main></div>
<script>(${reader.toString()})()</script></body></html>
`
fs.writeFileSync('docs/index.html',html)
