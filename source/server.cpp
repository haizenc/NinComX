#include <future>
#include <functional>
#include "i18n.h"
#include "app.h"
#include "server.h"
#include "bookdoc.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "worker.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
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
</style></head><body>
<h1>Загрузка комиксов на Switch</h1>
<label for="series">Серия</label>
<select id="series"></select><input type="text" id="seriesNew" placeholder="Название новой серии" hidden>
<label for="vol">Том (папка внутри серии)</label>
<select id="vol"></select><input type="text" id="volNew" placeholder="Название нового тома" hidden>
<div id="dest">Файлы будут сохранены на карту памяти в папку<br><b id="path"></b></div>
<div id="drop">Перетащите сюда комиксы (CBZ, ZIP, CBR, RAR, 7Z) или книги (EPUB, FB2, TXT), либо целую папку<br><button id="pick" type="button">Выбрать файлы</button> <button id="pickDir" type="button">Выбрать папку</button></div>
<p class="hint">Папка загружается вместе со структурой. Если серия выше не выбрана, папка станет серией, а её подпапки — томами. Если серия выбрана, папка станет томом в ней. Книги всегда сохраняются в папку books.</p>
<input type="file" id="files" multiple accept=".cbz,.zip,.cbr,.rar,.cb7,.7z,.epub,.fb2,.txt" hidden><input type="file" id="dir" webkitdirectory multiple hidden>
<ul id="list"></ul>
<h2 style="margin-top:40px">Резервная копия</h2>
<p class="hint">Прогресс чтения, закладки, статистика и настройки — всё, что хранится в state.json. Сохраните копию перед переустановкой или чтобы перенести прогресс на другую карту памяти.</p>
<a href="/api/state" download><button type="button">Скачать копию</button></a> <button id="restore" type="button">Восстановить из файла</button>
<input type="file" id="stf" accept=".json,application/json" hidden><p id="stmsg" class="hint"></p>
<script>
const $=id=>document.getElementById(id);let tree=[];const OK=/\.(cbz|zip|cbr|rar|cb7|7z|epub|fb2|txt)$/i;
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
for(const{f,rel}of list){if(!OK.test(f.name)){if(!/^\./.test(f.name)&&!/\.(jpe?g|png|webp|gif|xml|json|opf|ncx|css)$/i.test(f.name)){const li=document.createElement('li');li.className='err';li.textContent=f.name+' — пропущен: нужен комикс или книга';$('list').appendChild(li)}continue}const bk=/\.(epub|fb2|txt)$|\.fb2\.zip$/i.test(f.name);const{s,v}=bk?{s:'',v:''}:place(rel);const li=document.createElement('li');li.innerHTML='<span></span><small></small><progress max="1" value="0"></progress>';li.firstChild.textContent=f.name;li.querySelector('small').textContent='в очереди → '+(bk?'books':'comics'+(s?'/'+s:'')+(v?'/'+v:''));$('list').appendChild(li);queue.push({f,li,s,v})}run()}
function run(){if(busy||!queue.length)return;busy=true;const {f,li,s,v}=queue.shift();const x=new XMLHttpRequest();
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
</style></head><body>
<h1>Upload comics to Switch</h1>
<label for="series">Series</label>
<select id="series"></select><input type="text" id="seriesNew" placeholder="New series name" hidden>
<label for="vol">Volume (folder inside the series)</label>
<select id="vol"></select><input type="text" id="volNew" placeholder="New volume name" hidden>
<div id="dest">Files will be saved to the SD card in the folder<br><b id="path"></b></div>
<div id="drop">Drop comics (CBZ, ZIP, CBR, RAR, 7Z) or books (EPUB, FB2, TXT) here, or a whole folder<br><button id="pick" type="button">Choose files</button> <button id="pickDir" type="button">Choose folder</button></div>
<p class="hint">A folder is uploaded with its structure. If no series is selected above, the folder becomes a series and its subfolders become volumes. If a series is selected, the folder becomes a volume in it. Books always go to the books folder.</p>
<input type="file" id="files" multiple accept=".cbz,.zip,.cbr,.rar,.cb7,.7z,.epub,.fb2,.txt" hidden><input type="file" id="dir" webkitdirectory multiple hidden>
<ul id="list"></ul>
<h2 style="margin-top:40px">Backup</h2>
<p class="hint">Reading progress, bookmarks, statistics and settings: everything kept in state.json. Save a copy before reinstalling or to move your progress to another memory card.</p>
<a href="/api/state" download><button type="button">Download backup</button></a> <button id="restore" type="button">Restore from file</button>
<input type="file" id="stf" accept=".json,application/json" hidden><p id="stmsg" class="hint"></p>
<script>
const $=id=>document.getElementById(id);let tree=[];const OK=/\.(cbz|zip|cbr|rar|cb7|7z|epub|fb2|txt)$/i;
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
for(const{f,rel}of list){if(!OK.test(f.name)){if(!/^\./.test(f.name)&&!/\.(jpe?g|png|webp|gif|xml|json|opf|ncx|css)$/i.test(f.name)){const li=document.createElement('li');li.className='err';li.textContent=f.name+' — skipped: not a comic or a book';$('list').appendChild(li)}continue}const bk=/\.(epub|fb2|txt)$|\.fb2\.zip$/i.test(f.name);const{s,v}=bk?{s:'',v:''}:place(rel);const li=document.createElement('li');li.innerHTML='<span></span><small></small><progress max="1" value="0"></progress>';li.firstChild.textContent=f.name;li.querySelector('small').textContent='queued → '+(bk?'books':'comics'+(s?'/'+s:'')+(v?'/'+v:''));$('list').appendChild(li);queue.push({f,li,s,v})}run()}
function run(){if(busy||!queue.length)return;busy=true;const {f,li,s,v}=queue.shift();const x=new XMLHttpRequest();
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

bool UploadServer::upload(int c, const std::map<std::string, std::string>& q, long long len, std::string& body, std::string& resp) {
	auto get = [&](const char* k) {
		auto it = q.find(k);
		return it == q.end() ? std::string() : it->second;
	};
	std::string origName = cleanName(get("name")), origSeries = cleanName(get("series"));
	std::string origVol = origSeries.empty() ? "" : cleanName(get("vol"));
	std::string name = asciiName(origName), series = asciiName(origSeries), vol = series.empty() ? "" : asciiName(origVol);
	bool book = isBookFile(name);
	if (name.empty() || (kindOf(name) != Kind::Zip && !book)) {
		resp = tr("нужен комикс (.cbz, .zip, .cbr, .rar, .7z) или книга (.epub, .fb2, .txt)");
		return false;
	}
	if (len <= 0) {
		resp = tr("пустой файл");
		return false;
	}
	std::string rel = book ? std::string("books") : "comics" + (series.empty() ? "" : "/" + series) + (vol.empty() ? "" : "/" + vol);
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
	std::vector<std::pair<std::string, std::string>> nm;
	if (origName != name) nm.push_back({dest, stripExt(origName)});
	if (!book && !series.empty() && origSeries != series) nm.push_back({"sdmc:/comics/" + series, origSeries});
	if (!book && !vol.empty() && origVol != vol) nm.push_back({"sdmc:/comics/" + series + "/" + vol, origVol});
	{
		std::lock_guard<std::mutex> lk(m);
		for (auto& [k, v] : nm) names[k] = v;
	}
	W.toMain([nm] {
		if (!S["names"].is_object()) S["names"] = json::object();
		for (auto& [k, v] : nm) S["names"][k] = v;
		saveState();
		libraryDirty = true;
	});
	setItem(got, Item::Done);
	logLine("upload saved: " + dest + " (" + std::to_string(len) + " bytes)");
	resp = rel + "/" + name;
	return true;
}
