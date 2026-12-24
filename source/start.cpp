// The home tab: what is being read now, the daily goal, and what was added lately.
#include "covers.h"
#include "i18n.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "views.h"
#include <algorithm>
#include <cmath>
#include <ctime>

void noteAdded(const std::string& path, bool book) {
	// comics are remembered by their series (the first folder under comics), books by the file
	std::string key = path;
	if (!book) {
		const std::string root = "sdmc:/comics/";
		if (path.rfind(root, 0) == 0) {
			size_t e = path.find('/', root.size());
			if (e != std::string::npos) key = path.substr(0, e);
		}
	}
	json& a = S["added"];
	if (!a.is_array()) a = json::array();
	for (auto it = a.begin(); it != a.end();)
		if (it->is_object() && it->value("p", std::string()) == key) it = a.erase(it);
		else ++it;
	a.insert(a.begin(), {{"p", key}, {"k", book ? "b" : "c"}, {"t", nowMs()}});
	while (a.size() > 16) a.erase(a.end() - 1);
	saveState();
}

StartView::StartView() {
	S["tab"] = "home";
	reload();
}

void StartView::reload() {
	series.clear();
	libraryDirty = false;
	for (auto& s : scanLibrary()) series.push_back(std::make_shared<Series>(std::move(s)));
}

SkinUi* StartView::skin() {
	if (!skinOn()) {
		ui.reset();
		return nullptr;
	}
	if (!ui || ui->skin != skinId()) {
		ui = SkinUi::make(skinId());
		ui->open = [](const LibEntry& e, bool list) {
			if (e.book) app::push(new BookReaderView(e.path));
			else if (list || e.done) openSeries(e.s);
			else readSeries(e.s);
		};
		uiRev = -1;
	}
	if (uiRev != gLibRev) {
		uiRev = gLibRev;
		LibModel lm;
		lm.items = comicEntries(series);
		for (auto& b : bookEntries(allBooks())) lm.items.push_back(b);
		ui->set(std::move(lm));
	}
	return ui.get();
}

void StartView::update() {
	// titles and colours found in the background
	if (ui && uiRev != gLibRev) app::invalidate();
}

void StartView::enter() {
	if (libraryDirty) reload();
	uiRev = -1;
	app::invalidate();
}

SeriesPtr StartView::seriesAt(const std::string& path) {
	for (auto& s : series)
		if (s->path == path) return s;
	return nullptr;
}

static constexpr float CARD_H = 124;

void StartView::layout(float W, float H) {
	items.clear();
	bool wide = W >= 1000;
	float pad = wide ? 32 : 24, gap = 16, y = HEADER_H + 20;
	float cw = wide ? (W - pad * 2 - gap) / 2 : W - pad * 2;
	// what is being read now
	items.push_back({Item::Comic, pad, y, cw, CARD_H, "", ""});
	if (S.contains("last") && S["last"].is_object()) items.back().path = S["last"].value("s", ""), items.back().book = S["last"].value("b", "");
	float bx = wide ? pad + cw + gap : pad, by = wide ? y : y + CARD_H + gap;
	items.push_back({Item::Book, bx, by, cw, CARD_H, sget("lastBook", ""), ""});
	y = by + CARD_H + gap;
	// goal, streak and the week
	items.push_back({Item::Stats, pad, y, W - pad * 2, 112, "", ""});
	y += 112 + 34;
	// recently added
	// covers as large as the room left allows
	float tileH = std::clamp(H - FOOTER_H - y - 30, 110.f, wide ? 230.f : 200.f), tileW = std::round(tileH / 1.4f);
	float x = pad;
	if (S.contains("added") && S["added"].is_array())
		for (auto& e : S["added"]) {
			if (!e.is_object()) continue;
			std::string p = e.value("p", "");
			if (p.empty() || !pathExists(p)) continue;
			if (x + tileW > W - pad + 1 || y + tileH > H - FOOTER_H) break;
			items.push_back({e.value("k", "c") == "b" ? Item::Book : Item::Comic, x, y, tileW, tileH, p, "added"});
			x += tileW + gap;
		}
	sel = std::clamp(sel, 0, (int)items.size() - 1);
}

static void progressBar(float x, float y, float w, float f, const Theme& t) {
	G.fillRR(x, y, w, 6, 3, t.track);
	if (f > 0) G.fillRR(x, y, std::max(6.f, w * std::min(1.f, f)), 6, 3, t.accent);
}

void StartView::draw(float W, float H) {
	if (SkinUi* u = skin()) return u->draw(W, H);
	const Theme& t = T();
	layout(W, H);
	libraryHeader(W, 0);
	bool wide = W >= 1000;
	float pad = wide ? 32 : 24;
	for (int i = 0; i < (int)items.size(); i++) {
		const Item& it = items[i];
		bool on = i == sel;
		if (it.book == "added") continue; // drawn below with their title
		if (it.kind == Item::Comic || it.kind == Item::Book) {
			G.fillRR(it.x, it.y, it.w, it.h, 14, t.card);
			if (on) G.strokeRR(it.x - 4, it.y - 4, it.w + 8, it.h + 8, 17, t.accent, 3);
			float cx = it.x + 16, cy = it.y + 16, covW = 66, covH = 92;
			float tx = cx + covW + 18, tw = it.w - (tx - it.x) - 20;
			G.text(tr(it.kind == Item::Comic ? "КОМИКС" : "КНИГА"), tx, it.y + 24, 12, t.accent);
			if (it.kind == Item::Comic) {
				SeriesPtr s = it.path.empty() ? nullptr : seriesAt(it.path);
				Progress pr;
				if (!s || !getProgress(it.book, pr)) {
					placeholderCover(cx, cy, covW, covH, "");
					G.text(tr("Начните читать комикс"), tx, it.y + 56, 20, t.muted);
					G.text(tr("Он появится здесь, чтобы продолжить одной кнопкой"), tx, it.y + 84, 14, t.muted);
					continue;
				}
				if (SDL_Texture* tex = coverTexture(*s, (int)covW, (int)covH)) G.image(tex, cx, cy, covW, covH);
				else placeholderCover(cx, cy, covW, covH, s->title);
				G.text(G.fit(s->title, 22, tw), tx, it.y + 54, 22, t.text);
				std::string ch = stripExt(baseName(it.book));
				if (S.contains("names") && S["names"].is_object() && S["names"].contains(it.book) && S["names"][it.book].is_string())
					ch = S["names"][it.book].get<std::string>();
				G.text(G.fit(ch + " · " + trf("страница %d из %d", pr.p + 1, std::max(1, pr.n)), 15, tw), tx, it.y + 80, 15, t.muted);
				progressBar(tx, it.y + 98, tw, pr.n ? (pr.p + 1) / (float)pr.n : 0, t);
			} else {
				if (it.path.empty() || !pathExists(it.path)) {
					placeholderCover(cx, cy, covW, covH, "");
					G.text(tr("Начните читать книгу"), tx, it.y + 56, 20, t.muted);
					G.text(tr("Она появится здесь, чтобы продолжить одной кнопкой"), tx, it.y + 84, 14, t.muted);
					continue;
				}
				std::string title, author;
				double pct;
				bookInfo(it.path, title, author, pct);
				if (SDL_Texture* tex = bookCoverFor(it.path, (int)covW, (int)covH)) G.image(tex, cx, cy, covW, covH);
				else bookPlaceholderFor(cx, cy, covW, covH, title, author);
				G.text(G.fit(title, 22, tw), tx, it.y + 54, 22, t.text);
				G.text(G.fit((author.empty() ? "" : author + " · ") + std::to_string((int)std::lround(pct * 100)) + "%", 15, tw), tx, it.y + 80, 15, t.muted);
				progressBar(tx, it.y + 98, tw, (float)pct, t);
			}
			if (on && wide) {
				float kw = G.textW(tr("Читать"), 15) + 44;
				G.fillRR(it.x + it.w - kw - 16, it.y + 14, kw, 32, 16, t.accent);
				G.circle(it.x + it.w - kw - 16 + 16, it.y + 30, 11, t.on);
				G.text("A", it.x + it.w - kw, it.y + 30, 12, t.accent, Align::Center);
				G.text(tr("Читать"), it.x + it.w - kw + 16, it.y + 30, 15, t.on);
			}
		} else if (it.kind == Item::Stats) {
			G.fillRR(it.x, it.y, it.w, it.h, 14, t.card);
			if (on) G.strokeRR(it.x - 4, it.y - 4, it.w + 8, it.h + 8, 17, t.accent, 3);
			time_t now = time(nullptr);
			int goal = dailyGoal(), today = pagesOnDay(now), run = readingStreak(), best = bestStreak();
			float lw = it.w * (wide ? 0.45f : 0.55f), lx = it.x + 20;
			if (goal) {
				G.text(tr("ЦЕЛЬ НА СЕГОДНЯ"), lx, it.y + 22, 12, t.accent);
				G.text(trf("%d из %d стр.", today, goal), lx, it.y + 52, 22, t.text);
				float f = std::min(1.f, today / (float)goal);
				G.fillRR(lx, it.y + 72, lw - 40, 6, 3, t.track);
				if (f > 0) G.fillRR(lx, it.y + 72, std::max(6.f, (lw - 40) * f), 6, 3, f >= 1 ? t.ok : t.accent);
			} else {
				G.text(tr("СЕГОДНЯ"), lx, it.y + 22, 12, t.accent);
				G.text(trf("%d стр.", today), lx, it.y + 52, 22, t.text);
				G.text(tr("Цель можно задать в настройках"), lx, it.y + 76, 13, t.muted);
			}
			G.text(trf("Дней подряд: %d · рекорд %d", run, best), lx, it.y + 96, 14, t.muted);
			// pages per day, this week
			float gx = it.x + lw, gw = it.w - lw - 20, top = it.y + 30, gh = it.h - 54;
			G.text(tr("ЗА НЕДЕЛЮ"), gx, it.y + 22, 12, t.muted);
			int vals[7], mx = 1;
			for (int d = 0; d < 7; d++) mx = std::max(mx, vals[d] = pagesOnDay(now - (time_t)(6 - d) * 86400));
			float bw = gw / 7;
			for (int d = 0; d < 7; d++) {
				float bh = std::round(vals[d] / (float)mx * gh), bx = gx + d * bw;
				G.fillRR(bx + 4, top, bw - 8, gh, 5, t.raised);
				if (bh > 0) G.fillRR(bx + 4, top + gh - bh, bw - 8, bh, std::min(5.f, bh / 2), d == 6 ? t.accent : t.muted);
				time_t tt = now - (time_t)(6 - d) * 86400;
				struct tm lt;
				localtime_r(&tt, &lt);
				G.text(std::to_string(lt.tm_mday), bx + bw / 2, top + gh + 12, 12, d == 6 ? t.text : t.muted, Align::Center);
			}
		}
	}
	// recently added
	float ry = 0;
	bool any = false;
	for (auto& it : items)
		if (it.book == "added") ry = it.y, any = true;
	const Item& st = items[2];
	float hy = st.y + st.h + 22;
	G.text(tr("Недавно добавлено"), pad, hy, 18, t.text);
	if (!any) G.text(tr("Загрузите комиксы и книги по Wi-Fi: «−» → Загрузка по Wi-Fi"), pad, hy + 40, 15, t.muted);
	(void)ry;
	for (int i = 0; i < (int)items.size(); i++) {
		const Item& it = items[i];
		if (it.book != "added") continue;
		std::string title;
		if (it.kind == Item::Comic) {
			SeriesPtr s = seriesAt(it.path);
			title = s ? s->title : baseName(it.path);
			if (s && coverTexture(*s, (int)it.w, (int)it.h)) G.image(coverTexture(*s, (int)it.w, (int)it.h), it.x, it.y, it.w, it.h);
			else placeholderCover(it.x, it.y, it.w, it.h, title);
		} else {
			std::string author;
			double pct;
			bookInfo(it.path, title, author, pct);
			if (SDL_Texture* tex = bookCoverFor(it.path, (int)it.w, (int)it.h)) G.image(tex, it.x, it.y, it.w, it.h);
			else bookPlaceholderFor(it.x, it.y, it.w, it.h, title, author);
		}
		if (i == sel) G.strokeRR(it.x - 4, it.y - 4, it.w + 8, it.h + 8, 11, t.accent, 3);
		if (it.y + it.h + 18 < H - FOOTER_H) G.text(G.fit(title, 13, it.w), it.x, it.y + it.h + 14, 13, t.text);
	}
	footer(W, H, {{"A", tr("Открыть")}, {"−", tr("Меню")}, {"L / R", tr("Комиксы / Книги")}, {"Y", tr("Поворот экрана")}, {"+", tr("Выход")}});
}

void StartView::activate(const Item& it) {
	if (it.kind == Item::Stats) return app::push(new StatsView(0));
	if (it.kind == Item::Book) {
		if (it.path.empty() || !pathExists(it.path)) return switchTab(2);
		return app::push(new BookReaderView(it.path));
	}
	SeriesPtr s = it.path.empty() ? nullptr : seriesAt(it.path);
	if (!s) return switchTab(1);
	openSeries(s, it.book == "added" ? "" : it.book);
}

void StartView::menu() {
	std::vector<MenuView::Item> m;
	if (SkinUi* u = skin())
		if (const LibEntry* e = u->current(); e && !e->book && e->s && !e->s->single) {
			SeriesPtr s = e->s;
			m.push_back({trf("Все главы: %s", e->title.c_str()), [s] { openSeries(s); }});
		}
	m.push_back(skinMenuItem(this));
	m.push_back({tr("Загрузка по Wi-Fi"), [] { app::push(new UploadView()); }});
	m.push_back({tr("Статистика чтения"), [] { app::push(new StatsView(0)); }});
	m.push_back({tr("Проверить обновления"), [] { app::push(new UpdateView()); }});
	m.push_back({tr("Настройки"), [] { app::push(new SettingsView()); }});
	app::push(new MenuView(this, tr("Главная"), m));
}

void StartView::key(Key k) {
	layout(app::width(), app::height());
	if (k == Key::L || k == Key::R) return switchTab(k == Key::L ? 2 : 1);
	if (k == Key::Minus) return menu();
	if (k == Key::X) return app::push(new SettingsView());
	if (SkinUi* u = skin()) {
		u->key(k);
		return;
	}
	if (items.empty()) return;
	if (k == Key::A) return activate(items[sel]);
	// to the nearest item in the direction of the arrow
	const Item& c = items[sel];
	float cx = c.x + c.w / 2, cy = c.y + c.h / 2;
	int best = -1;
	float bd = 1e9f;
	for (int i = 0; i < (int)items.size(); i++) {
		if (i == sel) continue;
		const Item& o = items[i];
		float ox = o.x + o.w / 2, oy = o.y + o.h / 2, dx = ox - cx, dy = oy - cy;
		bool ok = (k == Key::Right && dx > 10 && std::fabs(dy) < c.h / 2 + o.h / 2) || (k == Key::Left && dx < -10 && std::fabs(dy) < c.h / 2 + o.h / 2) ||
		          (k == Key::Down && dy > 10) || (k == Key::Up && dy < -10);
		if (!ok) continue;
		float d = (k == Key::Up || k == Key::Down) ? std::fabs(dy) * 1.0f + std::fabs(dx) * 0.6f : std::fabs(dx) + std::fabs(dy) * 2;
		if (d < bd) bd = d, best = i;
	}
	if (best >= 0) sel = best;
	app::invalidate();
}

void StartView::drag(float dx, float dy, float x, float y) {
	if (SkinUi* u = skin()) u->drag(dx, dy, x, y);
}

void StartView::tap(float x, float y) {
	if (SkinUi* u = skin()) return u->tap(x, y);
	float W = app::width(), H = app::height();
	layout(W, H);
	if (y < HEADER_H) {
		int tab = libraryTabAt(x, y, W);
		if (tab == 1 || tab == 2) return switchTab(tab);
		if (x > W - 220) app::push(new SettingsView());
		return;
	}
	for (int i = 0; i < (int)items.size(); i++) {
		const Item& it = items[i];
		if (x >= it.x && x <= it.x + it.w && y >= it.y && y <= it.y + it.h) {
			sel = i;
			return activate(it);
		}
	}
}
