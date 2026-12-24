#include "i18n.h"
#include "covers.h"
#include "platform.h"
#include "util.h"
#include "views.h"
#include <algorithm>
#include <cmath>

static HomeView* gHome = nullptr;

static const char* FILTERS[] = {"all", "new", "reading", "done", "fav"};
static const char* FILTER_NAMES[] = {"все", "не начатые", "читаю", "прочитанные", "избранное"};

static std::string filterId() { return sget("filter", "all"); }
static bool filtered() { return filterId() != "all"; }

static std::string filterLabel(const std::string& f) {
	if (f.rfind("tag:", 0) == 0) return trf("метка «%s»", f.substr(4).c_str());
	for (int i = 0; i < 5; i++)
		if (f == FILTERS[i]) return tr(FILTER_NAMES[i]);
	return tr("все");
}

// ---------- favourites and tags ----------

static bool isFav(const std::string& path) { return S.contains("fav") && S["fav"].is_object() && S["fav"].value(path, false); }

static void setFav(const std::string& path, bool on) {
	if (!S["fav"].is_object()) S["fav"] = json::object();
	if (on) S["fav"][path] = true;
	else S["fav"].erase(path);
	saveState();
}

static std::vector<std::string> tagsOf(const std::string& path) {
	std::vector<std::string> out;
	if (S.contains("tags") && S["tags"].is_object() && S["tags"].contains(path) && S["tags"][path].is_array())
		for (auto& t : S["tags"][path])
			if (t.is_string()) out.push_back(t.get<std::string>());
	return out;
}

/** Every tag in use, sorted. */
static std::vector<std::string> allTags() {
	std::vector<std::string> out;
	if (S.contains("tags") && S["tags"].is_object())
		for (auto it = S["tags"].begin(); it != S["tags"].end(); ++it)
			if (it->is_array())
				for (auto& t : *it)
					if (t.is_string() && std::find(out.begin(), out.end(), t.get<std::string>()) == out.end()) out.push_back(t.get<std::string>());
	std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return natLess(a, b); });
	return out;
}

static void toggleTag(const std::string& path, const std::string& tag) {
	if (!S["tags"].is_object()) S["tags"] = json::object();
	auto cur = tagsOf(path);
	auto it = std::find(cur.begin(), cur.end(), tag);
	bool had = it != cur.end();
	if (had) cur.erase(it);
	else cur.push_back(tag);
	if (cur.empty()) S["tags"].erase(path);
	else S["tags"][path] = cur;
	// a filter by a tag nobody has any more shows nothing: back to all
	std::string f = filterId();
	if (f.rfind("tag:", 0) == 0) {
		auto all = allTags();
		if (std::find(all.begin(), all.end(), f.substr(4)) == all.end()) S["filter"] = "all";
	}
	saveState();
	app::toast(trf(had ? "Метка «%s» снята" : "Метка «%s» добавлена", tag.c_str()));
}

/** 0 = not started, 1 = reading, 2 = finished. */
static int seriesState(Series& s, const Stats& st) {
	if (!st.started) return 0;
	int total = totalFor(s);
	if (total > 0 && st.done >= total) return 2;
	if (total == 1 && st.hasLast && st.last.d) return 2;
	return 1;
}
static constexpr float CONT_H = 84;

void coverProbed(const std::string& seriesPath, const Probe& p) {
	gLibRev++;
	if (gHome) gHome->onProbe(seriesPath, p);
	else {
		Series s; // no list of comics on the screen: only the counts are stored
		s.path = seriesPath;
		applyProbe(s, p);
	}
}

HomeView::HomeView() {
	gHome = this;
	reload();
}

HomeView::~HomeView() {
	if (gHome == this) gHome = nullptr;
}

void HomeView::reload() {
	all.clear();
	libraryDirty = false;
	for (auto& s : scanLibrary()) all.push_back(std::make_shared<Series>(std::move(s)));
	refresh();
	std::string b;
	Progress pr;
	sel = contSeries(b, pr) ? -1 : 0;
	app::invalidate();
}

SkinUi* HomeView::skin() {
	if (!skinOn()) {
		ui.reset();
		return nullptr;
	}
	if (!ui || ui->skin != skinId()) {
		ui = SkinUi::make(skinId());
		ui->open = [](const LibEntry& e, bool list) {
			if (list || e.done) openSeries(e.s);
			else readSeries(e.s);
		};
		ui->search = [this] { search(); };
		uiOld = true;
	}
	if (uiOld) {
		uiOld = false;
		LibModel lm;
		lm.tab = 1;
		lm.items = comicEntries(items);
		lm.sort = sget("sort", "recent");
		lm.query = query;
		lm.filtered = filtered();
		lm.order = !query.empty() ? tr("поиск «") + query + tr("» · B — сбросить") : lm.sort == "recent" ? tr("сначала недавние") : tr("по названию");
		if (filtered() && query.empty()) lm.order = items.empty() ? filterLabel(filterId()) : lm.order + " · " + filterLabel(filterId());
		ui->set(std::move(lm));
	}
	return ui.get();
}

void HomeView::refresh() {
	uiOld = true;
	all.erase(std::remove_if(all.begin(), all.end(), [](const SeriesPtr& s) { return s->scanned && s->groups.empty(); }), all.end());
	items.clear();
	std::string q = lowerUtf8(query);
	std::string f = filterId();
	int fi = 0;
	for (int i = 1; i < 4; i++)
		if (f == FILTERS[i]) fi = i;
	std::string tag = f.rfind("tag:", 0) == 0 ? f.substr(4) : "";
	for (auto& s : all) {
		if (!q.empty() && lowerUtf8(s->title).find(q) == std::string::npos) continue;
		if (fi && seriesState(*s, statsFor(s->path)) != fi - 1) continue;
		if (f == "fav" && !isFav(s->path)) continue;
		if (!tag.empty()) {
			auto ts = tagsOf(s->path);
			if (std::find(ts.begin(), ts.end(), tag) == ts.end()) continue;
		}
		items.push_back(s);
	}
	stats.clear();
	for (auto& s : items) stats[s->path] = statsFor(s->path);
	bool recent = sget("sort", "recent") == "recent";
	std::stable_sort(items.begin(), items.end(), [&](const SeriesPtr& a, const SeriesPtr& b) {
		if (recent) {
			double ta = stats[a->path].t, tb = stats[b->path].t;
			if (ta != tb) return ta > tb;
		}
		return natLess(a->title, b->title);
	});
}

void HomeView::onProbe(const std::string& path, const Probe& p) {
	for (auto& s : all)
		if (s->path == path) {
			applyProbe(*s, p);
			uiOld = true;
			if (filtered()) {
				std::string cur = sel >= 0 && sel < (int)items.size() ? items[sel]->path : "";
				refresh();
				if (!cur.empty()) selectPath(cur);
			}
		}
}

void HomeView::enter() {
	if (libraryDirty) {
		std::string cur = sel >= 0 && sel < (int)items.size() ? items[sel]->path : "";
		reload();
		if (!cur.empty()) selectPath(cur);
		return;
	}
	std::string cur = sel >= 0 && sel < (int)items.size() ? items[sel]->path : "";
	refresh();
	if (!cur.empty())
		for (size_t i = 0; i < items.size(); i++)
			if (items[i]->path == cur) sel = (int)i;
	std::string b;
	Progress pr;
	if (sel == -1 && !contSeries(b, pr)) sel = 0;
	sel = std::min(sel, (int)items.size() - 1);
}

SeriesPtr HomeView::contSeries(std::string& book, Progress& pr) {
	if (!query.empty() || !S.contains("last") || !S["last"].is_object()) return nullptr;
	std::string sp = S["last"].value("s", ""), bp = S["last"].value("b", "");
	if (!getProgress(bp, pr)) return nullptr;
	for (auto& s : all)
		if (s->path == sp) {
			book = bp;
			return s;
		}
	return nullptr;
}

HomeView::Layout HomeView::layout(float W, float H) {
	Layout L;
	bool wide = W >= 1000;
	L.pad = wide ? 32 : 24;
	L.cols = wide ? 8 : 4;
	L.gap = wide ? 20 : 16;
	L.colW = std::floor((W - L.pad * 2 - (L.cols - 1) * L.gap) / L.cols);
	L.coverH = std::round(L.colW * 1.4f);
	L.tileH = L.coverH + 6 + 20 + 14;
	L.contY = HEADER_H + 20;
	std::string b;
	Progress pr;
	L.gridY = L.contY + (contSeries(b, pr) ? CONT_H + 18 : 0) + 36;
	L.viewH = H - FOOTER_H - L.gridY;
	return L;
}

void HomeView::clampScroll(const Layout& L) {
	int rows = ((int)items.size() + L.cols - 1) / L.cols;
	scroll = std::clamp(scroll, 0.f, std::max(0.f, rows * L.tileH - L.viewH));
}

void HomeView::ensureVisible(const Layout& L) {
	if (sel < 0) {
		scroll = 0;
		return;
	}
	float top = (sel / L.cols) * L.tileH;
	if (top < scroll) scroll = top;
	if (top + L.tileH > scroll + L.viewH) scroll = top + L.tileH - L.viewH;
	clampScroll(L);
}

void HomeView::draw(float W, float H) {
	if (SkinUi* u = skin()) return u->draw(W, H);
	const Theme& t = T();
	Layout L = layout(W, H);
	libraryHeader(W, 1);
	if (items.empty() && filtered() && query.empty()) {
		G.text(std::string(tr("Нет серий: ")) + filterLabel(filterId()), W / 2, H / 2 - 20, 26, t.text, Align::Center);
		G.text(tr("«−» → Показывать — сменить фильтр"), W / 2, H / 2 + 24, 18, t.muted, Align::Center);
	} else if (items.empty() && !query.empty()) {
		G.text(tr("Ничего не найдено: «") + G.fit(query, 26, W - 320) + "»", W / 2, H / 2 - 20, 26, t.text, Align::Center);
		G.text(tr("B — показать всю библиотеку"), W / 2, H / 2 + 24, 18, t.muted, Align::Center);
	} else if (items.empty()) {
		G.text(tr("Библиотека пуста"), W / 2, H / 2 - 60, 30, t.text, Align::Center);
		G.text(tr("Скопируйте комиксы на карту памяти в папку"), W / 2, H / 2 - 8, 20, t.muted, Align::Center);
		G.text(G.fit(tr("sdmc:/comics/Название серии/Глава.cbz"), 20, W - 40), W / 2, H / 2 + 28, 20, t.accent, Align::Center);
		G.text(tr("Подходят CBZ, ZIP, CBR, RAR, 7Z и папки с картинками"), W / 2, H / 2 + 70, 18, t.muted, Align::Center);
		G.text(tr("или загрузите по Wi-Fi: «−» → Загрузка по Wi-Fi"), W / 2, H / 2 + 102, 18, t.muted, Align::Center);
	} else {
		clampScroll(L);
		std::string book;
		Progress pr;
		if (SeriesPtr cs = contSeries(book, pr)) {
			float cx = L.pad, cy = L.contY, cw = W - L.pad * 2;
			G.fillRR(cx, cy, cw, CONT_H, 14, t.card);
			if (sel == -1) G.strokeRR(cx - 4, cy - 4, cw + 8, CONT_H + 8, 17, t.accent, 3);
			if (SDL_Texture* tex = coverTexture(*cs, 44, 62)) G.image(tex, cx + 12, cy + 11, 44, 62);
			else placeholderCover(cx + 12, cy + 11, 44, 62, cs->title);
			bool wide = W >= 1000;
			float btnW = wide ? G.textW(tr("Читать дальше"), 17) + 70 : 0;
			float tx = cx + 74, maxW = cw - 74 - btnW - 24;
			std::string bname = book == cs->path ? "" : stripExt(baseName(book));
			{
				json& names = S["names"];
				if (names.contains(book) && names[book].is_string()) bname = names[book].get<std::string>();
			}
			std::string where = (bname.empty() ? "" : bname + " · ") + trf("страница %d из %d", pr.p + 1, pr.n);
			G.text(tr("ПРОДОЛЖИТЬ ЧТЕНИЕ"), tx, cy + 18, 12, t.accent);
			if (wide) {
				float titleW = std::min(maxW * 0.5f, G.textW(cs->title, 22));
				G.text(G.fit(cs->title, 22, maxW * 0.5f), tx, cy + 50, 22, t.text);
				float px = tx + titleW + 28, pw = maxW - titleW - 28;
				G.text(G.fit(where, 15, pw), px, cy + 34, 15, t.muted);
				bar(px, cy + 54, pw, 6, (pr.p + 1) / (float)std::max(1, pr.n), t);
				float bx = cx + cw - btnW - 18;
				G.fillRR(bx, cy + 18, btnW, 48, 24, t.accent);
				G.circle(bx + 24, cy + 42, 16, t.on);
				G.text("A", bx + 24, cy + 42, 15, t.accent, Align::Center);
				G.text(tr("Читать дальше"), bx + 50, cy + 42, 17, t.on);
			} else {
				G.text(G.fit(cs->title, 20, maxW), tx, cy + 42, 20, t.text);
				G.text(G.fit(where, 14, maxW), tx, cy + 66, 14, t.muted);
			}
		}
		std::string sortName = !query.empty() ? tr("поиск «") + G.fit(query, 15, W * 0.4f) + tr("» · B — сбросить") : sget("sort", "recent") == "recent" ? tr("сначала недавние") : tr("по названию");
		if (filtered() && query.empty()) sortName += std::string(" · ") + filterLabel(filterId());
		float lw = G.text(tr("Библиотека"), L.pad, L.gridY - 20, 20, t.text);
		G.text(std::to_string(items.size()) + " · " + sortName, L.pad + lw + 12, L.gridY - 19, 15, t.muted);
		G.clip(0, L.gridY - 6, W, L.viewH + 6);
		int first = (int)(scroll / L.tileH) * L.cols;
		int last = std::min((int)items.size(), first + ((int)std::ceil(L.viewH / L.tileH) + 1) * L.cols);
		for (int i = first; i < last; i++) drawTile(i, L);
		G.unclip();
	}
	footer(W, H, {{"A", tr("Открыть")}, {"−", tr("Меню")}, {"L / R", tr("Комиксы / Книги")}, {"Y", tr("Поворот экрана")}, {"+", tr("Выход")}});
}

void HomeView::drawTile(int i, const Layout& L) {
	const Theme& t = T();
	Series& s = *items[i];
	float x = L.pad + (i % L.cols) * (L.colW + L.gap);
	float y = std::round(L.gridY + (i / L.cols) * L.tileH - scroll);
	if (SDL_Texture* tex = coverTexture(s, (int)L.colW, (int)L.coverH)) G.image(tex, x, y, L.colW, L.coverH);
	else placeholderCover(x, y, L.colW, L.coverH, s.title);
	if (i == sel) G.strokeRR(x - 4, y - 4, L.colW + 8, L.coverH + 8, 11, t.accent, 3);
	const Stats& st = stats[s.path];
	int total = totalFor(s);
	if (st.started && total > 0) {
		float frac = (float)st.done / total;
		if (total == 1 && st.hasLast) frac = st.last.d ? 1.f : (st.last.p + 1) / (float)std::max(1, st.last.n);
		if (frac >= 1) {
			float bw = G.textW(tr("прочитано"), 12) + 16;
			G.fillRR(x + L.colW - bw - 6, y + 6, bw, 22, 11, hex("#0b0c0f"));
			G.text(tr("прочитано"), x + L.colW - 6 - bw / 2, y + 17, 12, hex("#7fd69a"), Align::Center);
		} else if (frac > 0) {
			G.fillRect(x, y + L.coverH - 5, L.colW, 5, rgba(0, 0, 0, 140));
			G.fillRect(x, y + L.coverH - 5, L.colW * frac, 5, t.accent);
		}
	}
	if (isFav(s.path)) {
		// a small star in the corner of the cover
		float cx = x + 18, cy = y + 18;
		G.circle(cx, cy, 14, hex("#0b0c0f"));
		std::vector<SDL_FPoint> pts;
		for (int k = 0; k < 10; k++) {
			float a = -1.5708f + k * 0.6283f, r = k % 2 ? 4.2f : 9.5f;
			pts.push_back({cx + std::cos(a) * r, cy + std::sin(a) * r});
		}
		G.fan(pts, cx, cy, hex("#ffc94a"));
	}
	auto tg = tagsOf(s.path);
	if (!tg.empty()) {
		float tw = G.textW(s.title, 14);
		std::string tags;
		for (auto& g : tg) tags += (tags.empty() ? "" : ", ") + g;
		G.text(G.fit(s.title, 14, L.colW), x, y + L.coverH + 18, 14, t.text);
		if (tw < L.colW - 30) G.text(G.fit(" · " + tags, 12, L.colW - tw), x + tw, y + L.coverH + 18, 12, t.muted);
		return;
	}
	G.text(G.fit(s.title, 14, L.colW), x, y + L.coverH + 18, 14, t.text);
}

void HomeView::open(SeriesPtr s, const std::string& book) { openSeries(s, book); }

void openSeries(SeriesPtr s, const std::string& book) {
	scanSeries(*s);
	Loc first = firstBook(*s);
	if (!first.ok()) {
		app::toast(tr("В этой папке нет комиксов"));
		return;
	}
	Loc l = book.empty() ? Loc{} : locate(*s, book);
	if (l.ok()) app::push(new ReaderView(s, l));
	else if (s->groups.size() == 1 && s->groups[0].books.size() == 1) app::push(new ReaderView(s, first));
	else app::push(new SeriesView(s));
}

void readSeries(SeriesPtr s) {
	Loc l = resumeLoc(*s);
	if (!l.ok()) return app::toast(tr("В этой папке нет комиксов"));
	app::push(new ReaderView(s, l));
}

MenuView::Item skinMenuItem(View* below) {
	return {std::string(tr("Оформление: ")) + tr(skinName(skinId())) + " ›", [below] {
		        std::vector<MenuView::Item> sm;
		        for (int i = 0; i < SKIN_COUNT; i++)
			        sm.push_back({(i == skinId() ? "•  " : "    ") + std::string(tr(skinName(i))), [i] {
				                      setSkin(i);
				                      if (i != SKIN_CLASSIC && app::rot() != 0) app::toast(tr("Оформление видно в горизонтальном положении"), 2600);
			                      }});
		        app::push(new MenuView(below, tr("Оформление"), sm));
	        }};
}

void HomeView::key(Key k) {
	Layout L = layout(app::width(), app::height());
	int n = (int)items.size();
	if (k == Key::L || k == Key::R) return switchTab(k == Key::L ? 0 : 2);
	SkinUi* u = skin();
	if (k == Key::Minus) {
		if (u) {
			sel = -1;
			if (const LibEntry* e = u->current()) selectPath(e->path);
		}
		return menu();
	}
	if (k == Key::X) return app::push(new SettingsView());
	if (k == Key::B && !query.empty()) {
		query.clear();
		std::string cur = sel >= 0 && sel < n ? items[sel]->path : "";
		refresh();
		std::string b;
		Progress pr;
		sel = contSeries(b, pr) ? -1 : 0;
		if (!cur.empty()) selectPath(cur);
		scroll = 0;
		return ensureVisible(layout(app::width(), app::height()));
	}
	if (u) {
		u->key(k);
		return;
	}
	if (!n) return;
	std::string book;
	Progress pr;
	SeriesPtr cs = contSeries(book, pr);
	if (sel == -1) {
		if (k == Key::A && cs) return open(cs, book);
		if (k == Key::Down) sel = 0;
	} else {
		if (k == Key::Left) sel = std::max(0, sel - 1);
		else if (k == Key::Right) sel = std::min(n - 1, sel + 1);
		else if (k == Key::Up) sel = sel - L.cols >= 0 ? sel - L.cols : cs ? -1 : sel;
		else if (k == Key::Down) sel = std::min(n - 1, sel + L.cols);
		else if (k == Key::A) return open(items[sel]);
	}
	ensureVisible(L);
}

void HomeView::tap(float x, float y) {
	if (SkinUi* u = skin()) return u->tap(x, y);
	float W = app::width(), H = app::height();
	Layout L = layout(W, H);
	if (y < HEADER_H) {
		int tab = libraryTabAt(x, y, W);
		if (tab == 0 || tab == 2) return switchTab(tab);
		if (x > W - 220) app::push(new SettingsView());
		return;
	}
	if (y > H - FOOTER_H) return;
	std::string book;
	Progress pr;
	if (SeriesPtr cs = contSeries(book, pr))
		if (y >= L.contY && y <= L.contY + CONT_H) {
			sel = -1;
			return open(cs, book);
		}
	if (y < L.gridY) return;
	int row = (int)((y - L.gridY + scroll) / L.tileH);
	int col = (int)std::floor((x - L.pad + L.gap / 2) / (L.colW + L.gap));
	if (col < 0 || col >= L.cols) return;
	int i = row * L.cols + col;
	if (i >= 0 && i < (int)items.size()) {
		sel = i;
		open(items[i]);
	}
}

void HomeView::drag(float dx, float dy, float x, float y) {
	if (SkinUi* u = skin()) return u->drag(dx, dy, x, y);
	scroll -= dy;
	clampScroll(layout(app::width(), app::height()));
}

void HomeView::selectPath(const std::string& path) {
	for (size_t i = 0; i < items.size(); i++)
		if (items[i]->path == path) sel = (int)i;
	sel = std::min(sel, (int)items.size() - 1);
	std::string b;
	Progress pr;
	if (sel < 0 && !contSeries(b, pr)) sel = 0;
}

void HomeView::search() {
	std::string v;
	if (!keyboardInput(query, tr("Найти"), tr("Часть названия серии"), 40, v)) return;
	query = v;
	while (!query.empty() && query.back() == ' ') query.pop_back();
	while (!query.empty() && query[0] == ' ') query.erase(0, 1);
	refresh();
	sel = 0;
	scroll = 0;
	if (!query.empty() && items.empty()) app::toast(tr("Ничего не найдено"));
}

void HomeView::rename(SeriesPtr s) {
	std::string v;
	if (!keyboardInput(s->title, tr("Готово"), tr("Название в библиотеке (файлы не меняются)"), 60, v)) return;
	while (!v.empty() && v.back() == ' ') v.pop_back();
	while (!v.empty() && v[0] == ' ') v.erase(0, 1);
	if (v.empty() || v == s->title) return;
	S["names"][s->path] = v;
	s->title = v;
	saveState();
	refresh();
	selectPath(s->path);
	ensureVisible(layout(app::width(), app::height()));
	app::toast(tr("Переименовано"));
}

void HomeView::askDelete(SeriesPtr s) {
	std::vector<std::string> lines = {s->title, s->single ? tr("Файл удаляется насовсем") : tr("Папка удаляется целиком, со всеми главами")};
	app::push(new ConfirmView(this, tr("Удалить с карты памяти?"), lines, tr("Удалить"), [this, s] {
		logLine("delete series: " + s->path);
		bool ok = removeTree(s->path) || !pathExists(s->path);
		if (!ok) {
			app::showError(tr("Не удалось удалить: ") + s->title);
			return;
		}
		forgetTree(s->path);
		if (S.contains("fav") && S["fav"].is_object()) S["fav"].erase(s->path);
		if (S.contains("tags") && S["tags"].is_object()) S["tags"].erase(s->path);
		{
			json& sr = S["series"];
			if (sr.is_object()) sr.erase(s->path);
		}
		dropCover(s->path);
		all.erase(std::remove(all.begin(), all.end(), s), all.end());
		refresh();
		sel = std::min(sel, (int)items.size() - 1);
		std::string b;
		Progress pr;
		if (sel < 0 && !contSeries(b, pr)) sel = 0;
		clampScroll(layout(app::width(), app::height()));
		saveState();
		logLine("delete: done");
		app::toast(tr("Удалено"));
	}));
}

void HomeView::menu() {
	SeriesPtr s = sel >= 0 && sel < (int)items.size() ? items[sel] : nullptr;
	std::vector<MenuView::Item> m;
	m.push_back({tr("Поиск по названию…"), [this] { search(); }});
	if (!query.empty())
		m.push_back({tr("Сбросить поиск"), [this] {
			             query.clear();
			             refresh();
			             sel = 0;
			             scroll = 0;
		             }});
	m.push_back({sget("sort", "recent") == "recent" ? tr("Сортировать по названию") : tr("Сортировать: сначала недавние"), [this, s] {
		             S["sort"] = sget("sort", "recent") == "recent" ? "name" : "recent";
		             saveState();
		             refresh();
		             if (s) selectPath(s->path);
		             ensureVisible(layout(app::width(), app::height()));
	             }});
	m.push_back({std::string(tr("Показывать: ")) + filterLabel(filterId()) + " ›", [this, s] {
		             // the choice of what to show: states, favourites and every tag
		             std::vector<std::string> ids = {"all", "new", "reading", "done", "fav"};
		             for (auto& t : allTags()) ids.push_back("tag:" + t);
		             std::vector<MenuView::Item> fm;
		             for (auto& id : ids)
			             fm.push_back({(id == filterId() ? "•  " : "    ") + filterLabel(id), [this, s, id] {
				                           S["filter"] = id;
				                           saveState();
				                           refresh();
				                           sel = 0;
				                           if (s) selectPath(s->path);
				                           scroll = 0;
				                           ensureVisible(layout(app::width(), app::height()));
			                           }});
		             app::push(new MenuView(this, tr("Показывать"), fm));
	             }});
	if (s && skin() && !s->single) m.insert(m.begin(), {tr("Все главы"), [s] { openSeries(s); }});
	m.push_back(skinMenuItem(this));
	m.push_back({tr("Статистика чтения"), [] { app::push(new StatsView()); }});
	m.push_back({tr("Проверить обновления"), [] { app::push(new UpdateView()); }});
	m.push_back({tr("Загрузка по Wi-Fi"), [] { app::push(new UploadView()); }});
	m.push_back({tr("Настройки"), [] { app::push(new SettingsView()); }});
	if (s) {
		bool fav = isFav(s->path);
		m.push_back({fav ? tr("Убрать из избранного") : tr("В избранное"), [this, s, fav] {
			             setFav(s->path, !fav);
			             refresh();
			             selectPath(s->path);
			             app::toast(tr(fav ? "Убрано из избранного" : "Добавлено в избранное"));
		             }});
		m.push_back({tr("Метки…"), [this, s] {
			             std::vector<MenuView::Item> tm;
			             auto mine = tagsOf(s->path);
			             for (auto& t : allTags()) {
				             bool on = std::find(mine.begin(), mine.end(), t) != mine.end();
				             tm.push_back({(on ? "•  " : "    ") + t, [this, s, t] {
					                           toggleTag(s->path, t);
					                           refresh();
					                           selectPath(s->path);
				                           }});
			             }
			             tm.push_back({tr("Новая метка…"), [this, s] {
				                           std::string name;
				                           if (keyboardInput("", tr("Добавить"), tr("Название метки"), 30, name) && !name.empty()) {
					                           auto mine2 = tagsOf(s->path);
					                           if (std::find(mine2.begin(), mine2.end(), name) == mine2.end()) toggleTag(s->path, name);
					                           refresh();
					                           selectPath(s->path);
				                           }
			                           }});
			             app::push(new MenuView(this, trf("Метки: %s", s->title.c_str()), tm));
		             }});
		m.push_back({tr("Переименовать…"), [this, s] { rename(s); }});
		m.push_back({tr("Отметить непрочитанным"), [this, s] {
			             forgetTree(s->path, false);
			             refresh();
			             selectPath(s->path);
			             app::toast(tr("Отмечено непрочитанным"));
		             }});
		m.push_back({tr("Удалить с карты памяти…"), [this, s] { askDelete(s); }});
	}
	app::push(new MenuView(this, s ? s->title : tr("Библиотека"), m));
}
