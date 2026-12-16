// In-app update: the latest release of NinComX on GitHub, downloaded over the running NRO.
#include "i18n.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "views.h"
#include "worker.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sys/stat.h>
#ifdef __SWITCH__
#include <curl/curl.h>
#endif

std::string gNroPath = "sdmc:/switch/nincomx.nro";

namespace {
const char* REPO = "https://github.com/haizenc/NinComX";
using Progress = std::function<bool(long long got, long long total)>;

/** "https://github.com/x/y/releases/tag/v1.2.3" -> "v1.2.3" */
bool tagFrom(std::string loc, std::string& tag, std::string& err) {
	while (!loc.empty() && (loc.back() == '\r' || loc.back() == '\n' || loc.back() == ' ')) loc.pop_back();
	size_t p = loc.find("/tag/");
	if (p == std::string::npos) {
		err = tr("на GitHub нет опубликованных версий");
		return false;
	}
	tag = loc.substr(p + 5);
	if (tag.empty() || tag.size() > 40) {
		err = tr("непонятный ответ GitHub");
		return false;
	}
	return true;
}

#ifdef __SWITCH__
struct Ctx {
	FILE* f = nullptr;
	Progress prog;
};

size_t writeCb(char* p, size_t sz, size_t n, void* u) {
	Ctx* c = (Ctx*)u;
	return c->f ? fwrite(p, 1, sz * n, c->f) : sz * n;
}

int progressCb(void* u, curl_off_t total, curl_off_t got, curl_off_t, curl_off_t) {
	Ctx* c = (Ctx*)u;
	return c->prog && !c->prog((long long)got, (long long)total) ? 1 : 0;
}

CURL* handle(const std::string& url) {
	static bool once = (curl_global_init(CURL_GLOBAL_DEFAULT), true);
	(void)once;
	CURL* h = curl_easy_init();
	if (!h) return nullptr;
	curl_easy_setopt(h, CURLOPT_URL, url.c_str());
	curl_easy_setopt(h, CURLOPT_USERAGENT, "NinComX-updater");
	curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 20L);
	curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 64L);
	curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 30L);
	return h;
}

bool latestTag(std::string& tag, std::string& err) {
	CURL* h = handle(std::string(REPO) + "/releases/latest");
	if (!h) return err = "curl", false;
	Ctx c;
	curl_easy_setopt(h, CURLOPT_NOBODY, 1L);
	curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
	curl_easy_setopt(h, CURLOPT_WRITEDATA, &c);
	CURLcode rc = curl_easy_perform(h);
	char* loc = nullptr;
	if (rc == CURLE_OK) curl_easy_getinfo(h, CURLINFO_REDIRECT_URL, &loc);
	std::string l = loc ? loc : "";
	curl_easy_cleanup(h);
	if (rc != CURLE_OK) {
		err = curl_easy_strerror(rc);
		return false;
	}
	return tagFrom(l, tag, err);
}

bool download(const std::string& url, const std::string& dest, Progress prog, std::string& err) {
	FILE* f = fopen(dest.c_str(), "wb");
	if (!f) return err = tr("не удалось создать файл на карте памяти"), false;
	std::vector<char> buf(256 * 1024);
	setvbuf(f, buf.data(), _IOFBF, buf.size());
	Ctx c;
	c.f = f;
	c.prog = prog;
	CURL* h = handle(url);
	if (!h) {
		fclose(f);
		return err = "curl", false;
	}
	curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
	curl_easy_setopt(h, CURLOPT_WRITEDATA, &c);
	curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, progressCb);
	curl_easy_setopt(h, CURLOPT_XFERINFODATA, &c);
	CURLcode rc = curl_easy_perform(h);
	curl_easy_cleanup(h);
	bool closed = fclose(f) == 0;
	if (rc == CURLE_ABORTED_BY_CALLBACK) return err = tr("отменено"), false;
	if (rc != CURLE_OK) return err = curl_easy_strerror(rc), false;
	if (!closed) return err = tr("ошибка записи на карту памяти (нет места?)"), false;
	return true;
}
#else
// PC test build: the curl command line tool
bool run(const std::string& cmd, std::string& out) {
	FILE* p = popen(cmd.c_str(), "r");
	if (!p) return false;
	char b[4096];
	size_t k;
	while ((k = fread(b, 1, sizeof b, p)) > 0) out.append(b, k);
	return pclose(p) == 0;
}

bool latestTag(std::string& tag, std::string& err) {
	std::string out;
	if (!run(std::string("curl -sI --max-time 20 ") + REPO + "/releases/latest", out)) return err = "curl failed", false;
	std::string low = lowerAscii(out);
	size_t p = low.find("\nlocation:");
	if (p == std::string::npos) return tagFrom("", tag, err);
	size_t e = out.find('\n', p + 1);
	std::string loc = out.substr(p + 10, e == std::string::npos ? std::string::npos : e - p - 10);
	while (!loc.empty() && loc[0] == ' ') loc.erase(0, 1);
	return tagFrom(loc, tag, err);
}

bool download(const std::string& url, const std::string& dest, Progress prog, std::string& err) {
	std::string out;
	bool ok = run("curl -sfL --max-time 300 -o '" + dest + "' '" + url + "'", out);
	struct stat st;
	long long n = stat(dest.c_str(), &st) == 0 ? st.st_size : 0;
	prog(n, n);
	if (!ok) err = "curl failed";
	return ok;
}
#endif

std::vector<int> versionParts(std::string v) {
	if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
	std::vector<int> out;
	int cur = 0;
	bool any = false;
	for (char ch : v) {
		if (ch >= '0' && ch <= '9') {
			cur = cur * 10 + (ch - '0');
			any = true;
		} else if (ch == '.') {
			out.push_back(cur);
			cur = 0;
		} else
			break;
	}
	if (any) out.push_back(cur);
	while (out.size() < 3) out.push_back(0);
	return out;
}

bool looksLikeNro(const std::string& path, long long size) {
	if (size < 1024 * 1024) return false;
	FILE* f = fopen(path.c_str(), "rb");
	if (!f) return false;
	char head[0x14] = {};
	size_t n = fread(head, 1, sizeof head, f);
	fclose(f);
	return n == sizeof head && memcmp(head + 0x10, "NRO0", 4) == 0;
}
} // namespace

/** Writes src over dst byte by byte. */
static bool copyOver(const std::string& src, const std::string& dst) {
	FILE* in = fopen(src.c_str(), "rb");
	if (!in) return false;
	FILE* out = fopen(dst.c_str(), "wb");
	if (!out) {
		fclose(in);
		return false;
	}
	std::vector<char> buf(256 * 1024);
	bool ok = true;
	size_t n;
	while ((n = fread(buf.data(), 1, buf.size(), in)) > 0)
		if (fwrite(buf.data(), 1, n, out) != n) {
			ok = false;
			break;
		}
	fclose(in);
	if (fclose(out) != 0) ok = false;
	return ok;
}

/** Puts the downloaded NRO in place of the running one (main thread: the bundled files are unmounted for it). */
static bool install(const std::string& tmp, const std::string& target, std::string& err) {
	std::string dst = sdPath(target), old = sdPath(target + ".old");
	// the console keeps the NRO open while its bundled files (fonts) are mounted, and an open file cannot be renamed
	romfsRelease();
	remove(old.c_str());
	bool moved = rename(dst.c_str(), old.c_str()) == 0;
	if (!moved && copyOver(tmp, dst)) {
		// could not move the old file away, but could write over it
		remove(tmp.c_str());
		romfsReacquire();
		return true;
	}
	if (rename(tmp.c_str(), dst.c_str()) != 0) {
		int code = errno;
		if (moved) rename(old.c_str(), dst.c_str());
		romfsReacquire();
		remove(tmp.c_str());
		err = std::string(tr("не удалось заменить файл приложения")) + " (" + std::to_string(code) + ")";
		return false;
	}
	remove(old.c_str());
	// fonts not loaded yet would come from the new file now: the app has to be restarted anyway
	romfsReacquire();
	return true;
}

bool newerVersion(const std::string& remote, const std::string& local) { return versionParts(remote) > versionParts(local); }

// ---------- the screen ----------

UpdateView::UpdateView() : alive(std::make_shared<bool>(true)), got(std::make_shared<std::atomic<long long>>(0)),
                           total(std::make_shared<std::atomic<long long>>(0)), cancel(std::make_shared<std::atomic<bool>>(false)) {
	remove(sdPath(gNroPath + ".new").c_str());
	check();
}

UpdateView::~UpdateView() {
	*alive = false;
	*cancel = true;
}

void UpdateView::check() {
	st = Checking;
	err.clear();
	auto al = alive;
	W.post(
	    [this, al] {
		    std::string tag, e;
		    bool ok = netInit() && latestTag(tag, e);
		    if (!ok && e.empty()) e = tr("нет подключения к интернету");
		    W.toMain([this, al, ok, tag, e] {
			    if (!*al) return;
			    if (!ok) {
				    st = Failed;
				    err = e;
			    } else {
				    remote = tag;
				    st = newerVersion(tag, appVersion()) ? Available : Latest;
				    logLine("update check: latest " + tag + ", running " + appVersion());
			    }
			    app::invalidate();
		    });
	    },
	    true);
}

void UpdateView::start() {
	st = Downloading;
	*got = 0;
	*total = 0;
	*cancel = false;
	auto al = alive;
	auto g = got, t = total;
	auto c = cancel;
	std::string tag = remote, target = gNroPath;
	W.post(
	    [this, al, g, t, c, tag, target] {
		    std::string e, tmp = sdPath(target + ".new");
		    std::string url = std::string(REPO) + "/releases/download/" + tag + "/nincomx.nro";
		    bool ok = download(
		        url, tmp,
		        [g, t, c](long long a, long long b) {
			        *g = a;
			        *t = b;
			        return !c->load();
		        },
		        e);
		    if (ok) {
			    long long n = fileSize(target + ".new");
			    if (!looksLikeNro(tmp, n)) ok = false, e = tr("скачанный файл повреждён");
		    }
		    if (!ok) {
			    remove(tmp.c_str());
			    logLine("update failed: " + e);
		    }
		    W.toMain([this, al, ok, e, tag, target, tmp] {
			    bool done = ok;
			    std::string why = e;
			    if (done) done = install(tmp, target, why);
			    logLine(done ? "update installed: " + tag + " -> " + target : "update failed: " + why);
			    if (!*al) return;
			    st = done ? Done : Failed;
			    err = why;
			    app::invalidate();
		    });
	    },
	    true);
}

void UpdateView::update() {
	if (st == Checking || st == Downloading) app::animate(200);
}

void UpdateView::draw(float W, float H) {
	const Theme& t = T();
	header(W, tr("Обновление"), std::string("NinComX ") + appVersion());
	float cx = W / 2, y = H / 2 - 60;
	switch (st) {
	case Checking:
		G.text(tr("Проверяю, есть ли новая версия…"), cx, y, 24, t.text, Align::Center);
		G.text("github.com/haizenc/NinComX", cx, y + 40, 16, t.muted, Align::Center);
		break;
	case Latest:
		G.text(tr("У вас последняя версия"), cx, y, 26, t.text, Align::Center);
		G.text(trf("Установлена %s, на GitHub — %s", appVersion(), remote.c_str()), cx, y + 42, 17, t.muted, Align::Center);
		break;
	case Available:
		G.text(trf("Доступна версия %s", remote.c_str()), cx, y, 28, t.text, Align::Center);
		G.text(trf("Сейчас установлена %s. Файл будет заменён: %s", appVersion(), gNroPath.c_str()), cx, y + 42, 17, t.muted, Align::Center);
		G.text(tr("Что нового — на странице релиза на GitHub"), cx, y + 72, 15, t.muted, Align::Center);
		break;
	case Downloading: {
		long long a = *got, b = *total;
		G.text(trf("Скачиваю %s…", remote.c_str()), cx, y, 24, t.text, Align::Center);
		float bw = std::min(560.f, W - 80), bx = cx - bw / 2;
		G.fillRR(bx, y + 36, bw, 12, 6, t.card);
		if (b > 0) G.fillRR(bx, y + 36, std::max(12.f, bw * (float)a / (float)b), 12, 6, t.accent);
		std::string info = b > 0 ? trf("%.1f из %.1f МБ", a / 1048576.0, b / 1048576.0) : trf("%.1f МБ", a / 1048576.0);
		G.text(info, cx, y + 76, 16, t.muted, Align::Center);
		break;
	}
	case Done:
		G.text(tr("Обновление установлено"), cx, y, 28, t.text, Align::Center);
		G.text(trf("Перезапустите NinComX, чтобы открыть версию %s", remote.c_str()), cx, y + 42, 17, t.muted, Align::Center);
		break;
	case Failed:
		G.text(tr("Не получилось"), cx, y, 26, hex("#ff8a80"), Align::Center);
		G.text(G.fit(err, 17, W - 80), cx, y + 42, 17, t.muted, Align::Center);
		G.text(tr("Проверьте подключение к Wi-Fi"), cx, y + 72, 15, t.muted, Align::Center);
		break;
	}
	if (st == Available) footer(W, H, {{"A", tr("Скачать и установить")}, {"B", tr("Назад")}});
	else if (st == Done) footer(W, H, {{"A", tr("Выйти из приложения")}, {"B", tr("Назад")}});
	else if (st == Failed) footer(W, H, {{"A", tr("Повторить")}, {"B", tr("Назад")}});
	else if (st == Downloading) footer(W, H, {{"B", tr("Отменить")}});
	else footer(W, H, {{"B", tr("Назад")}});
}

void UpdateView::key(Key k) {
	if (k == Key::B) {
		if (st == Downloading) {
			*cancel = true;
			return;
		}
		return app::pop();
	}
	if (k != Key::A) return;
	if (st == Available) start();
	else if (st == Done) app::quit();
	else if (st == Failed) remote.empty() ? check() : start();
	app::invalidate();
}

void UpdateView::tap(float, float y) {
	if (y > app::height() - FOOTER_H) key(st == Downloading || st == Checking || st == Latest ? Key::B : Key::A);
}
