// Looks of the library: data for them, the selection and what they have in common.
#include "skin.h"
#include "covers.h"
#include "skin_draw.h"
#include "util.h"
#include "views.h"
#include <algorithm>
#include <cmath>

static const char* const IDS[] = {"classic", "shelf", "cinema", "metro", "quest"};
static const char* const NAMES[] = {"Обычное", "Полка", "Кино", "Метро", "Квест"};

int gLibRev = 0;

int skinId() {
	std::string s = sget("skin", "classic");
	for (int i = 0; i < SKIN_COUNT; i++)
		if (s == IDS[i]) return i;
	return SKIN_CLASSIC;
}

const char* skinName(int i) { return NAMES[std::clamp(i, 0, SKIN_COUNT - 1)]; }

void setSkin(int i) {
	S["skin"] = IDS[(i % SKIN_COUNT + SKIN_COUNT) % SKIN_COUNT];
	saveState();
}

// ---------- data ----------

std::string LibEntry::where() const {
	if (book) return started && !done ? std::to_string(std::max(1, (int)std::lround(pct * 100))) + "%" : status();
	if (!started || pages <= 0) return status();
	std::string pg = trf("страница %d из %d", page + 1, pages);
	return chapter.empty() ? pg : chapter + ", " + pg;
}

std::string LibEntry::status() const {
	if (book) return done ? tr("прочитана") : started ? std::to_string(std::max(1, (int)std::lround(pct * 100))) + "%" : tr("не начата");
	if (done) return tr("прочитано");
	if (!started) return total > 1 ? trf("не начато, глав: %d", total) : tr("не начато");
	if (total == 1 && pages > 0) return trf("страница %d из %d", page + 1, pages);
	if (total > 0) return trf("глава %d из %d", std::max(1, cur), total);
	return tr("читаю");
}

/** When each file or folder was added over Wi-Fi. */
static std::map<std::string, double> addedTimes() {
	std::map<std::string, double> out;
	if (S.contains("added") && S["added"].is_array())
		for (auto& e : S["added"])
			if (e.is_object()) out[e.value("p", std::string())] = e.value("t", 0.0);
	return out;
}

static void rankAll(std::vector<LibEntry>& v) {
	std::vector<int> ix(v.size());
	for (size_t i = 0; i < ix.size(); i++) ix[i] = (int)i;
	std::sort(ix.begin(), ix.end(), [&](int a, int b) { return v[a].path < v[b].path; });
	for (size_t i = 0; i < ix.size(); i++) v[ix[i]].rank = (int)i;
}

std::vector<LibEntry> comicEntries(const std::vector<SeriesPtr>& list) {
	struct P {
		int done = 0, started = 0;
		double t = 0;
		std::string path;
		Progress last;
	};
	// one pass over the progress: chapters are gathered by their series
	std::map<std::string, P> by;
	const std::string root = std::string(ROOT) + "/";
	if (S.contains("progress") && S["progress"].is_object())
		for (auto it = S["progress"].begin(); it != S["progress"].end(); ++it) {
			const std::string& k = it.key();
			if (k.rfind(root, 0) != 0 || !it->is_object()) continue;
			size_t e = k.find('/', root.size());
			P& p = by[e == std::string::npos ? k : k.substr(0, e)];
			Progress pr;
			if (!getProgress(k, pr)) continue;
			p.started++;
			p.done += pr.d;
			if (pr.t >= p.t) p.t = pr.t, p.path = k, p.last = pr;
		}
	auto added = addedTimes();
	auto flag = [](const char* key, const std::string& path) { return S.contains(key) && S[key].is_object() && S[key].value(path, false); };
	std::vector<LibEntry> out;
	for (auto& s : list) {
		LibEntry e;
		e.s = s;
		e.path = s->path;
		e.title = s->title;
		e.total = std::max(0, totalFor(*s));
		if (e.total == 0 && s->single) e.total = 1;
		e.fav = flag("fav", s->path);
		auto a = added.find(s->path);
		if (a != added.end()) e.added = a->second;
		auto it = by.find(s->path);
		if (it != by.end() && it->second.started) {
			const P& p = it->second;
			e.started = true;
			e.t = p.t;
			e.page = p.last.p;
			e.pages = p.last.n;
			float inside = p.last.d ? 1.f : p.last.n > 0 ? (p.last.p + 1) / (float)p.last.n : 0.f;
			if (e.total == 1) {
				e.pct = inside;
				e.done = p.last.d;
				e.cur = 1;
			} else if (e.total > 1) {
				e.done = p.done >= e.total;
				e.cur = std::min(e.total, p.done + (p.last.d ? 0 : 1));
				e.pct = e.done ? 1.f : std::min(0.99f, (p.done + (p.last.d ? 0.f : inside)) / (float)e.total);
			}
			if (p.path != s->path) {
				e.chapter = stripExt(baseName(p.path));
				if (S.contains("names") && S["names"].is_object() && S["names"].contains(p.path) && S["names"][p.path].is_string())
					e.chapter = S["names"][p.path].get<std::string>();
			}
		}
		out.push_back(std::move(e));
	}
	rankAll(out);
	return out;
}

std::vector<LibEntry> bookEntries(const std::vector<BookItem>& list) {
	auto added = addedTimes();
	std::vector<LibEntry> out;
	for (auto& b : list) {
		LibEntry e;
		e.book = true;
		e.path = b.path;
		e.title = b.title;
		e.author = b.author;
		e.series = b.series;
		e.seriesNo = b.seriesNo;
		e.pct = (float)std::clamp(b.pct, 0.0, 1.0);
		e.done = b.done;
		e.started = b.done || b.pct > 0.001;
		e.want = b.want;
		e.t = b.t;
		auto a = added.find(b.path);
		if (a != added.end()) e.added = a->second;
		out.push_back(std::move(e));
	}
	rankAll(out);
	return out;
}

// ---------- drawing helpers ----------

namespace sk {

struct Use {
	int old;
	explicit Use(int f) : old(G.face) { G.face = f; }
	~Use() { G.face = old; }
};

float text(int face, const std::string& s, float x, float y, int px, Color c, Align al) {
	Use u(face);
	return G.text(s, x, y, px, c, al);
}

float width(int face, const std::string& s, int px) {
	Use u(face);
	return G.textW(s, px);
}

std::string fit(int face, const std::string& s, int px, float maxW) {
	Use u(face);
	return G.fit(s, px, maxW);
}

std::vector<std::string> wrap(int face, const std::string& s, int px, float maxW, int n) {
	Use u(face);
	std::vector<std::string> out;
	std::string line, word;
	std::vector<std::string> words;
	for (char c : s + " ") {
		if (c == ' ') {
			if (!word.empty()) words.push_back(word);
			word.clear();
		} else word += c;
	}
	for (size_t i = 0; i < words.size(); i++) {
		std::string t = line.empty() ? words[i] : line + " " + words[i];
		if (line.empty() || G.textW(t, px) <= maxW) {
			line = t;
			continue;
		}
		if ((int)out.size() + 1 == n) {
			// the last line takes everything that is left
			for (; i < words.size(); i++) line += " " + words[i];
			break;
		}
		out.push_back(G.fit(line, px, maxW));
		line = words[i];
	}
	if (!line.empty()) out.push_back(G.fit(line, px, maxW));
	return out;
}

float lines(int face, const std::string& s, float x, float y, int px, float lh, float maxW, int n, Color c, Align al) {
	float yy = y + lh / 2;
	for (auto& l : wrap(face, s, px, maxW, n)) {
		text(face, l, x, yy, px, c, al);
		yy += lh;
	}
	return yy - lh / 2 - y;
}

void cover(const LibEntry& e, float x, float y, float w, float h, float rad, bool pixels) {
	int iw = (int)w, ih = (int)h;
	SDL_Texture* t = e.book ? bookCoverFor(e.path, iw, ih, pixels) : e.s ? coverTexture(*e.s, iw, ih, pixels) : nullptr;
	if (t) {
		if (rad > 0) G.imageRR(t, x, y, w, h, rad);
		else G.image(t, x, y, w, h);
		return;
	}
	Use u(e.book ? F_SERIF : F_SYS);
	if (e.book) bookPlaceholderFor(x, y, w, h, e.title, e.author);
	else placeholderCover(x, y, w, h, e.title);
}

Color tone(const LibEntry& e) {
	Color c = rgba(96, 100, 112);
	if (e.book) bookTone(e.path, e.title, c);
	else if (e.s) seriesTone(*e.s, c);
	return c;
}

Color inkOn(Color bg) { return luma(bg) > 0.22f ? mix(bg, rgba(8, 8, 12), 0.86f) : mix(bg, rgba(255, 252, 244), 0.92f); }

void star(float cx, float cy, float r, Color c) {
	std::vector<SDL_FPoint> p;
	for (int k = 0; k < 10; k++) {
		float a = -1.5708f + k * 0.6283f, q = k % 2 ? r * 0.45f : r;
		p.push_back({cx + std::cos(a) * q, cy + std::sin(a) * q});
	}
	bool was = G.smooth;
	G.smooth = false; // not convex
	G.fan(p, cx, cy, c);
	G.smooth = was;
}

void check(float cx, float cy, float z, float lw, Color c) {
	G.path({{cx - z * 0.45f, cy + z * 0.02f}, {cx - z * 0.1f, cy + z * 0.36f}, {cx + z * 0.5f, cy - z * 0.36f}}, lw, c);
}

void ribbon(float x, float y, float w, float h, Color c) {
	bool was = G.smooth;
	G.smooth = false;
	G.fan({{x, y}, {x + w, y}, {x + w, y + h}, {x + w / 2, y + h - w * 0.45f}, {x, y + h}}, x + w / 2, y + h * 0.2f, c);
	G.smooth = was;
}

float button(int face, const std::string& label, float x, float y, float h, float rad, int px, Color bg, Color fg, bool key) {
	float k = std::round(h * 0.64f), pad = (h - k) / 2, w = (key ? pad + k + 12 : h * 0.45f) + width(face, label, px) + h * 0.45f;
	G.fillRR(x, y, w, h, rad, bg);
	if (key) {
		G.circle(x + pad + k / 2, y + h / 2, k / 2, fg);
		text(face, "A", x + pad + k / 2, y + h / 2, (int)(k * 0.5f), bg, Align::Center);
	}
	text(face, label, x + (key ? pad + k + 12 : h * 0.45f), y + h / 2, px, fg);
	return w;
}

std::string verb(const LibEntry& e) { return tr(e.done ? "Читать снова" : e.started ? "Читать дальше" : "Читать"); }

int minutesLeft(const LibEntry& e) {
	if (e.book || !e.reading() || e.pages <= 0 || !S.contains("stats") || !S["stats"].is_object()) return 0;
	double pages = S["stats"].value("pages", 0.0), ms = S["stats"].value("ms", 0.0);
	if (pages < 20 || ms <= 0) return 0;
	return (int)std::ceil((e.pages - 1 - e.page) * ms / pages / 60000);
}

uint32_t hash(const std::string& s) {
	uint32_t h = 2166136261u;
	for (unsigned char c : s) h = (h ^ c) * 16777619u;
	return h;
}

std::vector<int> readingNow(const std::vector<LibEntry>& v) {
	std::vector<int> r;
	for (size_t i = 0; i < v.size(); i++)
		if (v[i].reading()) r.push_back((int)i);
	std::stable_sort(r.begin(), r.end(), [&](int a, int b) { return v[a].t > v[b].t; });
	return r;
}

std::vector<int> latest(const std::vector<LibEntry>& v) {
	std::vector<int> r(v.size());
	for (size_t i = 0; i < v.size(); i++) r[i] = (int)i;
	std::stable_sort(r.begin(), r.end(), [&](int a, int b) { return std::max(v[a].t, v[a].added) > std::max(v[b].t, v[b].added); });
	return r;
}

std::string surname(const std::string& a) {
	size_t e = a.size();
	while (e > 0 && a[e - 1] == ' ') e--;
	size_t c = a.find(',');
	if (c != std::string::npos && c > 0) return a.substr(0, c);
	size_t p = a.rfind(' ', e ? e - 1 : 0);
	return p == std::string::npos ? a.substr(0, e) : a.substr(p + 1, e - p - 1);
}

std::vector<Shelfful> grouped(const std::vector<LibEntry>& v, bool series) {
	std::map<std::string, std::vector<int>> by;
	for (size_t i = 0; i < v.size(); i++) by[series ? v[i].series : v[i].author].push_back((int)i);
	std::vector<Shelfful> out;
	Shelfful none;
	for (auto& [k, refs] : by) {
		if (k.empty()) none = {tr(series ? "Без серии" : "Без автора"), refs};
		else out.push_back({series ? k : surname(k), refs});
	}
	std::stable_sort(out.begin(), out.end(), [](const Shelfful& a, const Shelfful& b) { return natLess(a.name, b.name); });
	if (!none.refs.empty()) out.push_back(none);
	for (auto& g : out)
		std::stable_sort(g.refs.begin(), g.refs.end(), [&](int a, int b) {
			if (v[a].series == v[b].series && v[a].seriesNo != v[b].seriesNo) return v[a].seriesNo < v[b].seriesNo;
			return natLess(v[a].title, v[b].title);
		});
	return out;
}

} // namespace sk

// ---------- the selection ----------

std::unique_ptr<SkinUi> SkinUi::make(int skin) {
	std::unique_ptr<SkinUi> u;
	if (skin == SKIN_SHELF) u = makeShelf();
	else if (skin == SKIN_CINEMA) u = makeCinema();
	else if (skin == SKIN_METRO) u = makeMetro();
	else u = makeQuest();
	u->skin = skin;
	return u;
}

void SkinUi::set(LibModel&& model) {
	std::string keep = ref >= 0 && ref < (int)m.items.size() ? m.items[ref].path : "";
	m = std::move(model);
	ref = -1;
	for (size_t i = 0; i < m.items.size() && !keep.empty(); i++)
		if (m.items[i].path == keep) ref = (int)i;
	boxes.clear();
	reveal = true;
}

const SkinUi::Box* SkinUi::find(const std::string& uid) const {
	for (auto& b : boxes)
		if (b.uid == uid) return &b;
	return nullptr;
}

const LibEntry* SkinUi::current() const { return ref >= 0 && ref < (int)m.items.size() ? &m.items[ref] : nullptr; }

void SkinUi::select(const std::string& path) {
	for (size_t i = 0; i < m.items.size(); i++)
		if (m.items[i].path == path) {
			ref = (int)i;
			cur.clear(); // the box of the entry is found at the next drawing
			reveal = true;
		}
}

void SkinUi::box(const std::string& uid, int r, float x, float y, float w, float h, int act, int row, bool v) {
	// boxes are kept where they will be once the scrolling stops
	if (v) y += vPos - vTo;
	if (row >= 0) x += rows[row].pos - rows[row].to;
	boxes.push_back({uid, r, x, y, w, h, act, row, v});
}

void SkinUi::draw(float W, float H) {
	G.smooth = true;
	if (m.items.empty()) {
		boxes.clear();
		frame(W, H);
		empty(W, H);
		G.smooth = false;
		return;
	}
	auto pass = [&] {
		boxes.clear();
		vMax = 0;
		for (auto& [k, r] : rows) r.max = 0;
		paint(W, H);
		G.unclip();
	};
	pass();
	if (!find(cur)) {
		// the first box of the entry chosen before, else the first entry
		const Box* to = nullptr;
		for (auto& b : boxes)
			if (b.ref >= 0 && b.act == Read && (b.ref == ref || (ref < 0 && !to))) {
				to = &b;
				break;
			}
		if (!to)
			for (auto& b : boxes)
				if (b.ref >= 0 && b.act == Read) {
					to = &b;
					break;
				}
		if (to) {
			cur = to->uid;
			ref = to->ref;
			pass();
		}
	}
	if (const Box* b = find(cur)) {
		if (b->ref >= 0) ref = b->ref;
		if (reveal) {
			if (b->v) {
				if (b->y < vTop) vTo -= vTop - b->y;
				else if (b->y + b->h > vBottom) vTo += b->y + b->h - vBottom;
				if (vTo < 60 && b->y + b->h <= vBottom - 60) vTo = 0; // the first line shows its heading too
			}
			if (b->row >= 0) {
				Row& r = rows[b->row];
				if (b->x < r.left) r.to -= r.left - b->x;
				else if (b->x + b->w > r.right) r.to += b->x + b->w - r.right;
			}
		}
	}
	reveal = false;
	bool moving = false;
	auto ease = [&](float& pos, float& to, float mx) {
		to = std::clamp(to, 0.f, std::max(0.f, mx));
		if (std::fabs(to - pos) < 1) pos = to;
		else {
			pos += (to - pos) * 0.28f;
			moving = true;
		}
	};
	float was = vPos;
	ease(vPos, vTo, vMax);
	bool again = vPos != was;
	for (auto& [k, r] : rows) {
		was = r.pos;
		ease(r.pos, r.to, r.max);
		again |= r.pos != was;
	}
	if (moving || again) app::animate(40);
	G.smooth = false;
}

void SkinUi::empty(float W, float H) {
	float cx = W / 2 + 40, cy = H / 2;
	float big1 = skin == SKIN_QUEST ? 1.3f : 1; // a narrow typeface
	auto big = [&](const std::string& s, float y, int px) { px = (int)(px * big1); sk::text(font(true), sk::fit(font(true), s, px, W - 320), cx, y, px, ink(), Align::Center); };
	auto small = [&](const std::string& s, float y, int px = 18) { px = (int)(px * big1); sk::text(font(false), sk::fit(font(false), s, px, W - 320), cx, y, px, dim(), Align::Center); };
	if (!m.query.empty()) {
		big(std::string(tr("Ничего не найдено: «")) + m.query + "»", cy - 20, 26);
		small(tr("B — показать всю библиотеку"), cy + 24);
	} else if (m.filtered) {
		big(std::string(tr(m.tab == 2 ? "Нет книг: " : "Нет серий: ")) + m.order, cy - 20, 26);
		small(tr("«−» → Показывать — сменить фильтр"), cy + 24);
	} else if (m.tab == 2) {
		big(tr("Книг пока нет"), cy - 60, 30);
		small(tr("Скопируйте книги на карту памяти в папку"), cy - 8, 20);
		small("sdmc:/books", cy + 26, 20);
		small(tr("Подходят EPUB, FB2, FB2.ZIP и TXT"), cy + 66);
		small(tr("или загрузите по Wi-Fi: «−» → Загрузка по Wi-Fi"), cy + 98);
	} else {
		big(tr("Библиотека пуста"), cy - 60, 30);
		small(tr("Скопируйте комиксы на карту памяти в папку"), cy - 8, 20);
		small(tr("sdmc:/comics/Название серии/Глава.cbz"), cy + 26, 20);
		small(tr("Подходят CBZ, ZIP, CBR, RAR, 7Z и папки с картинками"), cy + 66);
		small(tr("или загрузите по Wi-Fi: «−» → Загрузка по Wi-Fi"), cy + 98);
	}
}

void SkinUi::activate(const Box& b) {
	// a copy: opening a view may rebuild the boxes
	int act = b.act, r = b.ref >= 0 ? b.ref : ref;
	if (act == Tab0 || act == Tab1 || act == Tab2) return act - Tab0 == m.tab ? void() : switchTab(act - Tab0);
	if (act == Settings) return app::push(new SettingsView(m.tab == 2 ? SettingsView::CAT_BOOKS : 0));
	if (act == Upload) return app::push(new UploadView());
	if (act == Statistics) return app::push(new StatsView(m.tab == 2 ? 1 : 0));
	if (act == Search) return search ? search() : void();
	if (r >= 0 && r < (int)m.items.size() && open) {
		LibEntry e = m.items[r];
		open(e, act == List);
	}
}

bool SkinUi::key(Key k) {
	if (boxes.empty()) return false;
	const Box* c = find(cur);
	if (k == Key::A) {
		if (c) activate(*c);
		return true;
	}
	if (k != Key::Up && k != Key::Down && k != Key::Left && k != Key::Right) return false;
	if (!c) return true;
	float cx = c->x + c->w / 2, cb = c->y + c->h;
	const Box* best = nullptr;
	if (k == Key::Left || k == Key::Right) {
		float bd = 1e9f;
		for (auto& b : boxes) {
			if (&b == c) continue;
			float dx = b.x + b.w / 2 - cx;
			if (k == Key::Left ? dx > -4 : dx < 4) continue;
			float over = std::min(cb, b.y + b.h) - std::max(c->y, b.y);
			if (over < std::min(c->h, b.h) * 0.4f && std::fabs(b.y + b.h - cb) > 24) continue;
			// the same row first, then whatever stands beside it
			float d = std::fabs(dx) + (b.row != c->row ? 400 : 0) + std::fabs(b.y + b.h - cb) * 0.5f;
			if (d < bd) bd = d, best = &b;
		}
	} else {
		// the nearest line of boxes above or below, and in it the one nearest sideways;
		// titles and navigation are two worlds, crossed only when there is nothing else that way
		auto dist = [&](const Box& b) { return k == Key::Down ? b.y + b.h - cb : cb - (b.y + b.h); };
		auto nav = [](const Box& b) { return b.act > List; };
		for (int pass = 0; pass < 2 && !best; pass++) {
			float gap = 1e9f, bd = 1e9f;
			for (auto& b : boxes)
				if (&b != c && dist(b) > 12 && (pass || nav(b) == nav(*c))) gap = std::min(gap, dist(b));
			for (auto& b : boxes) {
				float d = dist(b);
				if (&b == c || d <= 12 || d > gap + 26 || (!pass && nav(b) != nav(*c))) continue;
				float side = std::max(0.f, std::max(b.x - cx, cx - (b.x + b.w)));
				float q = side * 4 + std::fabs(b.x + b.w / 2 - cx);
				if (q < bd) bd = q, best = &b;
			}
		}
	}
	if (best) {
		cur = best->uid;
		if (best->ref >= 0) ref = best->ref;
		reveal = true;
		app::invalidate();
	}
	return true;
}

void SkinUi::tap(float x, float y) {
	const Box* hit = nullptr;
	for (auto& b : boxes) {
		if (b.v && (y < vTop - 8 || y > vBottom + 8)) continue;
		if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) hit = &b;
	}
	if (!hit) return;
	// the first touch chooses a title, the second one opens it; buttons work at once
	bool title = hit->ref >= 0 && hit->act == Read, same = hit->uid == cur;
	Box b = *hit;
	if (title || b.act <= List) {
		cur = b.uid;
		if (b.ref >= 0) ref = b.ref;
		reveal = true;
	}
	if (!title || same) activate(b);
}

void SkinUi::drag(float dx, float dy, float, float y) {
	if (std::fabs(dx) > std::fabs(dy))
		for (auto& [k, r] : rows)
			if (r.max > 0 && y >= r.y && y <= r.y + r.h) {
				r.to = r.pos = std::clamp(r.pos - dx, 0.f, r.max);
				return;
			}
	if (std::fabs(dy) >= std::fabs(dx)) vTo = vPos = std::clamp(vPos - dy, 0.f, std::max(0.f, vMax));
}
