#include "app.h"
#include "i18n.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include <algorithm>
#include <cstdio>
#include <ctime>

const char* ROOT = "sdmc:/comics";
const char* DATA = "sdmc:/switch/nincomx";
static const std::string STATE_FILE = std::string("sdmc:/switch/nincomx/state.json");

json S = json::object();
bool libraryDirty = false;
static double saveAt = 0;

static json& obj(const char* key) {
	if (!S.contains(key) || !S[key].is_object()) S[key] = json::object();
	return S[key];
}

void loadState() {
	std::vector<uint8_t> buf;
	if (readAll(STATE_FILE, buf)) {
		try {
			json j = json::parse(buf.begin(), buf.end());
			if (j.is_object()) S = j;
		} catch (...) {
			logLine("state.json is damaged, starting fresh");
		}
	}
	for (auto k : {"progress", "series", "marks", "counts", "names"}) obj(k);
	if (!S.contains("stats") || !S["stats"].is_object()) S["stats"] = {{"pages", 0}, {"ms", 0}, {"days", json::object()}};
}

void saveStateNow() {
	saveAt = 0;
	std::string txt = S.dump();
	mkdirs(DATA);
	if (!writeAll(STATE_FILE, txt.data(), txt.size())) logLine("could not save state.json");
}

void saveState() {
	if (!saveAt) saveAt = nowMs() + 1500;
}

void tickState() {
	if (saveAt && nowMs() >= saveAt) saveStateNow();
}

std::string sget(const char* key, const std::string& def) { return S.contains(key) && S[key].is_string() ? S[key].get<std::string>() : def; }
bool bget(const char* key, bool def) { return S.contains(key) && S[key].is_boolean() ? S[key].get<bool>() : def; }
int iget(const char* key, int def) { return S.contains(key) && S[key].is_number() ? S[key].get<int>() : def; }
double dget(const char* key, double def) { return S.contains(key) && S[key].is_number() ? S[key].get<double>() : def; }

static bool readProgress(const json& j, Progress& out) {
	if (!j.is_object()) return false;
	out.p = j.value("p", 0);
	out.n = j.value("n", 0);
	out.d = j.value("d", false);
	out.t = j.value("t", 0.0);
	return true;
}

bool getProgress(const std::string& path, Progress& out) {
	json& pr = obj("progress");
	auto it = pr.find(path);
	return it != pr.end() && readProgress(*it, out);
}

void setProgress(const std::string& path, const Progress& p) {
	obj("progress")[path] = {{"p", p.p}, {"n", p.n}, {"d", p.d}, {"t", p.t}};
	saveState();
}

void delProgress(const std::string& path) {
	obj("progress").erase(path);
	saveState();
}

void forgetTree(const std::string& path, bool everything) {
	std::string prefix = path + "/";
	for (auto k : {"progress", "marks", "view", "counts", "names"}) {
		if (!everything && (std::string(k) == "counts" || std::string(k) == "names")) continue;
		json& o = obj(k);
		for (auto it = o.begin(); it != o.end();) {
			if (it.key() == path || it.key().rfind(prefix, 0) == 0) it = o.erase(it);
			else ++it;
		}
	}
	if (S.contains("last") && S["last"].is_object()) {
		std::string b = S["last"].value("b", "");
		if (b == path || b.rfind(prefix, 0) == 0) S.erase("last");
	}
	saveState();
}

SeriesOpt seriesOpt(const Series& s) {
	SeriesOpt o;
	o.rtl = bget("rtl", true);
	o.crop = bget("crop", true);
	o.fit = sget("fit", "page");
	json& ser = obj("series");
	auto it = ser.find(s.path);
	if (it != ser.end() && it->is_object()) {
		o.rtl = it->value("rtl", o.rtl);
		o.crop = it->value("crop", o.crop);
		o.fit = it->value("fit", o.fit);
	}
	if (o.fit != "page" && o.fit != "width" && o.fit != "strip") o.fit = "page";
	return o;
}

void setSeriesOpt(const Series& s, const char* key, const json& v) {
	json& ser = obj("series");
	if (!ser.contains(s.path) || !ser[s.path].is_object()) ser[s.path] = json::object();
	ser[s.path][key] = v;
	saveState();
}

Stats statsFor(const std::string& path) {
	Stats st;
	std::string prefix = path + "/";
	for (auto& [k, v] : obj("progress").items()) {
		if (k != path && k.rfind(prefix, 0) != 0) continue;
		Progress pr;
		if (!readProgress(v, pr)) continue;
		st.started++;
		if (pr.d) st.done++;
		if (pr.t >= st.t) {
			st.t = pr.t;
			st.last = pr;
			st.hasLast = true;
		}
	}
	return st;
}

static std::string nameFor(const std::string& path, const std::string& fallback) {
	json& n = obj("names");
	auto it = n.find(path);
	return it != n.end() && it->is_string() ? it->get<std::string>() : fallback;
}

// ---------- library ----------

std::vector<Series> scanLibrary() {
	bool ok = false;
	auto top = listNames(ROOT, &ok);
	if (!ok) mkdirs(ROOT);
	std::vector<Series> out;
	for (auto& n : top) {
		Kind k = kindOf(n);
		std::string path = std::string(ROOT) + "/" + n;
		if (k == Kind::Dir) {
			Series s;
			s.title = nameFor(path, n);
			s.path = path;
			out.push_back(std::move(s));
		} else if (k == Kind::Zip) {
			Series s;
			s.title = nameFor(path, stripExt(n));
			s.path = path;
			s.single = true;
			out.push_back(std::move(s));
		}
	}
	return out;
}

static std::vector<Book> booksIn(const std::string& path, const std::vector<std::string>& names) {
	std::vector<Book> out;
	for (auto& n : names) {
		Kind k = kindOf(n);
		std::string full = path + "/" + n;
		if (k == Kind::Zip) out.push_back({nameFor(full, stripExt(n)), full, true});
		else if (k == Kind::Dir) out.push_back({nameFor(full, n), full, false});
	}
	return out;
}

void scanSeries(Series& s, bool force) {
	if (s.scanned && !force) return;
	s.scanned = true;
	s.groups.clear();
	if (s.single) {
		if (pathExists(s.path)) s.groups.push_back({"", s.path, true, {{s.title, s.path, true}}});
		return;
	}
	bool ok = false;
	auto names = listNames(s.path, &ok);
	if (!ok) return;
	std::vector<std::string> arcs, dirs;
	bool hasImages = false;
	for (auto& n : names) {
		Kind k = kindOf(n);
		if (k == Kind::Zip) arcs.push_back(n);
		else if (k == Kind::Dir) dirs.push_back(n);
		else if (k == Kind::Img) hasImages = true;
	}
	// volumes = sub-folders that contain chapters (archives or folders), not just images
	bool volumes = false;
	for (size_t i = 0; i < dirs.size() && i < 3; i++) {
		auto inner = listNames(s.path + "/" + dirs[i]);
		if (inner.empty()) continue;
		for (auto& n : inner) {
			Kind k = kindOf(n);
			if (k == Kind::Zip || k == Kind::Dir) {
				volumes = true;
				break;
			}
		}
		break;
	}
	if (volumes) {
		if (!arcs.empty()) s.groups.push_back({"", s.path, true, booksIn(s.path, arcs)});
		for (auto& d : dirs) {
			std::string p = s.path + "/" + d;
			s.groups.push_back({nameFor(p, d), p, false, {}});
		}
	} else {
		auto books = booksIn(s.path, names);
		if (books.empty() && hasImages) books.push_back({s.title, s.path, false});
		obj("counts")[s.path] = (int)books.size();
		if (!books.empty()) s.groups.push_back({"", s.path, true, std::move(books)});
	}
}

std::vector<Book>& ensureGroup(Series& s, int gi) {
	Group& g = s.groups[gi];
	if (!g.listed) {
		g.listed = true;
		auto names = listNames(g.path);
		g.books = booksIn(g.path, names);
		if (g.books.empty())
			for (auto& n : names)
				if (kindOf(n) == Kind::Img) {
					g.books.push_back({g.name, g.path, false});
					break;
				}
		obj("counts")[g.path] = (int)g.books.size();
	}
	return g.books;
}

const Book* bookAt(Series& s, Loc l) {
	if (!l.ok() || l.gi >= (int)s.groups.size()) return nullptr;
	auto& b = ensureGroup(s, l.gi);
	return l.bi < (int)b.size() ? &b[l.bi] : nullptr;
}

Loc locate(Series& s, const std::string& bookPath) {
	scanSeries(s);
	int gi = -1;
	for (size_t i = 0; i < s.groups.size(); i++)
		if (!s.groups[i].name.empty() && bookPath.rfind(s.groups[i].path + "/", 0) == 0) gi = (int)i;
	if (gi < 0)
		for (size_t i = 0; i < s.groups.size(); i++)
			if (s.groups[i].path == s.path) gi = (int)i;
	if (gi < 0) return {};
	auto& books = ensureGroup(s, gi);
	for (size_t i = 0; i < books.size(); i++)
		if (books[i].path == bookPath) return {gi, (int)i};
	return {};
}

Loc neighbor(Series& s, Loc loc, int dir) {
	int gi = loc.gi, bi = loc.bi + dir;
	for (;;) {
		auto& books = ensureGroup(s, gi);
		if (bi >= 0 && bi < (int)books.size()) return {gi, bi};
		gi += dir;
		if (gi < 0 || gi >= (int)s.groups.size()) return {};
		bi = dir > 0 ? 0 : (int)ensureGroup(s, gi).size() - 1;
	}
}

Loc firstBook(Series& s) {
	scanSeries(s);
	for (size_t gi = 0; gi < s.groups.size(); gi++)
		if (!ensureGroup(s, (int)gi).empty()) return {(int)gi, 0};
	return {};
}

Loc resumeLoc(Series& s) {
	scanSeries(s);
	std::string best;
	double bt = 0;
	std::string prefix = s.path + "/";
	for (auto& [k, v] : obj("progress").items()) {
		if (k != s.path && k.rfind(prefix, 0) != 0) continue;
		double t = v.is_object() ? v.value("t", 0.0) : 0;
		if (t > bt) {
			bt = t;
			best = k;
		}
	}
	Loc loc = best.empty() ? Loc{} : locate(s, best);
	if (!loc.ok()) return firstBook(s);
	Progress pr;
	if (getProgress(best, pr) && pr.d) {
		Loc n = neighbor(s, loc, 1);
		if (n.ok()) return n;
	}
	return loc;
}

int totalFor(Series& s) {
	json& c = obj("counts");
	if (s.scanned) {
		int n = 0;
		bool known = true;
		for (auto& g : s.groups) {
			if (g.listed) n += (int)g.books.size();
			else if (c.contains(g.path) && c[g.path].is_number()) n += c[g.path].get<int>();
			else {
				known = false;
				break;
			}
		}
		if (known) return n;
	}
	return c.contains(s.path) && c[s.path].is_number() ? c[s.path].get<int>() : -1;
}

void countAll(Series& s) {
	if (s.counted) return;
	s.counted = true;
	scanSeries(s);
	int n = 0;
	for (auto& g : s.groups) {
		if (g.listed) n += (int)g.books.size();
		else {
			int c = (int)booksIn(g.path, listNames(g.path)).size();
			obj("counts")[g.path] = c;
			n += c;
		}
	}
	json& c = obj("counts");
	if (!c.contains(s.path) || c[s.path] != n) {
		c[s.path] = n;
		saveState();
	}
}

// ---------- OpenBook ----------

bool OpenBook::open(std::string& err) {
	pages.clear();
	entries.clear();
	if (book.zip && !isZipFile(book.path)) {
		arc = std::make_shared<ArcReader>();
		std::vector<std::string> names;
		if (!arc->open(book.path, names, err)) return false;
		std::vector<int> idx;
		for (int i = 0; i < (int)names.size(); i++) {
			const std::string& n = names[i];
			if (n.empty() || kindOf(baseName(n)) != Kind::Img) continue;
			if (n.rfind("__MACOSX", 0) == 0 || n.find("/__MACOSX") != std::string::npos) continue;
			idx.push_back(i);
		}
		std::sort(idx.begin(), idx.end(), [&](int a, int b) { return natLess(names[a], names[b]); });
		std::vector<bool> wanted(names.size(), false);
		for (int i : idx) {
			pages.push_back(names[i]);
			arcIdx.push_back(i);
			wanted[i] = true;
		}
		arc->setWanted(std::move(wanted));
	} else if (book.zip) {
		std::vector<ZipEntry> all;
		if (!readZipIndex(book.path, all, err)) return false;
		for (auto& e : all) {
			if (kindOf(baseName(e.name)) != Kind::Img) continue;
			if (e.name.rfind("__MACOSX", 0) == 0 || e.name.find("/__MACOSX") != std::string::npos) continue;
			if (baseName(e.name).rfind(".", 0) == 0) continue;
			entries.push_back(e);
		}
		std::sort(entries.begin(), entries.end(), [](const ZipEntry& a, const ZipEntry& b) { return natLess(a.name, b.name); });
		for (auto& e : entries) pages.push_back(e.name);
	} else {
		for (auto& n : listNames(book.path))
			if (kindOf(n) == Kind::Img) pages.push_back(n);
	}
	return true;
}

bool OpenBook::read(int i, std::vector<uint8_t>& out, std::string& err) const {
	if (i < 0 || i >= (int)pages.size()) {
		err = tr("Нет такой страницы");
		return false;
	}
	if (arc) return arc->read(arcIdx[i], out, err);
	if (book.zip) return readZipEntry(book.path, entries[i], out, err);
	if (!readAll(book.path + "/" + pages[i], out)) {
		err = tr("Не удалось прочитать файл: ") + pages[i];
		return false;
	}
	return true;
}

// ---------- thread-safe probing ----------

static std::vector<std::pair<std::string, bool>> rawBooks(const std::string& path, const std::vector<std::string>& names) {
	std::vector<std::pair<std::string, bool>> out;
	for (auto& n : names) {
		Kind k = kindOf(n);
		if (k == Kind::Zip) out.push_back({path + "/" + n, true});
		else if (k == Kind::Dir) out.push_back({path + "/" + n, false});
	}
	return out;
}

Probe probeSeries(const std::string& path, bool single) {
	Probe p;
	if (single) {
		p.firstBook = path;
		p.firstZip = true;
		p.total = 1;
		return p;
	}
	auto names = listNames(path);
	std::vector<std::string> arcs, dirs;
	bool hasImages = false;
	for (auto& n : names) {
		Kind k = kindOf(n);
		if (k == Kind::Zip) arcs.push_back(n);
		else if (k == Kind::Dir) dirs.push_back(n);
		else if (k == Kind::Img) hasImages = true;
	}
	bool volumes = false;
	std::vector<std::string> firstInner;
	for (size_t i = 0; i < dirs.size() && i < 3; i++) {
		auto inner = listNames(path + "/" + dirs[i]);
		if (inner.empty()) continue;
		for (auto& n : inner) {
			Kind k = kindOf(n);
			if (k == Kind::Zip || k == Kind::Dir) volumes = true;
		}
		break;
	}
	if (!volumes) {
		auto books = rawBooks(path, names);
		if (books.empty() && hasImages) books.push_back({path, false});
		p.total = (int)books.size();
		p.counts.push_back({path, p.total});
		if (!books.empty()) p.firstBook = books[0].first, p.firstZip = books[0].second;
		return p;
	}
	auto root = rawBooks(path, arcs);
	if (!root.empty()) p.firstBook = root[0].first, p.firstZip = root[0].second;
	p.total = (int)root.size();
	for (auto& d : dirs) {
		std::string dp = path + "/" + d;
		auto inner = listNames(dp);
		auto books = rawBooks(dp, inner);
		if (books.empty())
			for (auto& n : inner)
				if (kindOf(n) == Kind::Img) {
					books.push_back({dp, false});
					break;
				}
		if (p.firstBook.empty() && !books.empty()) p.firstBook = books[0].first, p.firstZip = books[0].second;
		p.counts.push_back({dp, (int)books.size()});
		p.total += (int)books.size();
	}
	return p;
}

void applyProbe(Series& s, const Probe& p) {
	json& c = obj("counts");
	bool changed = false;
	for (auto& [k, v] : p.counts)
		if (!c.contains(k) || c[k] != v) c[k] = v, changed = true;
	if (!c.contains(s.path) || c[s.path] != p.total) c[s.path] = p.total, changed = true;
	s.counted = true;
	if (changed) saveState();
}

static std::string dayKey(time_t t = time(nullptr)) {
	struct tm lt;
	localtime_r(&t, &lt);
	char buf[40];
	snprintf(buf, sizeof buf, "%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
	return buf;
}

int pagesOnDay(time_t t) {
	std::string k = dayKey(t);
	double p = 0;
	for (const char* key : {"stats", "bstats"})
		if (S.contains(key) && S[key].is_object() && S[key].contains("days") && S[key]["days"].is_object() && S[key]["days"].contains(k))
			p += S[key]["days"][k].value("p", 0.0);
	return (int)p;
}

int dailyGoal() { return std::max(0, iget("goal", 0)); }

int readingStreak() {
	int need = std::max(1, dailyGoal());
	time_t now = time(nullptr);
	int n = 0;
	// today still counts as "in progress": a streak that ended yesterday is not broken yet
	int start = pagesOnDay(now) >= need ? 0 : 1;
	for (int i = start; i < 400; i++) {
		if (pagesOnDay(now - (time_t)i * 86400) >= need) n++;
		else break;
	}
	return n;
}

int bestStreak() { return std::max(readingStreak(), iget("streakBest", 0)); }

void addStats(int pages, double ms, const char* key) {
	int before = pagesOnDay(time(nullptr));
	json& st = S[key];
	if (!st.is_object()) st = {{"pages", 0}, {"ms", 0}, {"days", json::object()}};
	st["pages"] = st.value("pages", 0.0) + pages;
	st["ms"] = st.value("ms", 0.0) + ms;
	if (!st.contains("days") || !st["days"].is_object()) st["days"] = json::object();
	json& day = st["days"][dayKey()];
	if (!day.is_object()) day = {{"p", 0}, {"ms", 0}};
	day["p"] = day.value("p", 0.0) + pages;
	day["ms"] = day.value("ms", 0.0) + ms;
	json& days = st["days"];
	while (days.size() > 120) days.erase(days.begin());
	int goal = dailyGoal(), after = before + pages;
	if (goal > 0 && before < goal && after >= goal) app::toast(trf("Цель на сегодня выполнена: %d стр.", goal));
	if (pages > 0) {
		int run = readingStreak();
		if (run > iget("streakBest", 0)) S["streakBest"] = run;
	}
	saveState();
}
