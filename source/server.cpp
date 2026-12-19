#include <future>
#include <functional>
#include "i18n.h"
#include "app.h"
#include "server.h"
#include "bookdoc.h"
#include "dict.h"
#include "arc.h"
#include "zip.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "worker.h"
#include "views.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static const char* PAGE = R"HTML(<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>NinComX — загрузка</title>
<style>
body{font-family:system-ui,sans-serif;background:#0b0c0f;color:#f2f0ea;margin:0;padding:24px;max-width:720px;margin:auto}
h1{font-size:24px}label{display:block;margin:16px 0 6px;color:#a9adb8}
select,input[type=text]{width:100%;box-sizing:border-box;padding:12px;border-radius:10px;border:1px solid #2f333d;background:#181a20;color:inherit;font-size:16px}
input[type=text]{margin-top:8px}
#dest{margin-top:16px;padding:12px 14px;border-radius:10px;background:#181a20;color:#a9adb8}#dest b{color:#f2f0ea;word-break:break-all}
#drop{margin-top:16px;padding:36px 16px;border:2px dashed #2f333d;border-radius:14px;text-align:center;color:#a9adb8}
#drop.on{border-color:#ff6b4a;color:#f2f0ea}
button{margin-top:12px;padding:12px 20px;border-radius:22px;border:0;background:#ff6b4a;color:#14110f;font-size:16px;font-weight:600}
li{margin:10px 0;list-style:none}progress{width:100%}ul{padding:0}.err{color:#ff8a80}.ok{color:#7fd69a}small{display:block;color:#a9adb8}.hint{color:#a9adb8;font-size:14px}
.row{display:flex;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid #20232b}.row.sub{padding-left:18px}.nm{flex:1;min-width:0}.nm b{font-weight:600}.nm small{display:block}
.acts{display:flex;gap:6px;flex-shrink:0}.b{margin:0;padding:6px 12px;border-radius:14px;border:0;background:#2f333d;color:#f2f0ea;font-size:13px;font-weight:500;text-decoration:none;cursor:pointer}.b.del{background:#5a2a26}
details summary{list-style:none;cursor:pointer}details summary::-webkit-details-marker{display:none}h3 small{color:#a9adb8;font-weight:400}.pics{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px}.pics figure{margin:0}.pics img{width:100%;height:150px;object-fit:cover;border-radius:8px;background:#181a20}.pics figcaption{font-size:12px;color:#a9adb8;word-break:break-all;display:flex;gap:6px;align-items:center;justify-content:space-between}
</style></head><body>
<h1>Загрузка комиксов на Switch</h1>
<label for="series">Серия</label>
<select id="series"></select><input type="text" id="seriesNew" placeholder="Название новой серии" hidden>
<label for="vol">Том (папка внутри серии)</label>
<select id="vol"></select><input type="text" id="volNew" placeholder="Название нового тома" hidden>
<div id="dest">Файлы будут сохранены на карту памяти в папку<br><b id="path"></b></div>
<div id="drop">Перетащите сюда комиксы (CBZ, ZIP, CBR, RAR, 7Z) или книги (EPUB, FB2, TXT), словари StarDict, либо целую папку<br><button id="pick" type="button">Выбрать файлы</button> <button id="pickDir" type="button">Выбрать папку</button></div>
<p class="hint">Папка загружается вместе со структурой. Если серия выше не выбрана, папка станет серией, а её подпапки — томами. Если серия выбрана, папка станет томом в ней. Книги всегда сохраняются в папку books.</p>
<input type="file" id="files" multiple accept=".cbz,.zip,.cbr,.rar,.cb7,.7z,.epub,.fb2,.txt,.ifo,.idx,.dict,.dz,.syn,.gz,.tgz,.bz2,.xz" hidden><input type="file" id="dir" webkitdirectory multiple hidden>
<ul id="list"></ul>
<h2 style="margin-top:40px">На карте памяти</h2>
<p class="hint">Всё, что уже лежит на Switch. Можно скачать файл обратно на компьютер, переименовать или удалить.</p>
<div id="lib">Загрузка…</div>
<script>const L={saved:'Сохранённые картинки',mb:'МБ',kb:'КБ',dl:'Скачать',ren:'Переименовать',del:'Удалить',books:'Книги',comics:'Комиксы',none:'Пусто',done:'прочитано',ch:'глав',read:'прочитано',askDel:'Удалить с карты памяти насовсем?',askRen:'Новое название',err:'Не удалось загрузить список'};</script>
<script src="/lib.js"></script>
<h2 style="margin-top:40px">Резервная копия</h2>
<p class="hint">Прогресс чтения, закладки, статистика и настройки — всё, что хранится в state.json. Сохраните копию перед переустановкой или чтобы перенести прогресс на другую карту памяти.</p>
<a href="/api/state" download><button type="button">Скачать копию</button></a> <button id="restore" type="button">Восстановить из файла</button>
<input type="file" id="stf" accept=".json,application/json" hidden><p id="stmsg" class="hint"></p>
<script>
const $=id=>document.getElementById(id);let tree=[];const OK=/\.(cbz|zip|cbr|rar|cb7|7z|epub|fb2|txt|ifo|idx|dict|dz|syn|gz|tgz|bz2|tbz2|tbz|xz|txz)$/i,DC=/\.(ifo|idx|dict|dz|syn|gz|tgz|bz2|tbz2|tbz|xz|txz)$/i;
function opt(sel,v,t){const o=document.createElement('option');o.value=v;o.textContent=t;sel.appendChild(o)}
function fillSeries(){const s=$('series');s.innerHTML='';opt(s,'','— прямо в библиотеку, без серии —');for(const x of tree)opt(s,'e:'+x.name,x.title);opt(s,'new','Новая серия…');fillVol()}
function fillVol(){const v=$('vol'),sv=$('series').value;v.innerHTML='';opt(v,'','— без тома —');const x=tree.find(t=>'e:'+t.name===sv);if(x)for(const n of x.vols)opt(v,'e:'+n.name,n.title);if(sv)opt(v,'new','Новый том…');v.disabled=!sv;upd()}
function cur(){const sv=$('series').value,vv=$('vol').value;const s=sv==='new'?$('seriesNew').value.trim():sv.slice(2);const v=!s?'':vv==='new'?$('volNew').value.trim():vv.slice(2);return{s,v}}
function upd(){$('seriesNew').hidden=$('series').value!=='new';$('volNew').hidden=$('vol').value!=='new';const{s,v}=cur();$('path').textContent='comics'+(s?'/'+s:'')+(v?'/'+v:'')}
$('series').onchange=fillVol;$('vol').onchange=upd;$('seriesNew').oninput=upd;$('volNew').oninput=upd;
fetch('/api/tree').then(r=>r.json()).then(a=>{tree=a;fillSeries()}).catch(()=>fillSeries());
let queue=[],busy=false;
function place(rel){const{s,v}=cur();if(!rel.length)return{s,v};if(s)return{s,v:rel.join(' - ')};return{s:rel[0],v:rel.slice(1).join(' - ')}}
function add(list){list.sort((a,b)=>(a.rel.join('/')+'/'+a.f.name).localeCompare(b.rel.join('/')+'/'+b.f.name,undefined,{numeric:true}));
for(const{f,rel}of list){if(!OK.test(f.name)){if(!/^\./.test(f.name)&&!/\.(jpe?g|png|webp|gif|xml|json|opf|ncx|css)$/i.test(f.name)){const li=document.createElement('li');li.className='err';li.textContent=f.name+' — пропущен: нужен комикс или книга';$('list').appendChild(li)}continue}const bk=/\.(epub|fb2|txt)$|\.fb2\.zip$/i.test(f.name),dc=DC.test(f.name);const{s,v}=bk||dc?{s:'',v:''}:place(rel);const li=document.createElement('li');li.innerHTML='<span></span><small></small><progress max="1" value="0"></progress>';li.firstChild.textContent=f.name;li.querySelector('small').textContent='в очереди → '+(dc?'словари':bk?'books':'comics'+(s?'/'+s:'')+(v?'/'+v:''));$('list').appendChild(li);queue.push({f,li,s,v})}run()}
function run(){if(busy)return;if(!queue.length){if(window.loadLib)loadLib();return}busy=true;const {f,li,s,v}=queue.shift();const x=new XMLHttpRequest();
x.open('PUT','/upload?series='+encodeURIComponent(s)+'&vol='+encodeURIComponent(v)+'&name='+encodeURIComponent(f.name));
x.upload.onprogress=e=>{li.querySelector('progress').value=e.loaded/e.total};
x.onload=()=>{const ok=x.status===200;li.className=ok?'ok':'err';li.firstChild.textContent=f.name+(ok?' — готово':' — ошибка');li.querySelector('small').textContent=ok?'сохранено: '+x.responseText:x.responseText;const p=li.querySelector('progress');if(p)p.remove();busy=false;run()};
x.onerror=()=>{li.className='err';li.firstChild.textContent=f.name+' — связь прервалась';busy=false;run()};
x.send(f)}
function walk(entry,rel,out){return new Promise(res=>{if(entry.isFile){entry.file(f=>{out.push({f,rel});res()},()=>res())}else if(entry.isDirectory){const rd=entry.createReader();const next=()=>rd.readEntries(async es=>{if(!es.length)return res();for(const e of es)await walk(e,rel.concat(entry.name),out);next()},()=>res());next()}else res()})}
$('pick').onclick=()=>$('files').click();$('pickDir').onclick=()=>$('dir').click();
$('files').onchange=e=>{add([...e.target.files].map(f=>({f,rel:[]})));e.target.value=''};
$('dir').onchange=e=>{add([...e.target.files].map(f=>({f,rel:f.webkitRelativePath.split('/').slice(0,-1)})));e.target.value=''};
const d=$('drop');d.ondragover=e=>{e.preventDefault();d.className='on'};d.ondragleave=()=>d.className='';
d.ondrop=async e=>{e.preventDefault();d.className='';const out=[];const ents=[...e.dataTransfer.items].map(i=>i.webkitGetAsEntry&&i.webkitGetAsEntry()).filter(Boolean);if(!ents.length)return add([...e.dataTransfer.files].map(f=>({f,rel:[]})));for(const en of ents)await walk(en,[],out);add(out)};
$('restore').onclick=()=>$('stf').click();
$('stf').onchange=async()=>{const f=$('stf').files[0];$('stf').value='';if(!f)return;if(!confirm('Заменить текущий прогресс, закладки и настройки данными из «'+f.name+'»?'))return;$('stmsg').textContent='Восстановление…';try{const r=await fetch('/api/state',{method:'PUT',body:f});$('stmsg').textContent=r.ok?'Готово: прогресс и настройки восстановлены':'Ошибка: '+await r.text()}catch(e){$('stmsg').textContent='Связь прервалась'}};
</script></body></html>)HTML";

static const char* PAGE_EN = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>NinComX — upload</title>
<style>
body{font-family:system-ui,sans-serif;background:#0b0c0f;color:#f2f0ea;margin:0;padding:24px;max-width:720px;margin:auto}
h1{font-size:24px}label{display:block;margin:16px 0 6px;color:#a9adb8}
select,input[type=text]{width:100%;box-sizing:border-box;padding:12px;border-radius:10px;border:1px solid #2f333d;background:#181a20;color:inherit;font-size:16px}
input[type=text]{margin-top:8px}
#dest{margin-top:16px;padding:12px 14px;border-radius:10px;background:#181a20;color:#a9adb8}#dest b{color:#f2f0ea;word-break:break-all}
#drop{margin-top:16px;padding:36px 16px;border:2px dashed #2f333d;border-radius:14px;text-align:center;color:#a9adb8}
#drop.on{border-color:#ff6b4a;color:#f2f0ea}
button{margin-top:12px;padding:12px 20px;border-radius:22px;border:0;background:#ff6b4a;color:#14110f;font-size:16px;font-weight:600}
li{margin:10px 0;list-style:none}progress{width:100%}ul{padding:0}.err{color:#ff8a80}.ok{color:#7fd69a}small{display:block;color:#a9adb8}.hint{color:#a9adb8;font-size:14px}
.row{display:flex;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid #20232b}.row.sub{padding-left:18px}.nm{flex:1;min-width:0}.nm b{font-weight:600}.nm small{display:block}
.acts{display:flex;gap:6px;flex-shrink:0}.b{margin:0;padding:6px 12px;border-radius:14px;border:0;background:#2f333d;color:#f2f0ea;font-size:13px;font-weight:500;text-decoration:none;cursor:pointer}.b.del{background:#5a2a26}
details summary{list-style:none;cursor:pointer}details summary::-webkit-details-marker{display:none}h3 small{color:#a9adb8;font-weight:400}.pics{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px}.pics figure{margin:0}.pics img{width:100%;height:150px;object-fit:cover;border-radius:8px;background:#181a20}.pics figcaption{font-size:12px;color:#a9adb8;word-break:break-all;display:flex;gap:6px;align-items:center;justify-content:space-between}
</style></head><body>
<h1>Upload comics to Switch</h1>
<label for="series">Series</label>
<select id="series"></select><input type="text" id="seriesNew" placeholder="New series name" hidden>
<label for="vol">Volume (folder inside the series)</label>
<select id="vol"></select><input type="text" id="volNew" placeholder="New volume name" hidden>
<div id="dest">Files will be saved to the SD card in the folder<br><b id="path"></b></div>
<div id="drop">Drop comics (CBZ, ZIP, CBR, RAR, 7Z) or books (EPUB, FB2, TXT), StarDict dictionaries here, or a whole folder<br><button id="pick" type="button">Choose files</button> <button id="pickDir" type="button">Choose folder</button></div>
<p class="hint">A folder is uploaded with its structure. If no series is selected above, the folder becomes a series and its subfolders become volumes. If a series is selected, the folder becomes a volume in it. Books always go to the books folder.</p>
<input type="file" id="files" multiple accept=".cbz,.zip,.cbr,.rar,.cb7,.7z,.epub,.fb2,.txt,.ifo,.idx,.dict,.dz,.syn,.gz,.tgz,.bz2,.xz" hidden><input type="file" id="dir" webkitdirectory multiple hidden>
<ul id="list"></ul>
<h2 style="margin-top:40px">On the memory card</h2>
<p class="hint">Everything already on the Switch. Download a file back to the computer, rename it or delete it.</p>
<div id="lib">Loading…</div>
<script>const L={saved:'Saved pictures',mb:'MB',kb:'KB',dl:'Download',ren:'Rename',del:'Delete',books:'Books',comics:'Comics',none:'Empty',done:'finished',ch:'chapters',read:'finished',askDel:'Delete from the memory card for good?',askRen:'New name',err:'Could not load the list'};</script>
<script src="/lib.js"></script>
<h2 style="margin-top:40px">Backup</h2>
<p class="hint">Reading progress, bookmarks, statistics and settings: everything kept in state.json. Save a copy before reinstalling or to move your progress to another memory card.</p>
<a href="/api/state" download><button type="button">Download backup</button></a> <button id="restore" type="button">Restore from file</button>
<input type="file" id="stf" accept=".json,application/json" hidden><p id="stmsg" class="hint"></p>
<script>
const $=id=>document.getElementById(id);let tree=[];const OK=/\.(cbz|zip|cbr|rar|cb7|7z|epub|fb2|txt|ifo|idx|dict|dz|syn|gz|tgz|bz2|tbz2|tbz|xz|txz)$/i,DC=/\.(ifo|idx|dict|dz|syn|gz|tgz|bz2|tbz2|tbz|xz|txz)$/i;
function opt(sel,v,t){const o=document.createElement('option');o.value=v;o.textContent=t;sel.appendChild(o)}
function fillSeries(){const s=$('series');s.innerHTML='';opt(s,'','— straight into the library, no series —');for(const x of tree)opt(s,'e:'+x.name,x.title);opt(s,'new','New series…');fillVol()}
function fillVol(){const v=$('vol'),sv=$('series').value;v.innerHTML='';opt(v,'','— no volume —');const x=tree.find(t=>'e:'+t.name===sv);if(x)for(const n of x.vols)opt(v,'e:'+n.name,n.title);if(sv)opt(v,'new','New volume…');v.disabled=!sv;upd()}
function cur(){const sv=$('series').value,vv=$('vol').value;const s=sv==='new'?$('seriesNew').value.trim():sv.slice(2);const v=!s?'':vv==='new'?$('volNew').value.trim():vv.slice(2);return{s,v}}
function upd(){$('seriesNew').hidden=$('series').value!=='new';$('volNew').hidden=$('vol').value!=='new';const{s,v}=cur();$('path').textContent='comics'+(s?'/'+s:'')+(v?'/'+v:'')}
$('series').onchange=fillVol;$('vol').onchange=upd;$('seriesNew').oninput=upd;$('volNew').oninput=upd;
fetch('/api/tree').then(r=>r.json()).then(a=>{tree=a;fillSeries()}).catch(()=>fillSeries());
let queue=[],busy=false;
function place(rel){const{s,v}=cur();if(!rel.length)return{s,v};if(s)return{s,v:rel.join(' - ')};return{s:rel[0],v:rel.slice(1).join(' - ')}}
function add(list){list.sort((a,b)=>(a.rel.join('/')+'/'+a.f.name).localeCompare(b.rel.join('/')+'/'+b.f.name,undefined,{numeric:true}));
for(const{f,rel}of list){if(!OK.test(f.name)){if(!/^\./.test(f.name)&&!/\.(jpe?g|png|webp|gif|xml|json|opf|ncx|css)$/i.test(f.name)){const li=document.createElement('li');li.className='err';li.textContent=f.name+' — skipped: not a comic or a book';$('list').appendChild(li)}continue}const bk=/\.(epub|fb2|txt)$|\.fb2\.zip$/i.test(f.name),dc=DC.test(f.name);const{s,v}=bk||dc?{s:'',v:''}:place(rel);const li=document.createElement('li');li.innerHTML='<span></span><small></small><progress max="1" value="0"></progress>';li.firstChild.textContent=f.name;li.querySelector('small').textContent='queued → '+(dc?'dictionaries':bk?'books':'comics'+(s?'/'+s:'')+(v?'/'+v:''));$('list').appendChild(li);queue.push({f,li,s,v})}run()}
function run(){if(busy)return;if(!queue.length){if(window.loadLib)loadLib();return}busy=true;const {f,li,s,v}=queue.shift();const x=new XMLHttpRequest();
x.open('PUT','/upload?series='+encodeURIComponent(s)+'&vol='+encodeURIComponent(v)+'&name='+encodeURIComponent(f.name));
x.upload.onprogress=e=>{li.querySelector('progress').value=e.loaded/e.total};
x.onload=()=>{const ok=x.status===200;li.className=ok?'ok':'err';li.firstChild.textContent=f.name+(ok?' — done':' — error');li.querySelector('small').textContent=ok?'saved: '+x.responseText:x.responseText;const p=li.querySelector('progress');if(p)p.remove();busy=false;run()};
x.onerror=()=>{li.className='err';li.firstChild.textContent=f.name+' — connection lost';busy=false;run()};
x.send(f)}
function walk(entry,rel,out){return new Promise(res=>{if(entry.isFile){entry.file(f=>{out.push({f,rel});res()},()=>res())}else if(entry.isDirectory){const rd=entry.createReader();const next=()=>rd.readEntries(async es=>{if(!es.length)return res();for(const e of es)await walk(e,rel.concat(entry.name),out);next()},()=>res());next()}else res()})}
$('pick').onclick=()=>$('files').click();$('pickDir').onclick=()=>$('dir').click();
$('files').onchange=e=>{add([...e.target.files].map(f=>({f,rel:[]})));e.target.value=''};
$('dir').onchange=e=>{add([...e.target.files].map(f=>({f,rel:f.webkitRelativePath.split('/').slice(0,-1)})));e.target.value=''};
const d=$('drop');d.ondragover=e=>{e.preventDefault();d.className='on'};d.ondragleave=()=>d.className='';
d.ondrop=async e=>{e.preventDefault();d.className='';const out=[];const ents=[...e.dataTransfer.items].map(i=>i.webkitGetAsEntry&&i.webkitGetAsEntry()).filter(Boolean);if(!ents.length)return add([...e.dataTransfer.files].map(f=>({f,rel:[]})));for(const en of ents)await walk(en,[],out);add(out)};
$('restore').onclick=()=>$('stf').click();
$('stf').onchange=async()=>{const f=$('stf').files[0];$('stf').value='';if(!f)return;if(!confirm('Replace the current progress, bookmarks and settings with "'+f.name+'"?'))return;$('stmsg').textContent='Restoring…';try{const r=await fetch('/api/state',{method:'PUT',body:f});$('stmsg').textContent=r.ok?'Done: progress and settings restored':'Error: '+await r.text()}catch(e){$('stmsg').textContent='Connection lost'}};
</script></body></html>)HTML";

static const char* LIB_JS = R"JS(
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const mb=n=>n>=1048576?(n/1048576).toFixed(1)+' '+L.mb:Math.max(1,Math.round(n/1024))+' '+L.kb;
const pct=x=>Math.round(x*100)+'%';
function btns(p,file){return '<span class="acts">'+(file?'<a class="b" href="/api/download?path='+encodeURIComponent(p)+'" download>'+L.dl+'</a>':'')+'<button class="b" data-ren="'+esc(p)+'">'+L.ren+'</button><button class="b del" data-del="'+esc(p)+'">'+L.del+'</button></span>'}
async function loadLib(){const box=document.getElementById('lib');try{const r=await fetch('/api/library');const d=await r.json();let h='';
h+='<h3>'+L.books+' <small>'+d.books.length+'</small></h3>';
if(!d.books.length)h+='<p class="hint">'+L.none+'</p>';
for(const b of d.books)h+='<div class="row"><div class="nm"><b>'+esc(b.title)+'</b><small>'+esc(b.author||'')+(b.author?' · ':'')+mb(b.size)+(b.done?' · '+L.done:b.pct>0?' · '+pct(b.pct):'')+'</small></div>'+btns(b.path,true)+'</div>';
if(d.saved&&d.saved.length){h+='<h3>'+L.saved+' <small>'+d.saved.length+'</small></h3><div class="pics">';for(const p of d.saved)h+='<figure><a href="/api/download?path='+encodeURIComponent(p.path)+'" download><img loading="lazy" src="/api/download?view=1&path='+encodeURIComponent(p.path)+'"></a><figcaption>'+esc(p.title)+'<button class="b del" data-del="'+esc(p.path)+'">'+L.del+'</button></figcaption></figure>';h+='</div>'}
h+='<h3>'+L.comics+' <small>'+d.comics.length+'</small></h3>';
if(!d.comics.length)h+='<p class="hint">'+L.none+'</p>';
for(const s of d.comics){const read=s.items.filter(i=>i.done).length;
h+='<details><summary><div class="row"><div class="nm"><b>'+esc(s.title)+'</b><small>'+s.items.length+' '+L.ch+' · '+mb(s.size)+(read?' · '+L.read+' '+read:'')+'</small></div>'+btns(s.path,s.file)+'</div></summary>';
if(!s.file)for(const i of s.items)h+='<div class="row sub"><div class="nm">'+esc(i.title)+'<small>'+mb(i.size)+(i.done?' · '+L.done:i.pct>0?' · '+pct(i.pct):'')+'</small></div>'+btns(i.path,i.file)+'</div>';
h+='</details>'}
box.innerHTML=h;
box.querySelectorAll('[data-del]').forEach(e=>e.onclick=async ev=>{ev.preventDefault();const p=e.dataset.del;if(!confirm(L.askDel+'\n'+p.replace(/^sdmc:\//,'')))return;const r=await fetch('/api/delete?path='+encodeURIComponent(p),{method:'POST'});if(!r.ok)alert(await r.text());loadLib()});
box.querySelectorAll('[data-ren]').forEach(e=>e.onclick=async ev=>{ev.preventDefault();const p=e.dataset.ren;const row=e.closest('.row');const cur=row.querySelector('b')?row.querySelector('b').textContent:row.querySelector('.nm').firstChild.textContent;const n=prompt(L.askRen,cur);if(!n||n===cur)return;const r=await fetch('/api/rename?path='+encodeURIComponent(p)+'&name='+encodeURIComponent(n),{method:'POST'});if(!r.ok)alert(await r.text());loadLib()});
}catch(e){box.textContent=L.err}}
loadLib();
)JS";

static bool sendAll(int c, const char* p, size_t n) {
	while (n) {
		ssize_t k = send(c, p, n, 0);
		if (k <= 0) return false;
		p += k;
		n -= (size_t)k;
	}
	return true;
}

static void respond(int c, int code, const std::string& type, const std::string& body, const std::string& extra = "") {
	const char* msg = code == 200 ? "OK" : code == 400 ? "Bad Request" : code == 404 ? "Not Found" : code == 413 ? "Payload Too Large" : "Internal Server Error";
	char head[512];
	snprintf(head, sizeof head, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\n%s\r\n", code, msg,
	         type.c_str(), body.size(), extra.c_str());
	if (sendAll(c, head, strlen(head))) sendAll(c, body.data(), body.size());
}

/** Runs fn on the main thread and waits for it (the state belongs to the main thread). */
static bool onMain(std::function<void()> fn) {
	auto done = std::make_shared<std::promise<void>>();
	auto fut = done->get_future();
	W.toMain([fn, done] {
		fn();
		done->set_value();
	});
	return fut.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
}

static std::string urlDecode(const std::string& s) {
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
			out += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
			i += 2;
		} else if (s[i] == '+') out += ' ';
		else out += s[i];
	}
	return out;
}

static std::string jsonStr(const std::string& s) { return json(validUtf8(s.data(), s.size()) ? s : std::string("?")).dump(); }

bool UploadServer::start(int port, std::map<std::string, std::string> nm, std::string& err) {
	names = std::move(nm);
	if (!netInit()) {
		err = tr("Сеть недоступна");
		return false;
	}
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) {
		err = tr("Не удалось открыть сокет");
		return false;
	}
	int one = 1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	sockaddr_in a{};
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)port);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (sockaddr*)&a, sizeof a) < 0 || listen(fd, 4) < 0) {
		err = trf("Порт %d занят (%s)", port, strerror(errno));
		close(fd);
		fd = -1;
		return false;
	}
	quit = false;
	th = std::thread([this] { loop(); });
	logLine("upload server on port " + std::to_string(port));
	return true;
}

void UploadServer::stop() {
	if (!th.joinable()) return;
	quit = true;
	th.join();
	if (fd >= 0) close(fd);
	fd = -1;
	netExit();
	logLine("upload server stopped");
}

std::vector<UploadServer::Item> UploadServer::items() {
	std::lock_guard<std::mutex> lk(m);
	return list;
}

void UploadServer::loop() {
	while (!quit) {
		fd_set rs;
		FD_ZERO(&rs);
		FD_SET(fd, &rs);
		timeval tv{0, 200000};
		int r = select(fd + 1, &rs, nullptr, nullptr, &tv);
		if (r <= 0) continue;
		int c = accept(fd, nullptr, nullptr);
		if (c < 0) continue;
		timeval to{20, 0};
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof to);
		setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &to, sizeof to);
		handle(c);
		close(c);
	}
}

std::string UploadServer::tree() {
	std::string out = "[";
	bool first = true;
	auto title = [&](const std::string& path, const std::string& n) {
		auto it = names.find(path);
		return it != names.end() ? it->second : n;
	};
	for (auto& n : listNames(ROOT)) {
		std::string p = std::string(ROOT) + "/" + n;
		if (kindOf(n) != Kind::Dir) continue;
		std::string vols;
		for (auto& v : listNames(p)) {
			if (kindOf(v) != Kind::Dir) continue;
			bool hasBooks = false;
			for (auto& x : listNames(p + "/" + v))
				if (kindOf(x) == Kind::Zip || kindOf(x) == Kind::Dir) hasBooks = true;
			if (!hasBooks) continue;
			if (!vols.empty()) vols += ",";
			vols += "{\"name\":" + jsonStr(v) + ",\"title\":" + jsonStr(title(p + "/" + v, v)) + "}";
		}
		if (!first) out += ",";
		first = false;
		out += "{\"name\":" + jsonStr(n) + ",\"title\":" + jsonStr(title(p, n)) + ",\"vols\":[" + vols + "]}";
	}
	return out + "]";
}


// ---------- the library on the memory card ----------

static bool isDirPath(const std::string& p) {
	struct stat st;
	return stat(sdPath(p).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/** Only files of the library may be touched from the page. */
static bool libraryPath(const std::string& p) {
	bool inside = (p.rfind("sdmc:/comics/", 0) == 0 && p.size() > 13) || (p.rfind("sdmc:/books/", 0) == 0 && p.size() > 12) ||
	              (p.rfind("sdmc:/switch/nincomx/saved/", 0) == 0 && p.size() > 27);
	return inside && p.find("/../") == std::string::npos && p.find("/./") == std::string::npos && p.back() != '/' &&
	       (p.size() < 3 || p.compare(p.size() - 3, 3, "/..") != 0) && p.find('\\') == std::string::npos;
}

static long long treeSize(const std::string& p, int depth = 0) {
	if (!isDirPath(p)) return std::max(0LL, fileSize(p));
	long long n = 0;
	if (depth < 6)
		for (auto& e : listNames(p)) n += treeSize(p + "/" + e, depth + 1);
	return n;
}

std::string UploadServer::library() {
	// the state is read on the main thread, the card here
	auto snap = std::make_shared<json>();
	onMain([snap] {
		for (const char* k : {"names", "progress", "books", "bookmeta", "btitle"})
			if (S.contains(k)) (*snap)[k] = S[k];
	});
	const json& st = *snap;
	auto name = [&](const std::string& path, const std::string& fallback) {
		if (st.contains("names") && st["names"].is_object() && st["names"].contains(path) && st["names"][path].is_string())
			return st["names"][path].get<std::string>();
		return fallback;
	};
	auto chapter = [&](const std::string& path, bool file) {
		json it = {{"path", path}, {"title", name(path, file ? stripExt(baseName(path)) : baseName(path))}, {"size", treeSize(path)}, {"file", file}};
		double pct = 0;
		bool done = false;
		if (st.contains("progress") && st["progress"].is_object() && st["progress"].contains(path) && st["progress"][path].is_object()) {
			const json& pr = st["progress"][path];
			int n = pr.value("n", 0), pg = pr.value("p", 0);
			done = pr.value("d", false);
			if (n > 0) pct = (pg + 1) / (double)n;
		}
		it["pct"] = pct;
		it["done"] = done;
		return it;
	};
	json comics = json::array();
	for (auto& e : listNames("sdmc:/comics")) {
		if (e.empty() || e[0] == '.') continue;
		std::string p = "sdmc:/comics/" + e;
		bool dir = isDirPath(p);
		if (!dir && kindOf(e) != Kind::Zip) continue;
		json s = {{"path", p}, {"title", name(p, dir ? e : stripExt(e))}, {"file", !dir}, {"items", json::array()}};
		long long size = 0;
		if (!dir) {
			json c = chapter(p, true);
			size = c["size"].get<long long>();
			s["items"].push_back(c);
		} else {
			// chapters: archives and folders of pictures, also inside volume folders
			std::vector<std::pair<std::string, int>> stack = {{p, 0}};
			while (!stack.empty()) {
				auto [dirPath, depth] = stack.back();
				stack.pop_back();
				bool pictures = false;
				std::vector<std::string> subdirs;
				for (auto& c : listNames(dirPath)) {
					if (c.empty() || c[0] == '.') continue;
					std::string cp = dirPath + "/" + c;
					Kind k = kindOf(c);
					if (k == Kind::Zip && !isDirPath(cp)) {
						json ch = chapter(cp, true);
						size += ch["size"].get<long long>();
						s["items"].push_back(ch);
					} else if (k == Kind::Img) pictures = true;
					else if (depth < 3 && isDirPath(cp)) subdirs.push_back(cp);
				}
				if (pictures && dirPath != p) {
					json ch = chapter(dirPath, false);
					size += ch["size"].get<long long>();
					s["items"].push_back(ch);
				}
				for (auto it = subdirs.rbegin(); it != subdirs.rend(); ++it) stack.push_back({*it, depth + 1});
			}
			if (s["items"].empty() && size == 0) size = treeSize(p);
		}
		s["size"] = size;
		comics.push_back(s);
	}
	json books = json::array();
	std::vector<std::pair<std::string, int>> stack = {{"sdmc:/books", 0}};
	while (!stack.empty()) {
		auto [dirPath, depth] = stack.back();
		stack.pop_back();
		for (auto& c : listNames(dirPath)) {
			if (c.empty() || c[0] == '.') continue;
			std::string cp = dirPath + "/" + c;
			if (isBookFile(c) && !isDirPath(cp)) {
				std::string title = stripExt(c), author;
				if (st.contains("bookmeta") && st["bookmeta"].is_object() && st["bookmeta"].contains(cp) && st["bookmeta"][cp].is_object()) {
					std::string t = st["bookmeta"][cp].value("t", "");
					if (!t.empty()) title = t;
					author = st["bookmeta"][cp].value("a", "");
				}
				if (st.contains("btitle") && st["btitle"].is_object() && st["btitle"].contains(cp) && st["btitle"][cp].is_string())
					title = st["btitle"][cp].get<std::string>();
				double pct = 0;
				bool done = false;
				if (st.contains("books") && st["books"].is_object() && st["books"].contains(cp) && st["books"][cp].is_object()) {
					pct = st["books"][cp].value("p", 0.0);
					done = st["books"][cp].value("d", false) || pct >= 0.995;
				}
				books.push_back({{"path", cp}, {"title", title}, {"author", author}, {"size", std::max(0LL, fileSize(cp))}, {"pct", pct}, {"done", done}});
			} else if (depth < 3 && isDirPath(cp))
				stack.push_back({cp, depth + 1});
		}
	}
	json saved = json::array();
	for (auto& n : listNames("sdmc:/switch/nincomx/saved")) {
		std::string l = lowerAscii(n);
		if (l.size() > 4 && (l.compare(l.size() - 4, 4, ".jpg") == 0 || l.compare(l.size() - 4, 4, ".png") == 0))
			saved.push_back({{"path", "sdmc:/switch/nincomx/saved/" + n}, {"title", n}, {"size", std::max(0LL, fileSize("sdmc:/switch/nincomx/saved/" + n))}});
	}
	return json({{"comics", comics}, {"books", books}, {"saved", saved}}).dump(-1, ' ', false, json::error_handler_t::replace);
}

static std::string downloadName(const std::string& path) {
	std::string b = baseName(path), a;
	for (unsigned char ch : b) a += (ch < 0x20 || ch == '"' || ch == '\\') ? '_' : (char)ch;
	return a;
}

static std::string pctEncode(const std::string& s) {
	std::string o;
	char h[4];
	for (unsigned char ch : s)
		if (isalnum(ch) || ch == '.' || ch == '-' || ch == '_') o += (char)ch;
		else {
			snprintf(h, sizeof h, "%%%02X", ch);
			o += h;
		}
	return o;
}

void UploadServer::sendFile(int c, const std::string& path, bool inlineImage) {
	FILE* f = fopen(sdPath(path).c_str(), "rb");
	long long size = fileSize(path);
	if (!f || size < 0) {
		if (f) fclose(f);
		return respond(c, 404, "text/plain", "not found");
	}
	std::string ascii = asciiName(baseName(path));
	char head[1024];
	if (inlineImage)
		snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\nContent-Length: %lld\r\nConnection: close\r\nCache-Control: max-age=3600\r\n\r\n", size);
	else
		snprintf(head, sizeof head,
		         "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %lld\r\nConnection: close\r\n"
		         "Content-Disposition: attachment; filename=\"%s\"; filename*=UTF-8''%s\r\n\r\n",
		         size, ascii.c_str(), pctEncode(downloadName(path)).c_str());
	if (!sendAll(c, head, strlen(head))) {
		fclose(f);
		return;
	}
	std::vector<char> buf(256 * 1024);
	size_t n;
	while (!quit && (n = fread(buf.data(), 1, buf.size(), f)) > 0)
		if (!sendAll(c, buf.data(), n)) break;
	fclose(f);
}

void UploadServer::handle(int c) {
	std::string req;
	char buf[8192];
	size_t end = std::string::npos;
	while ((end = req.find("\r\n\r\n")) == std::string::npos) {
		if (req.size() > 32768) return;
		ssize_t k = recv(c, buf, sizeof buf, 0);
		if (k <= 0) return;
		req.append(buf, (size_t)k);
	}
	std::string head = req.substr(0, end), body = req.substr(end + 4);
	size_t sp1 = head.find(' '), sp2 = head.find(' ', sp1 + 1), nl = head.find("\r\n");
	if (sp1 == std::string::npos || sp2 == std::string::npos) return;
	std::string method = head.substr(0, sp1), target = head.substr(sp1 + 1, sp2 - sp1 - 1);
	long long len = -1;
	bool expect = false;
	for (size_t pos = nl; pos != std::string::npos && pos < head.size();) {
		size_t next = head.find("\r\n", pos + 2);
		std::string line = head.substr(pos + 2, next == std::string::npos ? std::string::npos : next - pos - 2);
		size_t colon = line.find(':');
		if (colon != std::string::npos) {
			std::string k = lowerAscii(line.substr(0, colon)), v = line.substr(colon + 1);
			while (!v.empty() && v[0] == ' ') v.erase(0, 1);
			if (k == "content-length") len = atoll(v.c_str());
			if (k == "expect" && lowerAscii(v).find("100-continue") != std::string::npos) expect = true;
		}
		pos = next;
	}
	std::string path = target;
	std::map<std::string, std::string> q;
	size_t qm = target.find('?');
	if (qm != std::string::npos) {
		path = target.substr(0, qm);
		std::string qs = target.substr(qm + 1);
		size_t i = 0;
		while (i <= qs.size()) {
			size_t amp = qs.find('&', i);
			if (amp == std::string::npos) amp = qs.size();
			std::string kv = qs.substr(i, amp - i);
			size_t eq = kv.find('=');
			if (eq != std::string::npos) q[urlDecode(kv.substr(0, eq))] = urlDecode(kv.substr(eq + 1));
			i = amp + 1;
		}
	}
	if (method == "GET" && path == "/") return respond(c, 200, "text/html; charset=utf-8", langEn() ? PAGE_EN : PAGE);
	if (method == "GET" && path == "/api/tree") return respond(c, 200, "application/json", tree());
	if (method == "GET" && path == "/lib.js") return respond(c, 200, "application/javascript; charset=utf-8", LIB_JS);
	if (method == "GET" && path == "/api/library") return respond(c, 200, "application/json", library());
	if (method == "GET" && path == "/api/download") {
		std::string p = q.count("path") ? q["path"] : "";
		if (!libraryPath(p) || isDirPath(p)) return respond(c, 400, "text/plain", "bad path");
		return sendFile(c, p, q.count("view") > 0);
	}
	if (method == "POST" && path == "/api/delete") {
		std::string p = q.count("path") ? q["path"] : "";
		if (!libraryPath(p) || !pathExists(p)) return respond(c, 400, "text/plain; charset=utf-8", tr("нельзя удалить"));
		logLine("delete from the web page: " + p);
		if (!removeTree(p) && pathExists(p)) return respond(c, 500, "text/plain; charset=utf-8", tr("не удалось удалить"));
		bool book = p.rfind("sdmc:/books/", 0) == 0;
		onMain([p, book] {
			if (book) forgetBook(p);
			else {
				forgetTree(p);
				for (const char* k : {"series", "fav", "tags"})
					if (S.contains(k) && S[k].is_object()) S[k].erase(p);
			}
			libraryDirty = true;
			saveState();
		});
		return respond(c, 200, "text/plain", "ok");
	}
	if (method == "POST" && path == "/api/rename") {
		std::string p = q.count("path") ? q["path"] : "", n = q.count("name") ? q["name"] : "";
		while (!n.empty() && isspace((unsigned char)n.back())) n.pop_back();
		while (!n.empty() && isspace((unsigned char)n[0])) n.erase(0, 1);
		if (!libraryPath(p) || n.empty() || n.size() > 200 || !validUtf8(n.data(), n.size())) return respond(c, 400, "text/plain; charset=utf-8", tr("нельзя переименовать"));
		bool book = p.rfind("sdmc:/books/", 0) == 0;
		onMain([p, n, book] {
			const char* k = book ? "btitle" : "names";
			if (!S[k].is_object()) S[k] = json::object();
			S[k][p] = n;
			libraryDirty = true;
			saveState();
		});
		return respond(c, 200, "text/plain", "ok");
	}

	if (method == "GET" && path == "/api/state") {
		auto out = std::make_shared<std::string>();
		if (!onMain([out] { *out = S.dump(1, '\t', false, json::error_handler_t::replace); })) return respond(c, 500, "text/plain", "busy");
		char name[96];
		time_t now = time(nullptr);
		struct tm lt;
		localtime_r(&now, &lt);
		strftime(name, sizeof name, "nincomx-backup-%Y-%m-%d.json", &lt);
		return respond(c, 200, "application/json", *out, std::string("Content-Disposition: attachment; filename=\"") + name + "\"\r\n");
	}
	if (method == "PUT" && path == "/api/state") {
		if (expect) sendAll(c, "HTTP/1.1 100 Continue\r\n\r\n", 25);
		if (len <= 0 || len > 32 * 1024 * 1024) return respond(c, 413, "text/plain; charset=utf-8", tr("файл слишком большой или пустой"));
		while ((long long)body.size() < len) {
			ssize_t k = recv(c, buf, sizeof buf, 0);
			if (k <= 0) break;
			body.append(buf, (size_t)k);
		}
		if ((long long)body.size() < len) return respond(c, 400, "text/plain; charset=utf-8", tr("файл получен не полностью"));
		json parsed = json::parse(body, nullptr, false);
		if (parsed.is_discarded() || !parsed.is_object()) return respond(c, 400, "text/plain; charset=utf-8", tr("это не резервная копия NinComX"));
		bool looks = false;
		for (const char* k : {"progress", "books", "stats", "lang", "tab", "names", "bk_px", "fit", "lastBook", "bmarks"})
			if (parsed.contains(k)) looks = true;
		if (!looks) return respond(c, 400, "text/plain; charset=utf-8", tr("это не резервная копия NinComX"));
		auto st = std::make_shared<json>(std::move(parsed));
		bool ok = onMain([st] {
			S = std::move(*st);
			saveStateNow();
			refreshLang();
			libraryDirty = true;
			app::toast(tr("Резервная копия восстановлена"));
		});
		logLine("state restored from the web page");
		return respond(c, ok ? 200 : 500, "text/plain; charset=utf-8", ok ? "ok" : "busy");
	}
	if (method == "PUT" && path == "/upload") {
		if (expect) sendAll(c, "HTTP/1.1 100 Continue\r\n\r\n", 25);
		std::string resp;
		bool ok = upload(c, q, len, body, resp);
		return respond(c, ok ? 200 : (resp.empty() ? 500 : 400), "text/plain; charset=utf-8", resp.empty() ? tr("ошибка") : resp);
	}
	respond(c, 404, "text/plain", "not found");
}

// ---------- dictionaries ----------

static bool isDictArchive(const std::string& name) {
	std::string l = lowerAscii(name);
	for (const char* e : {".tar.gz", ".tgz", ".tar.bz2", ".tbz2", ".tbz", ".tar.xz", ".txz"}) {
		size_t n = strlen(e);
		if (l.size() > n && l.compare(l.size() - n, n, e) == 0) return true;
	}
	return false;
}

static bool zipHasDictionary(const std::string& path) {
	std::vector<ZipEntry> z;
	std::string err;
	if (lowerAscii(path).find(".zip") == std::string::npos || !readZipIndex(path, z, err)) return false;
	for (auto& e : z)
		if (lowerAscii(e.name).size() > 4 && lowerAscii(e.name).compare(e.name.size() - 4, 4, ".ifo") == 0) return true;
	return false;
}

/** Writes the dictionary files of an archive into the dictionary folder; returns how many. */
static int extractDictionary(const std::string& path) {
	std::string dir = Dictionaries::DIR;
	mkdirs(dir);
	int n = 0;
	auto save = [&](const std::string& inner, const std::vector<uint8_t>& data) {
		std::string b = asciiName(cleanName(baseName(inner)));
		if (b.empty() || !isDictFile(b)) return;
		if (writeAll(dir + "/" + b, data.data(), data.size())) n++;
	};
	std::string err;
	std::vector<ZipEntry> z;
	if (lowerAscii(path).find(".zip") != std::string::npos && readZipIndex(path, z, err)) {
		for (auto& e : z)
			if (isDictFile(baseName(e.name))) {
				std::vector<uint8_t> d;
				if (readZipEntry(path, e, d, err)) save(e.name, d);
			}
		return n;
	}
	ArcReader ar;
	std::vector<std::string> names;
	if (!ar.open(path, names, err)) return 0;
	for (int i = 0; i < (int)names.size(); i++)
		if (isDictFile(baseName(names[i]))) {
			std::vector<uint8_t> d;
			if (ar.read(i, d, err)) save(names[i], d);
		}
	return n;
}

bool UploadServer::upload(int c, const std::map<std::string, std::string>& q, long long len, std::string& body, std::string& resp) {
	auto get = [&](const char* k) {
		auto it = q.find(k);
		return it == q.end() ? std::string() : it->second;
	};
	std::string origName = cleanName(get("name")), origSeries = cleanName(get("series"));
	std::string origVol = origSeries.empty() ? "" : cleanName(get("vol"));
	std::string name = asciiName(origName), series = asciiName(origSeries), vol = series.empty() ? "" : asciiName(origVol);
	bool book = isBookFile(name);
	bool dictFile = isDictFile(name), dictArc = isDictArchive(name);
	if (dictFile || dictArc) book = false;
	if (name.empty() || (kindOf(name) != Kind::Zip && !book && !dictFile && !dictArc)) {
		resp = tr("нужен комикс (.cbz, .zip, .cbr, .rar, .7z) или книга (.epub, .fb2, .txt)");
		return false;
	}
	if (len <= 0) {
		resp = tr("пустой файл");
		return false;
	}
	std::string rel = dictFile || dictArc ? std::string("switch/nincomx/dict")
	                  : book             ? std::string("books")
	                                     : "comics" + (series.empty() ? "" : "/" + series) + (vol.empty() ? "" : "/" + vol);
	std::string dir = "sdmc:/" + rel, dest = dir + "/" + name, tmp = dest + ".part";
	size_t slot;
	{
		std::lock_guard<std::mutex> lk(m);
		Item it;
		it.name = rel + "/" + name;
		it.size = len;
		list.insert(list.begin(), it);
		slot = 0;
		ver++;
	}
	auto setItem = [&](long long got, int st, const std::string& e = "") {
		std::lock_guard<std::mutex> lk(m);
		// the newest item is at the front; this one may have moved down only if another upload started, which cannot happen (one at a time)
		Item& it = list[slot];
		it.got = got;
		if (st >= 0) it.state = (decltype(it.state))st;
		it.error = e;
		ver++;
	};
	auto fail = [&](const std::string& e) {
		logLine("upload error: " + e + " (" + dest + ")");
		remove(sdPath(tmp).c_str());
		setItem(0, Item::Error, e);
		resp = e;
		return false;
	};
	mkdirs(dir);
	remove(sdPath(tmp).c_str());
	FILE* f = fopen(sdPath(tmp).c_str(), "wb");
	if (!f) return fail(tr("не удалось создать файл на карте памяти"));
	std::vector<char> fbuf(256 * 1024);
	setvbuf(f, fbuf.data(), _IOFBF, fbuf.size());
	long long got = 0;
	double lastNote = 0;
	bool wErr = false;
	if (!body.empty()) {
		size_t n = (size_t)std::min<long long>((long long)body.size(), len);
		wErr = fwrite(body.data(), 1, n, f) != n;
		got = (long long)n;
	}
	std::vector<char> buf(128 * 1024);
	while (got < len && !wErr && !quit) {
		ssize_t k = recv(c, buf.data(), (size_t)std::min<long long>((long long)buf.size(), len - got), 0);
		if (k <= 0) break;
		if (fwrite(buf.data(), 1, (size_t)k, f) != (size_t)k) wErr = true;
		got += k;
		double now = nowMs();
		if (now - lastNote > 150) {
			lastNote = now;
			setItem(got, -1);
		}
	}
	if (fclose(f) != 0) wErr = true;
	if (wErr) return fail(tr("ошибка записи на карту памяти (нет места?)"));
	if (got != len) return fail(tr("файл получен не полностью"));
	remove(sdPath(dest).c_str());
	if (rename(sdPath(tmp).c_str(), sdPath(dest).c_str()) != 0) return fail(tr("не удалось переименовать файл"));
	if (fileSize(dest) != len) return fail(tr("файл не появился на карте памяти"));
	// a dictionary: single files are ready; an archive is unpacked into the dictionary folder
	if (dictArc || (kindOf(name) == Kind::Zip && zipHasDictionary(dest))) {
		int n = extractDictionary(dest);
		remove(sdPath(dest).c_str());
		if (n <= 0) return fail(tr("в архиве нет словаря StarDict (.ifo, .idx, .dict)"));
		W.toMain([] { DICT.changed(); });
		setItem(got, Item::Done);
		logLine("dictionary unpacked: " + name + " (" + std::to_string(n) + " files)");
		resp = trf("словарь сохранён в switch/nincomx/dict (файлов: %d)", n);
		return true;
	}
	if (dictFile) {
		W.toMain([] { DICT.changed(); });
		setItem(got, Item::Done);
		resp = rel + "/" + name;
		return true;
	}
	std::vector<std::pair<std::string, std::string>> nm;
	if (origName != name) nm.push_back({dest, stripExt(origName)});
	if (!book && !series.empty() && origSeries != series) nm.push_back({"sdmc:/comics/" + series, origSeries});
	if (!book && !vol.empty() && origVol != vol) nm.push_back({"sdmc:/comics/" + series + "/" + vol, origVol});
	{
		std::lock_guard<std::mutex> lk(m);
		for (auto& [k, v] : nm) names[k] = v;
	}
	W.toMain([nm, dest, book] {
		if (!S["names"].is_object()) S["names"] = json::object();
		for (auto& [k, v] : nm) S["names"][k] = v;
		noteAdded(dest, book);
		saveState();
		libraryDirty = true;
	});
	setItem(got, Item::Done);
	logLine("upload saved: " + dest + " (" + std::to_string(len) + " bytes)");
	resp = rel + "/" + name;
	return true;
}
