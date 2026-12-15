#include "i18n.h"
#include "covers.h"
#include "platform.h"
#include "util.h"
#include "views.h"
#include <algorithm>
#include <cmath>

static constexpr float ROW_H = 58;

static const char* fitName(const std::string& f) {
	if (f == "width") return tr("по ширине");
	if (f == "strip") return tr("лента (вебтун)");
	return tr("страница целиком");
}

SeriesView::SeriesView(SeriesPtr sp) : s(std::move(sp)) {
	Loc l = resumeLoc(*s);
	if (l.ok()) {
		group = l.gi;
		sel = l.bi;
	}
}

std::vector<Book>& SeriesView::list() { return ensureGroup(*s, group); }

SeriesView::Geo SeriesView::geo(float W, float H) {
	bool wide = W >= 1000;
	float chipsH = vols() ? 56 : 0;
	if (wide) {
		float listY = HEADER_H + 24 + chipsH;
		return {true, 364, listY, W - 364 - 32, H - FOOTER_H - listY, HEADER_H + 24};
	}
	float top = HEADER_H + 16 + 126 + 16;
	return {false, 16, top + chipsH, W - 32, H - FOOTER_H - top - chipsH, top};
}

void SeriesView::ensureVisible(const Geo& g) {
	float top = sel * ROW_H;
	if (top < scroll) scroll = top;
	if (top + ROW_H > scroll + g.listH) scroll = top + ROW_H - g.listH;
	scroll = std::clamp(scroll, 0.f, std::max(0.f, list().size() * ROW_H - g.listH));
}

void SeriesView::enter() {
	if (group >= (int)s->groups.size()) group = 0;
	sel = std::clamp(sel, 0, std::max(0, (int)list().size() - 1));
	ensureVisible(geo(app::width(), app::height()));
}

void SeriesView::draw(float W, float H) {
	const Theme& t = T();
	Geo g = geo(W, H);
	auto& books = list();
	Stats st = statsFor(s->path);
	int total = totalFor(*s);
	std::string read = total > 0 ? trf("Прочитано %d из %d", st.done, total) : trf("Прочитано глав: %d", st.done);
	float frac = total > 0 ? (float)st.done / total : 0;
	header(W, s->title, vols() ? trf("томов: %d", (int)s->groups.size()) : trf("глав: %d", (int)books.size()));
	Loc rl = resumeLoc(*s);
	const Book* rb = bookAt(*s, rl);
	std::string cont = tr("Продолжить: ") + (rb ? rb->title : std::string());
	if (g.wide) {
		float x = 32, y = HEADER_H + 24;
		if (SDL_Texture* tex = coverTexture(*s, 127, 180)) G.image(tex, x, y, 127, 180);
		else placeholderCover(x, y, 127, 180, s->title);
		G.text(G.fit(s->title, 22, 150), x + 143, y + 18, 22, t.text);
		G.text(G.fit(read, 15, 150), x + 143, y + 52, 15, t.muted);
		bar(x + 143, y + 70, 150, 6, frac, t);
		G.fillRR(x, y + 196, 300, 52, 26, t.accent);
		G.text(G.fit(cont, 16, 268), x + 150, y + 222, 16, t.on, Align::Center);
		SeriesOpt o = seriesOpt(*s);
		float oy = y + 264;
		G.fillRR(x, oy, 300, 146, 12, t.card);
		G.text(tr("ДЛЯ ЭТОЙ СЕРИИ"), x + 16, oy + 22, 12, t.muted);
		std::pair<const char*, std::string> rows[] = {
		    {tr("Направление"), o.rtl ? tr("справа налево") : tr("слева направо")}, {tr("Режим"), fitName(o.fit)}, {tr("Обрезка полей"), o.crop ? tr("включена") : tr("выключена")}};
		for (int i = 0; i < 3; i++) {
			G.text(rows[i].first, x + 16, oy + 56 + i * 32, 15, t.muted);
			G.text(rows[i].second, x + 284, oy + 56 + i * 32, 15, t.text, Align::Right);
		}
	} else {
		float x = 16, y = HEADER_H + 16;
		if (SDL_Texture* tex = coverTexture(*s, 90, 126)) G.image(tex, x, y, 90, 126);
		else placeholderCover(x, y, 90, 126, s->title);
		float tx = x + 106, tw = W - tx - 16;
		G.text(G.fit(s->title, 22, tw), tx, y + 16, 22, t.text);
		G.text(read, tx, y + 46, 15, t.muted);
		bar(tx, y + 62, tw, 6, frac, t);
		G.fillRR(tx, y + 80, tw, 46, 23, t.accent);
		G.text(G.fit(cont, 16, tw - 28), tx + tw / 2, y + 103, 16, t.on, Align::Center);
	}
	// volume chips
	chips.clear();
	if (vols()) {
		G.clip(g.listX, g.chipsY, g.listW, 48);
		std::vector<float> widths;
		for (auto& gr : s->groups) widths.push_back(G.textW(gr.name.empty() ? tr("Без тома") : gr.name, 15) + 36);
		float before = 0;
		for (int i = 0; i < group; i++) before += widths[i] + 8;
		float shift = std::max(0.f, before + widths[group] - g.listW);
		float x = g.listX - shift;
		for (size_t i = 0; i < s->groups.size(); i++) {
			bool on = (int)i == group;
			chips.push_back({x, widths[i]});
			G.fillRR(x, g.chipsY, widths[i], 44, 22, on ? t.ibg : t.card);
			G.text(s->groups[i].name.empty() ? tr("Без тома") : s->groups[i].name, x + widths[i] / 2, g.chipsY + 22, 15, on ? t.itx : t.muted, Align::Center);
			x += widths[i] + 8;
		}
		G.unclip();
	}
	// chapters
	G.clip(g.listX, g.listY, g.listW, g.listH);
	int first = std::max(0, (int)(scroll / ROW_H));
	int last = std::min((int)books.size(), first + (int)std::ceil(g.listH / ROW_H) + 1);
	for (int i = first; i < last; i++) {
		const Book& b = books[i];
		float y = g.listY + i * ROW_H - scroll;
		if (i == sel) {
			G.fillRR(g.listX, y, g.listW, ROW_H - 2, 10, t.raised);
			G.fillRR(g.listX, y + 10, 4, ROW_H - 22, 2, t.accent);
		}
		Progress pr;
		bool has = getProgress(b.path, pr);
		std::string status;
		Color color = t.muted;
		if (has && pr.d) {
			status = tr("прочитано");
			color = t.ok;
		} else if (has) {
			status = trf("стр. %d из %d", pr.p + 1, pr.n);
			color = t.accent;
		}
		float sw = status.empty() ? 0 : G.textW(status, 15) + 16;
		G.text(G.fit(b.title, 17, g.listW - 40 - sw), g.listX + 20, y + ROW_H / 2, 17, has && pr.d ? t.muted : t.text);
		if (!status.empty()) G.text(status, g.listX + g.listW - 20, y + ROW_H / 2, 15, color, Align::Right);
	}
	G.unclip();
	std::vector<std::pair<std::string, std::string>> hints = {{"A", tr("Читать")}, {"X", tr("Прочитано")}, {"−", tr("Удалить")}, {"B", tr("Назад")}};
	if (vols()) hints.push_back({"L / R", tr("Тома")});
	footer(W, H, hints);
}

void SeriesView::read(int i) {
	if (i >= 0 && i < (int)list().size()) app::push(new ReaderView(s, {group, i}));
}

void SeriesView::setGroup(int d) {
	if (!vols()) return;
	group = std::clamp(group + d, 0, (int)s->groups.size() - 1);
	sel = 0;
	scroll = 0;
}

void SeriesView::key(Key k) {
	Geo g = geo(app::width(), app::height());
	int n = (int)list().size();
	int page = std::max(1, (int)(g.listH / ROW_H) - 1);
	if (k == Key::B) return app::pop();
	if (k == Key::A) return read(sel);
	if (k == Key::X) {
		if (sel < 0 || sel >= n) return;
		const Book& b = list()[sel];
		Progress pr;
		bool has = getProgress(b.path, pr);
		if (has && pr.d) delProgress(b.path);
		else setProgress(b.path, {0, has ? pr.n : 0, true, nowMs()});
		return;
	}
	if (k == Key::Minus) return askDelete();
	if (k == Key::Up) sel = std::max(0, sel - 1);
	else if (k == Key::Down) sel = std::min(n - 1, sel + 1);
	else if (vols() && (k == Key::L || k == Key::Left)) setGroup(-1);
	else if (vols() && (k == Key::R || k == Key::Right)) setGroup(1);
	else if (k == Key::L || k == Key::Left) sel = std::max(0, sel - page);
	else if (k == Key::R || k == Key::Right) sel = std::min(n - 1, sel + page);
	ensureVisible(g);
}

void SeriesView::tap(float x, float y) {
	float W = app::width(), H = app::height();
	Geo g = geo(W, H);
	if (y > H - FOOTER_H || y < HEADER_H) return;
	bool inBtn = g.wide ? (x >= 32 && x <= 332 && y >= HEADER_H + 220 && y <= HEADER_H + 272) : (x >= 122 && y >= HEADER_H + 96 && y <= HEADER_H + 142);
	if (inBtn) {
		Loc l = resumeLoc(*s);
		if (l.ok()) app::push(new ReaderView(s, l));
		return;
	}
	if (vols() && y >= g.chipsY && y <= g.chipsY + 44 && x >= g.listX) {
		for (size_t i = 0; i < chips.size(); i++)
			if (x >= chips[i].first && x <= chips[i].first + chips[i].second) setGroup((int)i - group);
		return;
	}
	if (y < g.listY || x < g.listX) return;
	int i = (int)((y - g.listY + scroll) / ROW_H);
	if (i >= 0 && i < (int)list().size()) {
		sel = i;
		read(i);
	}
}

void SeriesView::drag(float, float dy, float, float) {
	Geo g = geo(app::width(), app::height());
	scroll = std::clamp(scroll - dy, 0.f, std::max(0.f, list().size() * ROW_H - g.listH));
}

void SeriesView::askDelete() {
	auto& books = list();
	if (sel < 0 || sel >= (int)books.size()) return;
	Book b = books[sel];
	std::vector<std::string> lines = {b.title, b.zip ? tr("Файл удаляется насовсем, восстановить его нельзя") : tr("Папка с картинками удаляется насовсем")};
	app::push(new ConfirmView(this, tr("Удалить с карты памяти?"), lines, tr("Удалить"), [this, b] {
		logLine("delete chapter: " + b.path);
		Loc fl = firstBook(*s);
		const Book* fb = bookAt(*s, fl);
		bool first = fb && fb->path == b.path;
		if (!removeTree(b.path) && pathExists(b.path)) return app::showError(tr("Не удалось удалить: ") + b.title);
		forgetTree(b.path);
		if (first || b.path == s->path) dropCover(s->path);
		app::toast(tr("Удалено"));
		if (b.path == s->path) {
			libraryDirty = true;
			return app::pop();
		}
		scanSeries(*s, true);
		if (!firstBook(*s).ok()) {
			libraryDirty = true;
			return app::pop();
		}
		group = std::clamp(group, 0, (int)s->groups.size() - 1);
		enter();
		logLine("delete: done");
	}));
}
