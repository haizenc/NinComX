#include "bookdoc.h"
#include "bookfont.h"
#include "i18n.h"
#include "image.h"
#include "platform.h"
#include "typeset.h"
#include "util.h"
#include "views.h"
#include "worker.h"
#include <algorithm>
#include <cmath>
#include <map>

static const char* BOOKS_DIR = "sdmc:/books";

// ---------- header with the two libraries ----------

static float tabX(float W, int i, float& w) {
	(void)W;
	static const char* names[] = {"Комиксы", "Книги"};
	float x = 32 + G.textW("NinComX", 24) + 40;
	for (int k = 0; k < i; k++) x += G.textW(tr(names[k]), 18) + 44;
	w = G.textW(tr(names[i]), 18) + 28;
	return x;
}

void libraryHeader(float W, int active) {
	const Theme& t = T();
	G.fillRect(0, 0, W, HEADER_H, t.bar);
	float x = 32;
	x += G.text("Nin", x, 32, 24, t.text);
	x += G.text("Com", x, 32, 24, t.accent);
	G.text("X", x, 32, 24, t.text);
	static const char* names[] = {"Комиксы", "Книги"};
	for (int i = 0; i < 2; i++) {
		float w;
		float tx = tabX(W, i, w);
		if (i == active) G.fillRR(tx, 14, w, 36, 18, t.ibg);
		G.text(tr(names[i]), tx + w / 2, 32, 18, i == active ? t.itx : t.muted, Align::Center);
	}
	float w1;
	float x1 = tabX(W, 1, w1);
	keyCap(active == 0 ? "R" : "L", x1 + w1 + 10, 32, t, 24);
	const char* st = tr("Настройки");
	float sw = G.textW(st, 15);
	float kx = W - 32 - sw - 8 - 26;
	keyCap("X", kx, HEADER_H / 2, t);
	G.text(st, kx + 34, HEADER_H / 2, 15, t.muted);
}

int libraryTabAt(float x, float y, float W) {
	if (y > HEADER_H) return -1;
	for (int i = 0; i < 2; i++) {
		float w;
		float tx = tabX(W, i, w);
		if (x >= tx - 6 && x <= tx + w + 6) return i;
	}
	return -1;
}

// ---------- covers and titles of books ----------

namespace {
constexpr int CW = 240, CH = 336;
struct CoverEntry {
	enum State { Loading, Ready, None } state = Loading;
	std::shared_ptr<Img> img;
	SDL_Texture* tex = nullptr;
	int tw = 0, th = 0;
};
std::map<std::string, CoverEntry> bookCovers;
BooksView* gBooks = nullptr;

std::string coverFile(const std::string& path) { return std::string(DATA) + "/thumbs/b" + jsHash(path) + ".jpg"; }

json& meta() {
	if (!S["bookmeta"].is_object()) S["bookmeta"] = json::object();
	return S["bookmeta"];
}

json* progressOf(const std::string& path) {
	if (!S.contains("books") || !S["books"].is_object() || !S["books"].contains(path)) return nullptr;
	json& j = S["books"][path];
	return j.is_object() ? &j : nullptr;
}

void dropBookCover(const std::string& path) {
	auto it = bookCovers.find(path);
	if (it != bookCovers.end()) {
		if (it->second.tex) SDL_DestroyTexture(it->second.tex);
		bookCovers.erase(it);
	}
	remove(sdPath(coverFile(path)).c_str());
}

SDL_Texture* bookCover(const std::string& path, int w, int h) {
	auto it = bookCovers.find(path);
	if (it == bookCovers.end()) {
		bookCovers[path] = CoverEntry();
		bool needMeta = !meta().contains(path);
		W.post([path, needMeta] {
			auto img = std::make_shared<Img>();
			std::vector<uint8_t> bytes;
			std::string err;
			BookMeta m;
			bool haveMeta = false;
			if (readAll(coverFile(path), bytes) && !bytes.empty() && decodeImage(bytes.data(), bytes.size(), *img, err)) {
				if (needMeta) haveMeta = loadBookMeta(path, m, false);
			} else {
				img.reset();
				haveMeta = loadBookMeta(path, m, true);
				Img full;
				if (haveMeta && !m.cover.empty() && decodeImage(m.cover.data(), m.cover.size(), full, err)) {
					img = std::make_shared<Img>();
					coverFit(full, CW, CH, *img);
					std::vector<uint8_t> jpg;
					if (encodeJpeg(*img, 85, jpg)) writeAll(coverFile(path), jpg.data(), jpg.size());
				}
			}
			std::string title = m.title, author = m.author;
			W.toMain([path, img, haveMeta, title, author] {
				auto it = bookCovers.find(path);
				if (it == bookCovers.end()) return;
				it->second.img = img;
				it->second.state = img ? CoverEntry::Ready : CoverEntry::None;
				if (haveMeta) {
					meta()[path] = {{"t", title}, {"a", author}};
					saveState();
					if (gBooks) gBooks->enter();
				}
				app::invalidate();
			});
		});
		return nullptr;
	}
	CoverEntry& e = it->second;
	if (e.state != CoverEntry::Ready) return nullptr;
	if (!e.tex || e.tw != w || e.th != h) {
		if (e.tex) SDL_DestroyTexture(e.tex);
		Img fitted;
		coverFit(*e.img, w, h, fitted);
		e.tex = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, fitted.w, fitted.h);
		if (e.tex) SDL_UpdateTexture(e.tex, nullptr, fitted.px.data(), fitted.w * 4);
		e.tw = w;
		e.th = h;
	}
	return e.tex;
}

/** A cover for a book without a picture: title and author on a coloured board. */
void bookPlaceholder(float x, float y, float w, float h, const std::string& title, const std::string& author) {
	uint32_t hs = 0;
	for (unsigned char c : title) hs = hs * 31 + c;
	static const char* cols[] = {"#5b3a29", "#2f4858", "#33658a", "#55433b", "#3d5a40", "#6b3e4f", "#4a4e69", "#7a5c3c"};
	Color bg = hex(cols[hs % 8]);
	G.fillRR(x, y, w, h, 6, bg);
	G.fillRect(x + 6, y, 3, h, rgba(255, 255, 255, 40));
	G.strokeRR(x + w * 0.1f, y + h * 0.08f, w * 0.8f, h * 0.84f, 4, rgba(255, 255, 255, 60), 1.5f);
	// title in up to four lines
	int px = std::max(11, (int)(w / 9));
	std::vector<std::string> lines;
	std::string line, word;
	auto flushWord = [&]() {
		if (word.empty()) return;
		std::string tryl = line.empty() ? word : line + " " + word;
		if (G.textW(tryl, px) > w * 0.72f && !line.empty()) {
			lines.push_back(line);
			line = word;
		} else line = tryl;
		word.clear();
	};
	for (char c : title) {
		if (c == ' ') flushWord();
		else word += c;
	}
	flushWord();
	if (!line.empty()) lines.push_back(line);
	if (lines.size() > 4) {
		lines.resize(4);
		lines[3] = G.fit(lines[3] + "…", px, w * 0.72f);
	}
	float ty = y + h * 0.3f;
	for (auto& l : lines) {
		G.text(G.fit(l, px, w * 0.76f), x + w / 2, ty, px, rgba(245, 238, 225), Align::Center);
		ty += px * 1.25f;
	}
	if (!author.empty()) G.text(G.fit(author, std::max(10, px - 3), w * 0.76f), x + w / 2, y + h * 0.82f, std::max(10, px - 3), rgba(245, 238, 225, 190), Align::Center);
}

void listBooks(const std::string& dir, int depth, std::vector<std::string>& out) {
	for (auto& n : listNames(dir)) {
		if (n.empty() || n[0] == '.') continue;
		std::string p = dir + "/" + n;
		if (isBookFile(n)) out.push_back(p);
		else if (depth < 3 && kindOf(n) == Kind::Dir) listBooks(p, depth + 1, out);
	}
}
} // namespace

// ---------- book library ----------

static constexpr float CONT_H = 84;

BooksView::BooksView() {
	gBooks = this;
	S["tab"] = "books";
	saveState();
	reload();
}

BooksView::~BooksView() {
	if (gBooks == this) gBooks = nullptr;
}

void BooksView::reload() {
	libraryDirty = false;
	mkdirs(BOOKS_DIR);
	std::vector<std::string> paths;
	listBooks(BOOKS_DIR, 0, paths);
	all.clear();
	for (auto& p : paths) {
		BookItem b;
		b.path = p;
		all.push_back(b);
	}
	refresh();
	sel = contIndex() >= 0 ? -1 : 0;
}

void BooksView::refresh() {
	for (auto& b : all) {
		std::string fallback = stripExt(baseName(b.path));
		if (fallback.size() > 4 && lowerAscii(fallback.substr(fallback.size() - 4)) == ".fb2") fallback.resize(fallback.size() - 4);
		b.title = fallback;
		b.author.clear();
		json& m = meta();
		if (m.contains(b.path) && m[b.path].is_object()) {
			std::string t = m[b.path].value("t", "");
			if (!t.empty()) b.title = t;
			b.author = m[b.path].value("a", "");
		}
		if (S.contains("names") && S["names"].is_object() && S["names"].contains(b.path) && S["names"][b.path].is_string() && b.author.empty())
			b.title = S["names"][b.path].get<std::string>();
		b.t = 0;
		b.pct = 0;
		b.done = false;
		if (json* pr = progressOf(b.path)) {
			b.t = pr->value("t", 0.0);
			b.pct = pr->value("p", 0.0);
			b.done = b.pct >= 0.995;
		}
	}
	items.clear();
	std::string q = lowerUtf8(query);
	for (auto& b : all)
		if (q.empty() || lowerUtf8(b.title + " " + b.author).find(q) != std::string::npos) items.push_back(b);
	bool recent = sget("sort", "recent") == "recent";
	std::stable_sort(items.begin(), items.end(), [&](const BookItem& a, const BookItem& b) {
		if (recent && a.t != b.t) return a.t > b.t;
		return natLess(a.title, b.title);
	});
}

void BooksView::enter() {
	gBooks = this;
	std::string cur = sel >= 0 && sel < (int)items.size() ? items[sel].path : "";
	if (libraryDirty) reload();
	else refresh();
	if (!cur.empty()) selectPath(cur);
	if (sel == -1 && contIndex() < 0) sel = 0;
	sel = std::min(sel, (int)items.size() - 1);
}

void BooksView::update() {}

void BooksView::selectPath(const std::string& p) {
	for (size_t i = 0; i < items.size(); i++)
		if (items[i].path == p) sel = (int)i;
}

int BooksView::contIndex() {
	if (!query.empty()) return -1;
	std::string last = sget("lastBook", "");
	if (last.empty()) return -1;
	for (size_t i = 0; i < all.size(); i++)
		if (all[i].path == last && progressOf(last)) return (int)i;
	return -1;
}

BooksView::Layout BooksView::layout(float W, float H) {
	Layout L;
	bool wide = W >= 1000;
	L.pad = wide ? 32 : 24;
	L.cols = wide ? 8 : 4;
	L.gap = wide ? 20 : 16;
	L.colW = std::floor((W - L.pad * 2 - (L.cols - 1) * L.gap) / L.cols);
	L.coverH = std::round(L.colW * 1.45f);
	L.tileH = L.coverH + 6 + 20 + 16 + 12;
	L.contY = HEADER_H + 20;
	L.gridY = L.contY + (contIndex() >= 0 ? CONT_H + 18 : 0) + 36;
	L.viewH = H - FOOTER_H - L.gridY;
	return L;
}

void BooksView::clampScroll(const Layout& L) {
	int rows = ((int)items.size() + L.cols - 1) / L.cols;
	scroll = std::clamp(scroll, 0.f, std::max(0.f, rows * L.tileH - L.viewH));
}

void BooksView::ensureVisible(const Layout& L) {
	if (sel < 0) {
		scroll = 0;
		return;
	}
	float top = (sel / L.cols) * L.tileH;
	if (top < scroll) scroll = top;
	if (top + L.tileH > scroll + L.viewH) scroll = top + L.tileH - L.viewH;
	clampScroll(L);
}

void BooksView::draw(float W, float H) {
	const Theme& t = T();
	Layout L = layout(W, H);
	libraryHeader(W, 1);
	if (items.empty() && !query.empty()) {
		G.text(tr("Ничего не найдено: «") + G.fit(query, 26, W - 320) + "»", W / 2, H / 2 - 20, 26, t.text, Align::Center);
		G.text(tr("B — показать всю библиотеку"), W / 2, H / 2 + 24, 18, t.muted, Align::Center);
	} else if (items.empty()) {
		G.text(tr("Книг пока нет"), W / 2, H / 2 - 60, 30, t.text, Align::Center);
		G.text(tr("Скопируйте книги на карту памяти в папку"), W / 2, H / 2 - 8, 20, t.muted, Align::Center);
		G.text("sdmc:/books", W / 2, H / 2 + 28, 20, t.accent, Align::Center);
		G.text(tr("Подходят EPUB, FB2, FB2.ZIP и TXT"), W / 2, H / 2 + 70, 18, t.muted, Align::Center);
		G.text(tr("или загрузите по Wi-Fi: «−» → Загрузка по Wi-Fi"), W / 2, H / 2 + 102, 18, t.muted, Align::Center);
	} else {
		clampScroll(L);
		int ci = contIndex();
		if (ci >= 0) {
			const BookItem& b = all[ci];
			float cx = L.pad, cy = L.contY, cw = W - L.pad * 2;
			G.fillRR(cx, cy, cw, CONT_H, 14, t.card);
			if (sel == -1) G.strokeRR(cx - 4, cy - 4, cw + 8, CONT_H + 8, 17, t.accent, 3);
			if (SDL_Texture* tex = bookCover(b.path, 44, 62)) G.image(tex, cx + 12, cy + 11, 44, 62);
			else bookPlaceholder(cx + 12, cy + 11, 44, 62, b.title, "");
			bool wide = W >= 1000;
			float btnW = wide ? G.textW(tr("Читать дальше"), 17) + 70 : 0;
			float tx = cx + 74, maxW = cw - 74 - btnW - 24;
			std::string where = (b.author.empty() ? "" : b.author + " · ") + std::to_string((int)std::lround(b.pct * 100)) + "%";
			G.text(tr("ПРОДОЛЖИТЬ ЧТЕНИЕ"), tx, cy + 18, 12, t.accent);
			if (wide) {
				float titleW = std::min(maxW * 0.5f, G.textW(b.title, 22));
				G.text(G.fit(b.title, 22, maxW * 0.5f), tx, cy + 50, 22, t.text);
				float px = tx + titleW + 28, pw = maxW - titleW - 28;
				G.text(G.fit(where, 15, pw), px, cy + 34, 15, t.muted);
				bar(px, cy + 54, pw, 6, (float)b.pct, t);
				float bx = cx + cw - btnW - 18;
				G.fillRR(bx, cy + 18, btnW, 48, 24, t.accent);
				G.circle(bx + 24, cy + 42, 16, t.on);
				G.text("A", bx + 24, cy + 42, 15, t.accent, Align::Center);
				G.text(tr("Читать дальше"), bx + 50, cy + 42, 17, t.on);
			} else {
				G.text(G.fit(b.title, 20, maxW), tx, cy + 42, 20, t.text);
				G.text(G.fit(where, 14, maxW), tx, cy + 66, 14, t.muted);
			}
		}
		std::string sortName = !query.empty() ? tr("поиск «") + G.fit(query, 15, W * 0.4f) + tr("» · B — сбросить")
		                                      : sget("sort", "recent") == "recent" ? tr("сначала недавние") : tr("по названию");
		float lw = G.text(tr("Книги"), L.pad, L.gridY - 20, 20, t.text);
		G.text(std::to_string(items.size()) + " · " + sortName, L.pad + lw + 12, L.gridY - 19, 15, t.muted);
		G.clip(0, L.gridY - 6, W, L.viewH + 6);
		int first = (int)(scroll / L.tileH) * L.cols;
		int last = std::min((int)items.size(), first + ((int)std::ceil(L.viewH / L.tileH) + 1) * L.cols);
		for (int i = first; i < last; i++) drawTile(i, L);
		G.unclip();
	}
	footer(W, H, {{"A", tr("Открыть")}, {"−", tr("Меню")}, {"L / R", tr("Комиксы / Книги")}, {"Y", tr("Поворот экрана")}, {"+", tr("Выход")}});
}

void BooksView::drawTile(int i, const Layout& L) {
	const Theme& t = T();
	const BookItem& b = items[i];
	float x = L.pad + (i % L.cols) * (L.colW + L.gap);
	float y = std::round(L.gridY + (i / L.cols) * L.tileH - scroll);
	if (SDL_Texture* tex = bookCover(b.path, (int)L.colW, (int)L.coverH)) G.image(tex, x, y, L.colW, L.coverH);
	else bookPlaceholder(x, y, L.colW, L.coverH, b.title, b.author);
	if (i == sel) G.strokeRR(x - 4, y - 4, L.colW + 8, L.coverH + 8, 11, t.accent, 3);
	if (b.done) {
		float bw = G.textW(tr("прочитано"), 12) + 16;
		G.fillRR(x + L.colW - bw - 6, y + 6, bw, 22, 11, hex("#0b0c0f"));
		G.text(tr("прочитано"), x + L.colW - 6 - bw / 2, y + 17, 12, hex("#7fd69a"), Align::Center);
	} else if (b.pct > 0.001) {
		G.fillRect(x, y + L.coverH - 5, L.colW, 5, rgba(0, 0, 0, 140));
		G.fillRect(x, y + L.coverH - 5, (float)(L.colW * b.pct), 5, t.accent);
	}
	G.text(G.fit(b.title, 14, L.colW), x, y + L.coverH + 18, 14, t.text);
	if (!b.author.empty()) G.text(G.fit(b.author, 12, L.colW), x, y + L.coverH + 36, 12, t.muted);
}

void BooksView::open(const BookItem& b) { app::push(new BookReaderView(b.path)); }

void BooksView::key(Key k) {
	Layout L = layout(app::width(), app::height());
	int n = (int)items.size();
	if (k == Key::L || k == Key::R) {
		S["tab"] = "comics";
		saveState();
		gBooks = nullptr;
		return app::replaceTop(new HomeView());
	}
	if (k == Key::Minus) return menu();
	if (k == Key::X) return app::push(new SettingsView(SettingsView::CAT_BOOKS));
	if (k == Key::B && !query.empty()) {
		query.clear();
		refresh();
		sel = contIndex() >= 0 ? -1 : 0;
		scroll = 0;
		return;
	}
	if (!n) return;
	int ci = contIndex();
	if (sel == -1) {
		if (k == Key::A && ci >= 0) return open(all[ci]);
		if (k == Key::Down) sel = 0;
	} else {
		if (k == Key::Left) sel = std::max(0, sel - 1);
		else if (k == Key::Right) sel = std::min(n - 1, sel + 1);
		else if (k == Key::Up) sel = sel - L.cols >= 0 ? sel - L.cols : ci >= 0 ? -1 : sel;
		else if (k == Key::Down) sel = std::min(n - 1, sel + L.cols);
		else if (k == Key::A) return open(items[sel]);
	}
	ensureVisible(L);
}

void BooksView::tap(float x, float y) {
	float W = app::width(), H = app::height();
	Layout L = layout(W, H);
	if (y < HEADER_H) {
		int tab = libraryTabAt(x, y, W);
		if (tab == 0) return key(Key::L);
		if (x > W - 220) app::push(new SettingsView(SettingsView::CAT_BOOKS));
		return;
	}
	if (y > H - FOOTER_H) return;
	int ci = contIndex();
	if (ci >= 0 && y >= L.contY && y <= L.contY + CONT_H) {
		sel = -1;
		return open(all[ci]);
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

void BooksView::drag(float, float dy, float, float) {
	scroll -= dy;
	clampScroll(layout(app::width(), app::height()));
}

void BooksView::askDelete(BookItem b) {
	app::push(new ConfirmView(this, tr("Удалить с карты памяти?"), {b.title, tr("Файл удаляется насовсем")}, tr("Удалить"), [this, b] {
		logLine("delete book: " + b.path);
		if (!removeTree(b.path) && pathExists(b.path)) return app::showError(tr("Не удалось удалить: ") + b.title);
		if (S.contains("books") && S["books"].is_object()) S["books"].erase(b.path);
		meta().erase(b.path);
		dropBookCover(b.path);
		all.erase(std::remove_if(all.begin(), all.end(), [&](const BookItem& x) { return x.path == b.path; }), all.end());
		refresh();
		sel = std::min(sel, (int)items.size() - 1);
		if (sel < 0 && contIndex() < 0) sel = 0;
		saveState();
		app::toast(tr("Удалено"));
	}));
}

void BooksView::menu() {
	BookItem* b = sel >= 0 && sel < (int)items.size() ? &items[sel] : nullptr;
	BookItem copy = b ? *b : BookItem();
	std::vector<MenuView::Item> m;
	m.push_back({tr("Поиск по названию…"), [this] {
		             std::string v;
		             if (!keyboardInput(query, tr("Найти"), tr("Название или автор"), 40, v)) return;
		             query = v;
		             refresh();
		             sel = 0;
		             scroll = 0;
		             if (!query.empty() && items.empty()) app::toast(tr("Ничего не найдено"));
	             }});
	m.push_back({sget("sort", "recent") == "recent" ? tr("Сортировать по названию") : tr("Сортировать: сначала недавние"), [this] {
		             S["sort"] = sget("sort", "recent") == "recent" ? "name" : "recent";
		             saveState();
		             refresh();
	             }});
	m.push_back({tr("Статистика чтения"), [] { app::push(new StatsView()); }});
	m.push_back({tr("Загрузка по Wi-Fi"), [] { app::push(new UploadView()); }});
	m.push_back({tr("Настройки"), [] { app::push(new SettingsView(SettingsView::CAT_BOOKS)); }});
	if (b) {
		m.push_back({tr("Отметить непрочитанным"), [this, copy] {
			             if (S.contains("books") && S["books"].is_object()) S["books"].erase(copy.path);
			             saveState();
			             refresh();
			             app::toast(tr("Отмечено непрочитанным"));
		             }});
		m.push_back({tr("Удалить с карты памяти…"), [this, copy] { askDelete(copy); }});
	}
	app::push(new MenuView(this, b ? b->title : tr("Книги"), m));
}

// ---------- reading ----------

namespace {
/** Title of the table of contents entry that covers a place in the book. */
std::string sectionTitle(const BookDoc& d, int c, int block) {
	const TocItem* best = nullptr;
	for (auto& t : d.toc) {
		if (t.chapter < c || (t.chapter == c && t.block <= block)) {
			if (!best || t.chapter > best->chapter || (t.chapter == best->chapter && t.block >= best->block)) best = &t;
		}
	}
	if (best) return best->title;
	if (c >= 0 && c < (int)d.chapters.size() && !d.chapters[c].title.empty()) return d.chapters[c].title;
	return d.title;
}

struct BookTheme {
	Color bg, text, muted, link;
};
BookTheme bookTheme() {
	std::string t = sget("bk_theme", "paper");
	if (t == "sepia") return {hex("#f1e4c8"), hex("#3a2e22"), hex("#8f7b60"), hex("#9c4a1a")};
	if (t == "gray") return {hex("#2b2d31"), hex("#d8d5ce"), hex("#8b8f97"), hex("#7cc7d6")};
	if (t == "night") return {hex("#0d0d0e"), hex("#a9a59d"), hex("#5e5b56"), hex("#d48a6a")};
	return {hex("#f7f3ea"), hex("#1f1d1a"), hex("#8a8378"), hex("#b83f28")};
}

TypeSettings bookSettings(float W, float H) {
	TypeSettings ts;
	ts.px = std::clamp(iget("bk_px", 26), 16, 48);
	ts.line = (float)std::clamp(dget("bk_line", 1.45), 1.1, 2.0);
	ts.W = (int)W;
	ts.H = (int)H;
	int m = std::clamp(iget("bk_margin", 1), 0, 2);
	ts.mx = (int)std::lround(std::min(W, 900.f) * (m == 0 ? 0.035f : m == 1 ? 0.065f : 0.1f) + std::max(0.f, W - 900) * 0.18f);
	ts.my = std::max(52, (int)(ts.px * 2.0f));
	ts.serif = sget("bk_font", "serif") == "serif";
	ts.justify = bget("bk_justify", true);
	ts.hyphen = bget("bk_hyphen", true);
	ts.indent = sget("bk_para", "indent") == "indent";
	ts.paraGap = ts.indent ? 0 : 0.6f;
	return ts;
}

std::string tsKey(const TypeSettings& ts) {
	char b[160];
	snprintf(b, sizeof b, "%d/%.2f/%d/%d/%d/%d/%d%d%d%d/%.2f", ts.px, ts.line, ts.W, ts.H, ts.mx, ts.my, ts.serif, ts.justify, ts.hyphen, ts.indent, ts.paraGap);
	return b;
}

void wrapText(const std::string& s, int px, float maxW, std::vector<std::string>& out) {
	std::string line, word;
	auto flushWord = [&]() {
		if (word.empty()) return;
		std::string tl = line.empty() ? word : line + " " + word;
		if (G.textW(tl, px) > maxW && !line.empty()) {
			out.push_back(line);
			line = word;
		} else line = tl;
		word.clear();
	};
	for (char c : s) {
		if (c == ' ' || c == '\n') {
			flushWord();
			if (c == '\n') {
				out.push_back(line);
				line.clear();
			}
		} else word += c;
	}
	flushWord();
	if (!line.empty()) out.push_back(line);
}
} // namespace

BookReaderView::BookReaderView(const std::string& p) : path(p) {
	alive = std::make_shared<bool>(true);
	doc = std::make_shared<BookDoc>();
	S["lastBook"] = path;
	if (json* pr = progressOf(path)) {
		chapter = pr->value("c", 0);
		wantBlock = pr->value("b", 0);
		wantOffset = pr->value("o", 0);
	}
	auto d = doc;
	auto al = alive;
	double t0 = app::now();
	W.post(
	    [this, d, al, t0] {
		    std::string err;
		    bool ok = d->load(path, err);
		    W.toMain([this, d, al, ok, err, t0] {
			    if (!*al) return;
			    if (!ok) {
				    error = err.empty() ? tr("Не удалось открыть книгу") : err;
				    app::invalidate();
				    return;
			    }
			    logLine("book loaded in " + std::to_string((int)(app::now() - t0)) + "ms: " + path + " (" + std::to_string(d->chapters.size()) + " chapters)");
			    ready = true;
			    chapter = std::clamp(chapter, 0, (int)d->chapters.size() - 1);
			    meta()[path] = {{"t", d->title}, {"a", d->author}};
			    startPagination(chapter);
			    app::invalidate();
		    });
	    },
	    true);
	lastTurn = nowMs();
}

BookReaderView::~BookReaderView() {
	*alive = false;
	addStats(0, std::min(nowMs() - lastTurn, 120000.0));
	clearTextures();
	for (auto& [k, t] : imageTex)
		if (t) SDL_DestroyTexture(t);
}

std::string BookReaderView::currentKey() { return tsKey(bookSettings(app::width(), app::height())); }

void BookReaderView::clearTextures() {
	for (auto& [k, pt] : texCache)
		if (pt.tex) SDL_DestroyTexture(pt.tex);
	texCache.clear();
}

std::vector<Page>* BookReaderView::pagesOf(int c) {
	auto it = chapters.find(c);
	return it == chapters.end() ? nullptr : it->second.get();
}

void BookReaderView::startPagination(int c) {
	if (!ready || c < 0 || c >= (int)doc->chapters.size()) return;
	std::string key = currentKey();
	if (key != settingsKey) {
		// the layout changed: keep the place, drop every page
		if (auto* pg = pagesOf(chapter))
			if (page < (int)pg->size() && !chapters.empty()) {
				wantBlock = (*pg)[page].block;
				wantOffset = (*pg)[page].offset;
			}
		chapters.clear();
		paginating.clear();
		clearTextures();
		settingsKey = key;
	}
	if (chapters.count(c) || paginating.count(c)) return;
	paginating.insert(c);
	TypeSettings ts = bookSettings(app::width(), app::height());
	auto d = doc;
	auto al = alive;
	W.post(
	    [this, d, al, c, ts, key] {
		    auto pages = std::make_shared<std::vector<Page>>(paginate(*d, c, ts));
		    W.toMain([this, al, c, key, pages] {
			    if (!*al) return;
			    paginating.erase(c);
			    if (key != settingsKey) return;
			    chapters[c] = pages;
			    if (c == chapter) {
				    applyWanted();
				    // prepare the neighbours for smooth turning
				    startPagination(chapter + 1);
				    startPagination(chapter - 1);
			    }
			    app::invalidate();
		    });
	    },
	    c == chapter);
}

void BookReaderView::applyWanted() {
	auto* pg = pagesOf(chapter);
	if (!pg) return;
	if (wantEnd) page = (int)pg->size() - 1;
	else page = pageAt(*pg, wantBlock, wantOffset);
	wantEnd = false;
	page = std::clamp(page, 0, (int)pg->size() - 1);
	wantBlock = (*pg)[page].block;
	wantOffset = (*pg)[page].offset;
	savePos();
}

double BookReaderView::bookPct(int c, int p) {
	if (!ready || doc->totalChars <= 0) return 0;
	auto* pg = pagesOf(c);
	double within = pg && pg->size() > 1 ? (double)p / (pg->size() - 1) : 0;
	if (pg && p == (int)pg->size() - 1 && c == (int)doc->chapters.size() - 1) return 1;
	return doc->chapterStart(c) + within * doc->chapters[c].chars / doc->totalChars;
}

void BookReaderView::savePos() {
	auto* pg = pagesOf(chapter);
	if (!pg || page >= (int)pg->size()) return;
	if (!S["books"].is_object()) S["books"] = json::object();
	S["books"][path] = {{"c", chapter}, {"b", (*pg)[page].block}, {"o", (*pg)[page].offset}, {"p", bookPct(chapter, page)}, {"t", nowMs()}};
	S["lastBook"] = path;
	saveState();
}

bool BookReaderView::neighbour(int dir, int& c, int& p) {
	auto* pg = pagesOf(chapter);
	if (!pg) return false;
	if (page + dir >= 0 && page + dir < (int)pg->size()) {
		c = chapter;
		p = page + dir;
		return true;
	}
	int c2 = chapter + dir;
	auto* pg2 = pagesOf(c2);
	if (!pg2) return false;
	c = c2;
	p = dir > 0 ? 0 : (int)pg2->size() - 1;
	return true;
}

void BookReaderView::turn(int dir) {
	auto* pg = pagesOf(chapter);
	if (!ready || !pg) return;
	double now = nowMs();
	if (dir > 0) addStats(1, std::min(now - lastTurn, 120000.0));
	lastTurn = now;
	if (page + dir >= 0 && page + dir < (int)pg->size()) {
		page += dir;
		savePos();
	} else {
		int c2 = chapter + dir;
		if (c2 < 0) return app::toast(tr("Это начало книги"));
		if (c2 >= (int)doc->chapters.size()) return app::toast(tr("Конец книги"));
		chapter = c2;
		wantEnd = dir < 0;
		wantBlock = wantOffset = 0;
		if (pagesOf(chapter)) {
			applyWanted();
			startPagination(chapter + dir);
		} else startPagination(chapter);
	}
	labelUntil = app::now() + 1200;
	app::invalidate();
}

void BookReaderView::jump(int c, int block) {
	if (!ready) return;
	chapter = std::clamp(c, 0, (int)doc->chapters.size() - 1);
	wantBlock = block;
	wantOffset = 0;
	wantEnd = false;
	if (pagesOf(chapter)) applyWanted();
	else startPagination(chapter);
	app::invalidate();
}

void BookReaderView::goPct(double f) {
	if (!ready) return;
	f = std::clamp(f, 0.0, 1.0);
	int c = 0;
	for (int i = 0; i < (int)doc->chapters.size(); i++)
		if (doc->chapterStart(i) <= f + 1e-9) c = i;
	double cs = doc->chapterStart(c), ce = c + 1 < (int)doc->chapters.size() ? doc->chapterStart(c + 1) : 1.0;
	double within = ce > cs ? (f - cs) / (ce - cs) : 0;
	if (c != chapter) {
		chapter = c;
		auto* pg = pagesOf(c);
		if (pg) {
			page = std::clamp((int)std::lround(within * (pg->size() - 1)), 0, (int)pg->size() - 1);
			wantBlock = (*pg)[page].block;
			wantOffset = (*pg)[page].offset;
			savePos();
		} else {
			// find the block by characters
			const Chapter& ch = doc->chapters[c];
			long target = (long)(within * ch.chars), acc = 0;
			int b = 0;
			for (int i = 0; i < (int)ch.blocks.size(); i++) {
				if (acc >= target) break;
				acc += std::max(1, ch.blocks[i].chars);
				b = i;
			}
			wantBlock = b;
			wantOffset = 0;
			startPagination(c);
		}
	} else if (auto* pg = pagesOf(c)) {
		page = std::clamp((int)std::lround(within * (pg->size() - 1)), 0, (int)pg->size() - 1);
		savePos();
	}
	app::invalidate();
}

void BookReaderView::enter() {
	if (!ready) return;
	if (currentKey() != settingsKey) startPagination(chapter);
	clearTextures(); // theme or night mode may have changed
	app::invalidate();
}

void BookReaderView::update() {
	if (animOn) app::invalidate();
}

void BookReaderView::renderPage(const Page& pg, float pw, float ph) {
	BookTheme th = bookTheme();
	SDL_SetRenderDrawColor(G.r, th.bg.r, th.bg.g, th.bg.b, 255);
	SDL_RenderClear(G.r);
	for (auto& f : pg.frags) {
		if (f.kind == Frag::Text) BF.draw(f.text, f.x, f.y, f.face, f.px, f.dim ? th.link : th.text);
		else if (f.kind == Frag::Rule) G.fillRect(f.x, f.y, f.w, f.h, th.muted);
		else if (f.kind == Frag::Image) {
			const Block& b = doc->chapters[chapter].blocks[f.block];
			auto it = imageTex.find(b.image);
			if (it != imageTex.end() && it->second) G.image(it->second, f.x, f.y, f.w, f.h);
			else {
				G.fillRect(f.x, f.y, f.w, f.h, rgba(th.muted.r, th.muted.g, th.muted.b, 40));
				if (!imageLoading.count(b.image) && it == imageTex.end()) {
					imageLoading.insert(b.image);
					auto d = doc;
					auto al = alive;
					std::string ref = b.image;
					int tw = (int)f.w, thh = (int)f.h;
					W.post([this, d, al, ref, tw, thh] {
						std::vector<uint8_t> bytes;
						std::string err;
						auto img = std::make_shared<Img>();
						Img full;
						bool ok = d->image(ref, bytes) && decodeImage(bytes.data(), bytes.size(), full, err);
						if (ok) resampleArea(full, {0, 0, full.w, full.h}, std::max(1, tw), std::max(1, thh), *img);
						W.toMain([this, al, ref, ok, img] {
							if (!*al) return;
							imageLoading.erase(ref);
							SDL_Texture* t = nullptr;
							if (ok) {
								t = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, img->w, img->h);
								if (t) {
									SDL_UpdateTexture(t, nullptr, img->px.data(), img->w * 4);
									SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
								}
							}
							imageTex[ref] = t;
							clearTextures();
							app::invalidate();
						});
					});
				}
			}
		}
	}
	(void)pw;
	(void)ph;
}

SDL_Texture* BookReaderView::pageTexture(int c, int p, float W, float H) {
	auto* pg = pagesOf(c);
	if (!pg || p < 0 || p >= (int)pg->size()) return nullptr;
	long long key = (long long)c * 100000 + p;
	auto it = texCache.find(key);
	if (it != texCache.end() && it->second.tex && it->second.w == (int)W && it->second.h == (int)H) return it->second.tex;
	// keep a few pages around the current one
	while (texCache.size() >= 5) {
		auto far = texCache.begin();
		long long cur = (long long)chapter * 100000 + page;
		for (auto k = texCache.begin(); k != texCache.end(); ++k)
			if (std::llabs(k->first - cur) > std::llabs(far->first - cur)) far = k;
		if (far->second.tex) SDL_DestroyTexture(far->second.tex);
		texCache.erase(far);
	}
	SDL_Texture* tex = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, (int)W, (int)H);
	if (!tex) return nullptr;
	SDL_Texture* prev = SDL_GetRenderTarget(G.r);
	SDL_SetRenderTarget(G.r, tex);
	int saveChapter = chapter;
	chapter = c; // images are looked up in this chapter
	renderPage((*pg)[p], W, H);
	chapter = saveChapter;
	// header and footer of the page
	BookTheme th = bookTheme();
	TypeSettings ts = bookSettings(W, H);
	int sp = std::max(13, ts.px * 6 / 10);
	std::string ct = sectionTitle(*doc, c, (*pg)[p].block);
	G.text(G.fit(ct, sp, W - ts.mx * 2), W / 2, ts.my * 0.45f, sp, th.muted, Align::Center);
	std::string pn = std::to_string(p + 1) + " / " + std::to_string(pg->size());
	std::string pct = std::to_string((int)std::floor(bookPct(c, p) * 100)) + "%";
	G.text(pn, ts.mx, H - ts.my * 0.45f, sp, th.muted);
	G.text(pct, W - ts.mx, H - ts.my * 0.45f, sp, th.muted, Align::Right);
	SDL_SetRenderTarget(G.r, prev);
	texCache[key] = {tex, (int)W, (int)H, texGen};
	return tex;
}

void BookReaderView::drawPage(int c, int p, float x, float W, float H) {
	if (SDL_Texture* t = pageTexture(c, p, W, H)) G.image(t, x, 0, W, H);
	else {
		BookTheme th = bookTheme();
		G.fillRect(x, 0, W, H, th.bg);
		G.text(tr("Загрузка…"), x + W / 2, H / 2, 22, th.muted, Align::Center);
	}
}

void BookReaderView::finishAnim() {
	if (!animOn) return;
	animOn = false;
	swipeX = 0;
	if (anim.commit) turn(anim.commit);
}

void BookReaderView::draw(float W, float H) {
	BookTheme th = bookTheme();
	G.fillRect(0, 0, W, H, th.bg);
	if (!error.empty()) {
		G.text(tr("Не удалось открыть книгу"), W / 2, H / 2 - 24, 26, hex("#c0392b"), Align::Center);
		G.text(G.fit(error, 18, W - 60), W / 2, H / 2 + 16, 18, th.muted, Align::Center);
		G.text(tr("B — назад"), W / 2, H / 2 + 56, 16, th.muted, Align::Center);
		return;
	}
	if (!ready || !pagesOf(chapter)) {
		G.text(tr("Загрузка…"), W / 2, H / 2, 24, th.muted, Align::Center);
		if (ready && currentKey() != settingsKey) startPagination(chapter);
		return;
	}
	if (animOn) {
		double tt = std::clamp((app::now() - anim.start) / anim.dur, 0.0, 1.0);
		double e = 1 - (1 - tt) * (1 - tt);
		swipeX = (float)(anim.from + (anim.to - anim.from) * e);
		if (tt >= 1) {
			finishAnim();
			return draw(W, H);
		}
		app::animate(60);
	}
	if (swipeX != 0) {
		int dir = swipeX < 0 ? 1 : -1, nc, np;
		if (neighbour(dir, nc, np)) drawPage(nc, np, swipeX + (dir > 0 ? W : -W), W, H);
		else G.fillRect(swipeX + (dir > 0 ? W : -W), 0, W, H, th.bg);
		G.fillRect(swipeX < 0 ? swipeX + W - 1 : swipeX, 0, 2, H, rgba(0, 0, 0, 40));
	}
	drawPage(chapter, page, swipeX, W, H);
	// night mode, as in the comics reader
	if (bget("night", false)) {
		float w = std::clamp((float)dget("warmth", 0.5), 0.f, 1.f);
		SDL_SetRenderDrawBlendMode(G.r, SDL_BLENDMODE_MOD);
		SDL_SetRenderDrawColor(G.r, 255, (Uint8)(255 - 70 * w), (Uint8)(255 - 150 * w), 255);
		SDL_FRect rc{0, 0, W, H};
		SDL_RenderFillRectF(G.r, &rc);
		G.fillRect(0, 0, W, H, rgba(0, 0, 0, 51));
	}
	if (hud) drawHud(W, H);
}

static constexpr float BQ_H = 64;

void BookReaderView::drawHud(float W, float H) {
	const Theme& t = RT();
	// top bar
	G.fillRect(0, 0, W, 76, rgba(11, 12, 15, 235));
	G.circle(42, 38, 22, t.raised);
	G.line(47, 28, 37, 38, 2.5f, t.text);
	G.line(37, 38, 47, 48, 2.5f, t.text);
	std::string clock = clockText();
	int bat = batteryPercent();
	if (bat >= 0) clock += " · " + std::to_string(bat) + "%";
	float cw = G.textW(clock, 15) + 20;
	G.text(clock, W - 20, 38, 15, t.muted, Align::Right);
	G.text(G.fit(doc->title, 18, W - 98 - cw), 78, 28, 18, t.text);
	std::string sub = doc->author;
	auto* cpg = pagesOf(chapter);
	std::string ct = sectionTitle(*doc, chapter, cpg && page < (int)cpg->size() ? (*cpg)[page].block : 0);
	if (!ct.empty() && ct != doc->title) sub += (sub.empty() ? "" : " · ") + ct;
	G.text(G.fit(sub, 14, W - 98 - cw), 78, 52, 14, t.muted);
	// bottom panel
	float panelH = 30 + 20 + 30 + BQ_H + 24;
	float y = H - panelH;
	G.fillRect(0, y, W, panelH, rgba(11, 12, 15, 240));
	float sx = 30, sw = W - 60, syy = y + 30;
	double f = bookPct(chapter, page);
	G.fillRR(sx, syy - 4, sw, 8, 4, t.track);
	if (sw * f > 1) G.fillRR(sx, syy - 4, (float)(sw * f), 8, 4, t.accent);
	// chapter starts as ticks
	if (doc->chapters.size() <= 120)
		for (int c = 1; c < (int)doc->chapters.size(); c++) {
			float cx = sx + (float)(sw * doc->chapterStart(c));
			G.fillRect(cx - 1, syy - 7, 2, 14, rgba(255, 255, 255, 60));
		}
	G.circle(sx + (float)(sw * f), syy, 11, hex("#f2f0ea"));
	auto* pg = pagesOf(chapter);
	std::string info = (doc->chapters.size() <= 60 ? trf("Глава %d из %d", chapter + 1, (int)doc->chapters.size()) + " · " : std::string()) +
	                   trf("стр. %d из %d", page + 1, pg ? (int)pg->size() : 1) + " · " + std::to_string((int)std::floor(f * 100)) + "%";
	G.text(G.fit(info, 16, W - 40), W / 2, syy + 34, 16, t.text, Align::Center);
	// quick buttons
	static const char* labels[] = {"Оглавление", "Меньше", "Больше", "Шрифт", "Фон", "Настройки"};
	float qy = syy + 60, qw = (W - 40 - 5 * 8) / 6;
	for (int i = 0; i < 6; i++) {
		float x = 20 + i * (qw + 8);
		bool on = (i == 3 && sget("bk_font", "serif") != "serif");
		G.fillRR(x, qy, qw, BQ_H, 12, on ? t.accent : t.raised);
		if (i == focus) G.strokeRR(x - 3, qy - 3, qw + 6, BQ_H + 6, 14, t.text, 3);
		Color col = on ? t.on : t.text;
		float cx = x + qw / 2, cy = qy + 22;
		switch (i) {
		case 0:
			for (int k = 0; k < 3; k++) G.line(cx - 9, cy - 6 + k * 6, cx + 9, cy - 6 + k * 6, 2, col);
			break;
		case 1: G.text("A", cx - 4, cy, 15, col, Align::Center), G.text("−", cx + 8, cy - 4, 13, col, Align::Center); break;
		case 2: G.text("A", cx - 5, cy, 21, col, Align::Center), G.text("+", cx + 10, cy - 6, 14, col, Align::Center); break;
		case 3: G.text(sget("bk_font", "serif") == "serif" ? "Аа" : "Aa", cx, cy, 19, col, Align::Center); break;
		case 4: {
			BookTheme bt = bookTheme();
			G.circle(cx, cy, 10, bt.bg);
			G.text("A", cx, cy, 12, bt.text, Align::Center);
			break;
		}
		default:
			for (int k = 0; k < 3; k++) {
				G.line(cx - 9, cy - 6 + k * 6, cx + 9, cy - 6 + k * 6, 1.5f, col);
				G.circle(cx - 5 + k * 5, cy - 6 + k * 6, 2.5f, col);
			}
			break;
		}
		G.text(G.fit(tr(labels[i]), 13, qw - 6), cx, qy + 48, 13, col, Align::Center);
	}
}

static void stepSetting(const char* key, int def, int d, int lo, int hi) {
	S[key] = std::clamp(iget(key, def) + d, lo, hi);
	saveState();
}

void BookReaderView::key(Key k) {
	if (!error.empty()) {
		if (k == Key::B || k == Key::A) app::pop();
		return;
	}
	if (hud) {
		auto runQuick = [&](int i) {
			switch (i) {
			case 0: app::push(new TocView(this)); break;
			case 1: stepSetting("bk_px", 26, -2, 16, 48), startPagination(chapter); break;
			case 2: stepSetting("bk_px", 26, 2, 16, 48), startPagination(chapter); break;
			case 3:
				S["bk_font"] = sget("bk_font", "serif") == "serif" ? "sans" : "serif";
				saveState();
				startPagination(chapter);
				break;
			case 4: {
				static const char* th[] = {"paper", "sepia", "gray", "night"};
				std::string cur = sget("bk_theme", "paper");
				int idx = 0;
				for (int q = 0; q < 4; q++)
					if (cur == th[q]) idx = q;
				S["bk_theme"] = th[(idx + 1) % 4];
				saveState();
				clearTextures();
				break;
			}
			default: app::push(new SettingsView(SettingsView::CAT_BOOKS)); break;
			}
		};
		if (k == Key::B) hud = false, focus = -1;
		else if (k == Key::A) {
			if (focus >= 0) runQuick(focus);
			else hud = false;
		} else if (k == Key::Down) focus = focus < 0 ? 0 : focus;
		else if (k == Key::Up) focus = -1;
		else if (k == Key::Left || k == Key::Right) {
			if (focus >= 0) focus = std::clamp(focus + (k == Key::Right ? 1 : -1), 0, 5);
			else turn(k == Key::Right ? 1 : -1);
		} else if (k == Key::R) goPct(bookPct(chapter, page) + 0.05);
		else if (k == Key::L) goPct(bookPct(chapter, page) - 0.05);
		else if (k == Key::X) app::push(new TocView(this));
		else if (k == Key::Minus) app::push(new SettingsView(SettingsView::CAT_BOOKS));
		app::invalidate();
		return;
	}
	if (k == Key::B) return app::pop();
	if (!ready) return;
	if (k == Key::A) hud = true, focus = -1;
	else if (k == Key::Right || k == Key::R || k == Key::Down) turn(1);
	else if (k == Key::Left || k == Key::L || k == Key::Up) turn(-1);
	else if (k == Key::X) app::push(new TocView(this));
	else if (k == Key::Minus) app::push(new SettingsView(SettingsView::CAT_BOOKS));
	app::invalidate();
}

void BookReaderView::tap(float x, float y) {
	float W = app::width(), H = app::height();
	if (!error.empty()) return app::pop();
	if (!ready) return;
	if (hud) {
		float panelH = 30 + 20 + 30 + BQ_H + 24, py = H - panelH;
		if (y < 76) {
			if (x < 76) app::pop();
			return;
		}
		if (y < py) {
			hud = false;
			return app::invalidate();
		}
		float syy = py + 30;
		if (y >= syy - 22 && y <= syy + 22) return goPct((x - 30) / (W - 60));
		float qy = syy + 60, qw = (W - 40 - 5 * 8) / 6;
		if (y >= qy && y <= qy + BQ_H) {
			int i = (int)std::floor((x - 20) / (qw + 8));
			if (i >= 0 && i < 6) {
				focus = i;
				key(Key::A);
			}
		}
		return;
	}
	// a footnote mark under the finger
	if (auto* pg = pagesOf(chapter)) {
		for (auto& f : (*pg)[page].frags) {
			if (f.kind != Frag::Text || f.link < 0) continue;
			if (x >= f.x - 12 && x <= f.x + f.w + 12 && y >= f.y - f.h * 0.75f - 8 && y <= f.y + f.h * 0.25f + 8) {
				const Link& l = doc->links[f.link];
				auto it = doc->notes.find(l.target);
				if (it != doc->notes.end()) return app::push(new NoteView(this, it->second));
				auto a = doc->anchors.find(l.target);
				if (a != doc->anchors.end()) return jump(a->second.first, a->second.second);
			}
		}
	}
	if (x < W * 0.3f) turn(-1);
	else if (x > W * 0.7f) turn(1);
	else hud = true, focus = -1;
	app::invalidate();
}

void BookReaderView::drag(float dx, float dy, float x, float y) {
	(void)dy;
	(void)x;
	if (hud) {
		float W = app::width(), H = app::height();
		float panelH = 30 + 20 + 30 + BQ_H + 24, syy = H - panelH + 30;
		if (!dragging) scrubbing = std::fabs(y - syy) < 30;
		dragging = true;
		if (scrubbing) goPct((x - 30) / (W - 60));
		return;
	}
	if (!ready || !pagesOf(chapter)) return;
	if (animOn) finishAnim();
	if (!dragging) swipeT0 = app::now();
	dragging = true;
	float W = app::width();
	swipeX += dx;
	int dir = swipeX < 0 ? 1 : -1, nc, np;
	bool edge = !neighbour(dir, nc, np) && (dir > 0 ? chapter + 1 >= (int)doc->chapters.size() : chapter == 0);
	float lim = edge ? W * 0.1f : W;
	swipeX = std::clamp(swipeX, -lim, lim);
	app::animate(200);
}

void BookReaderView::dragEnd(float, float) {
	bool wasScrub = scrubbing;
	dragging = false;
	scrubbing = false;
	if (hud || wasScrub || swipeX == 0) return;
	float W = app::width();
	float x = swipeX;
	bool quick = app::now() - swipeT0 < 300 && std::fabs(x) > 40;
	bool go = std::fabs(x) > W * 0.2f || quick;
	int dir = x < 0 ? 1 : -1, nc, np;
	if (go && !neighbour(dir, nc, np)) {
		// the next chapter is not laid out yet: turn without the slide
		swipeX = 0;
		return turn(dir);
	}
	anim = {x, go ? (x < 0 ? -W : W) : 0.f, app::now(), go ? 180.0 : 140.0, go ? dir : 0};
	animOn = true;
	app::animate(400);
}

// ---------- table of contents ----------

TocView::TocView(BookReaderView* r) : reader(r) {
	auto d = reader->document();
	int cur = reader->chapterNow();
	for (int i = 0; i < (int)d->toc.size(); i++)
		if (d->toc[i].chapter <= cur) sel = i;
}

static constexpr float TOC_ROW = 54;

void TocView::ensureVisible(float H) {
	float listH = H - HEADER_H - FOOTER_H - 16;
	float top = sel * TOC_ROW;
	if (top < scroll) scroll = top;
	if (top + TOC_ROW > scroll + listH) scroll = top + TOC_ROW - listH;
}

void TocView::draw(float W, float H) {
	const Theme& t = T();
	auto d = reader->document();
	header(W, tr("Оглавление"), d->title);
	float y0 = HEADER_H + 8, listH = H - HEADER_H - FOOTER_H - 16;
	bool chaptersOnly = d->toc.empty();
	int n = chaptersOnly ? (int)d->chapters.size() : (int)d->toc.size();
	if (!n) G.text(tr("В книге нет оглавления"), W / 2, H / 2, 22, t.muted, Align::Center);
	G.clip(0, y0, W, listH);
	int first = std::max(0, (int)(scroll / TOC_ROW));
	for (int i = first; i < n && i * TOC_ROW - scroll < listH; i++) {
		float y = y0 + i * TOC_ROW - scroll;
		int level = chaptersOnly ? 0 : std::min(4, d->toc[i].level);
		std::string title = chaptersOnly ? (d->chapters[i].title.empty() ? trf("Глава %d", i + 1) : d->chapters[i].title) : d->toc[i].title;
		int ch = chaptersOnly ? i : d->toc[i].chapter;
		if (i == sel) {
			G.fillRR(24, y, W - 48, TOC_ROW - 4, 10, t.raised);
			G.fillRR(24, y + 10, 4, TOC_ROW - 24, 2, t.accent);
		}
		float x = 44 + level * 24;
		G.text(G.fit(title, 17, W - x - 120), x, y + TOC_ROW / 2 - 2, 17, level ? t.muted : t.text);
		std::string pct = std::to_string((int)std::floor(d->chapterStart(ch) * 100)) + "%";
		G.text(pct, W - 44, y + TOC_ROW / 2 - 2, 14, t.muted, Align::Right);
	}
	G.unclip();
	footer(W, H, {{"A", tr("Перейти")}, {"B", tr("Назад")}});
}

void TocView::key(Key k) {
	auto d = reader->document();
	int n = d->toc.empty() ? (int)d->chapters.size() : (int)d->toc.size();
	float H = app::height();
	int pageRows = std::max(1, (int)((H - HEADER_H - FOOTER_H) / TOC_ROW) - 1);
	if (k == Key::B) return app::pop();
	if (!n) return;
	if (k == Key::Up) sel = std::max(0, sel - 1);
	else if (k == Key::Down) sel = std::min(n - 1, sel + 1);
	else if (k == Key::L || k == Key::Left) sel = std::max(0, sel - pageRows);
	else if (k == Key::R || k == Key::Right) sel = std::min(n - 1, sel + pageRows);
	else if (k == Key::A) {
		BookReaderView* r = reader;
		int c = d->toc.empty() ? sel : d->toc[sel].chapter, b = d->toc.empty() ? 0 : d->toc[sel].block;
		app::pop();
		return r->jump(c, b);
	}
	ensureVisible(H);
}

void TocView::tap(float x, float y) {
	(void)x;
	float H = app::height();
	if (y < HEADER_H || y > H - FOOTER_H) return;
	auto d = reader->document();
	int n = d->toc.empty() ? (int)d->chapters.size() : (int)d->toc.size();
	int i = (int)((y - HEADER_H - 8 + scroll) / TOC_ROW);
	if (i >= 0 && i < n) {
		sel = i;
		key(Key::A);
	}
}

void TocView::drag(float, float dy, float, float) {
	auto d = reader->document();
	int n = d->toc.empty() ? (int)d->chapters.size() : (int)d->toc.size();
	float listH = app::height() - HEADER_H - FOOTER_H - 16;
	scroll = std::clamp(scroll - dy, 0.f, std::max(0.f, n * TOC_ROW - listH));
}

// ---------- footnote ----------

void NoteView::draw(float W, float H) {
	below->draw(W, H);
	const Theme& t = T();
	G.fillRect(0, 0, W, H, rgba(0, 0, 0, 150));
	float w = std::min(W - 48, 720.f), x = (W - w) / 2;
	std::vector<std::string> lines;
	wrapText(text, 19, w - 56, lines);
	float lineH = 28, maxH = H * 0.7f;
	float textH = lines.size() * lineH;
	float h = std::min(maxH, textH + 90);
	float y = H - h - 24;
	maxScroll = std::max(0.f, textH - (h - 90));
	scroll = std::clamp(scroll, 0.f, maxScroll);
	G.fillRR(x, y, w, h, 16, t.card);
	G.text(tr("Примечание"), x + 28, y + 30, 15, t.accent);
	G.clip(x, y + 50, w, h - 70);
	for (size_t i = 0; i < lines.size(); i++) {
		float ly = y + 70 + i * lineH - scroll;
		if (ly < y + 30 || ly > y + h) continue;
		G.text(lines[i], x + 28, ly, 19, t.text);
	}
	G.unclip();
	G.text(tr("B — закрыть"), x + w - 24, y + 30, 13, t.muted, Align::Right);
}

void NoteView::key(Key k) {
	if (k == Key::Down) scroll = std::min(maxScroll, scroll + 56);
	else if (k == Key::Up) scroll = std::max(0.f, scroll - 56);
	else app::pop();
}

void NoteView::drag(float, float dy, float, float) { scroll = std::clamp(scroll - dy, 0.f, maxScroll); }
