// "Cinema": a wide picture on the home tab, rows of covers that open in place.
#include "covers.h"
#include "skin_draw.h"
#include "views.h"
#include <algorithm>
#include <cmath>

namespace {
using namespace sk;
const Color BG = C("#0c0d12"), TEXT = C("#f4f5f8"), MUTED = C("#aeb4c2"), SOFT = C("#dfe2ea"), CYAN = C("#6fd6ff"), CARD = C("#232733"), TRACK = C("#3a3e4b"), WHITE = C("#ffffff");
constexpr float X0 = 128;

enum Icon { IcSearch, IcHome, IcComics, IcBooks, IcUpload, IcSettings };

/** Line icons on a 24 by 24 grid. */
void icon(int k, float x, float y, Color c) {
	auto p = [&](std::vector<SDL_FPoint> v) {
		for (auto& q : v) q = {x + q.x * 1.08f, y + q.y * 1.08f};
		G.path(v, 2.2f, c);
		if (v.size() > 1) G.circle(v.front().x, v.front().y, 1.1f, c), G.circle(v.back().x, v.back().y, 1.1f, c);
	};
	auto o = [&](float cx, float cy, float r) { G.arc(x + cx * 1.08f, y + cy * 1.08f, r * 1.08f, 2.2f, 0, 1, c); };
	if (k == IcSearch) o(11, 11, 6), p({{16, 16}, {21, 21}});
	else if (k == IcHome) p({{4, 11}, {12, 4}, {20, 11}, {20, 20}, {15, 20}, {15, 14}, {9, 14}, {9, 20}, {4, 20}, {4, 11}});
	else if (k == IcComics) p({{3, 4}, {21, 4}, {21, 20}, {3, 20}, {3, 4}}), p({{3, 12}, {13, 12}}), p({{13, 4}, {13, 20}}), p({{13, 14}, {21, 14}});
	else if (k == IcBooks) p({{12, 6}, {9, 4.4f}, {3, 4}, {3, 18}, {9, 18.4f}, {12, 20}, {15, 18.4f}, {21, 18}, {21, 4}, {15, 4.4f}, {12, 6}, {12, 20}});
	else if (k == IcUpload) p({{12, 4}, {12, 15}}), p({{7, 10}, {12, 15}, {17, 10}}), p({{4, 20}, {20, 20}});
	else p({{4, 7}, {13, 7}}), p({{19, 7}, {20, 7}}), o(16, 7, 3), p({{4, 17}, {5, 17}}), p({{11, 17}, {20, 17}}), o(8, 17, 3);
}

void play(float x, float cy, Color c) { G.fan({{x, cy - 9}, {x + 16, cy}, {x, cy + 9}}, x + 5, cy, c); }

class Cinema : public SkinUi {
	Color ink() const override { return TEXT; }
	Color dim() const override { return MUTED; }
	int font(bool b) const override { return b ? F_ONEST_B : F_ONEST; }

	void frame(float W, float H) override {
		G.fillRect(0, 0, W, H, BG);
		rail(H);
	}

	void rail(float H) {
		G.fillRect(0, 0, 88, H, rgba(12, 13, 18, 214));
		static const struct {
			int ic;
			const char* name;
			int act;
		} R[] = {{IcSearch, "Поиск", Search}, {IcHome, "Главная", Tab0}, {IcComics, "Комиксы", Tab1}, {IcBooks, "Книги", Tab2}, {IcUpload, "Загрузка", Upload}, {IcSettings, "Настройки", Settings}};
		int n = m.tab == 0 ? 5 : 6;
		float y = (H - n * 78 + 12) / 2;
		for (auto& e : R) {
			if (m.tab == 0 && e.act == Search) continue; // the home tab has nothing to search in
			std::string id = std::string("rail") + std::to_string(e.act);
			bool here = e.act == Tab0 + m.tab, on = is(id);
			Color c = here || on ? TEXT : MUTED;
			if (on) G.fillRR(6, y, 78, 66, 12, C("#2b2f3c"));
			if (here) G.fillRect(0, y, 4, 66, CYAN);
			icon(e.ic, 31, y + 9, c);
			text(here ? F_ONEST_B : F_ONEST, fit(F_ONEST, tr(e.name), 13, 80), 44, y + 52, 13, c, Align::Center);
			box(id, -1, 0, y, 88, 66, e.act);
			y += 78;
		}
	}

	void progress(float x, float y, float w, float f) {
		G.fillRR(x, y, w, 5, 2.5f, TRACK);
		if (f > 0) G.fillRR(x, y, std::max(5.f, w * std::min(1.f, f)), 5, 2.5f, CYAN);
	}

	float white(const std::string& label, float x, float y, float h, int px, bool on) {
		float w = 24 + 16 + 14 + width(F_ONEST_B, label, px) + 26;
		G.fillRR(x, y, w, h, 12, WHITE);
		play(x + 24, y + h / 2, BG);
		text(F_ONEST_B, label, x + 54, y + h / 2, px, BG);
		if (on) G.strokeRR(x - 4, y - 4, w + 8, h + 8, 15, CYAN, 4);
		return w;
	}

	void paint(float W, float H) override {
		G.fillRect(0, 0, W, H, BG);
		if (m.tab == 0) home(W, H);
		else library(W, H);
		rail(H);
		std::string right;
		if (m.tab == 0) {
			int goal = dailyGoal(), today = pagesOnDay(time(nullptr));
			right = goal ? trf("Сегодня %d из %d страниц", today, goal) : trf("Сегодня %d стр.", today);
			float w = width(F_ONEST, right, 16) + 36;
			G.fillRR(W - 40 - w, 28, w, 40, 20, rgba(12, 13, 18, 200));
			text(F_ONEST, right, W - 40 - w / 2, 48, 16, TEXT, Align::Center);
			box("stat", -1, W - 40 - w, 28, w, 40, Statistics);
		}
	}

	void home(float W, float H) {
		auto now = readingNow(m.items), all = latest(m.items);
		bool cont = !now.empty();
		std::vector<int> list = cont ? now : all;
		if (list.size() > 20) list.resize(20);
		// the picture follows the chosen card
		int r = ref >= 0 && ref < (int)m.items.size() ? ref : list[0];
		if (std::find(list.begin(), list.end(), r) == list.end()) r = list[0];
		const LibEntry& e = m.items[r];
		const float hh = 470, px = 380, pw = W - px;
		int iw = 0, ih = 0;
		Color base = mix(BG, tone(e), 0.5f);
		G.grad(px, 0, pw, hh, BG, base, base, BG);
		if (SDL_Texture* t = heroTexture(e.path, e.book, e.s && e.s->single, iw, ih)) {
			SDL_Rect src{0, 0, iw, ih};
			if (iw * hh > ih * pw) src.w = (int)(ih * pw / hh), src.x = (iw - src.w) / 2;
			else src.h = std::max(1, (int)(iw * hh / pw)), src.y = (ih - src.h) / 3;
			G.image(t, px, 0, pw, hh, &src);
		}
		Color no = BG;
		no.a = 0;
		G.grad(px, 0, 420, hh, BG, no, no, BG);
		G.grad(0, hh - 190, W, 191, no, no, BG, BG);
		G.fillRect(0, hh, W, H - hh, BG);
		// title and buttons
		int tp = 64;
		auto ls = wrap(F_ONEST_B, e.title, tp, 660, 2);
		if (ls.size() > 1) tp = 50, ls = wrap(F_ONEST_B, e.title, tp, 660, 2);
		float lh = tp * 1.05f, y = 236 - ls.size() * lh;
		for (auto& l : ls) text(F_ONEST_B, l, X0, y + lh / 2, tp, WHITE), y += lh;
		y = 252;
		std::string a = e.book ? e.author : e.where(), b;
		if (e.book) b = e.reading() ? trf("прочитано %s", e.status().c_str()) : e.status();
		else if (int mn = minutesLeft(e)) b = trf("Дочитать главу: %d мин", mn);
		else if (e.total > 1) b = trf("Глав: %d", e.total);
		if (a.empty()) std::swap(a, b);
		text(F_ONEST, fit(F_ONEST, a, 20, 620), X0, y + 8, 20, SOFT);
		text(F_ONEST, fit(F_ONEST, b, 20, 620), X0, y + 37, 20, SOFT);
		progress(X0, y + 66, 360, !e.book && e.pages > 0 && e.reading() ? (e.page + 1) / (float)e.pages : e.pct);
		float by = 342;
		std::string label = verb(e);
		float w = white(label, X0, by, 56, 19, is("go"));
		box("go", r, X0, by, w, 56, Go);
		if (!e.book && e.total != 1) {
			const char* t = tr("Все главы");
			float w2 = width(F_ONEST_B, t, 19) + 52, x2 = X0 + w + 14;
			G.fillRR(x2, by, w2, 56, 12, C("#343847"));
			text(F_ONEST_B, t, x2 + w2 / 2, by + 28, 19, WHITE, Align::Center);
			if (is("all")) G.strokeRR(x2 - 4, by - 4, w2 + 8, 64, 15, CYAN, 4);
			box("all", r, x2, by, w2, 56, List);
		}
		// the row
		text(F_ONEST_B, tr(cont ? "Продолжить" : "Библиотека"), X0, 460, 22, TEXT);
		Row& rw = rows[0];
		rw.left = X0, rw.right = W - 40, rw.y = 480, rw.h = 220;
		float x = X0 - rw.pos;
		G.clip(88, 440, W - 88, H - 440);
		for (int q : list) {
			const LibEntry& c = m.items[q];
			std::string id = "r:" + c.path;
			if (x < W && x > -260) {
				float cy = 486;
				int cw = 252, full = 353;
				SDL_Texture* t = c.book ? bookCoverFor(c.path, cw, full) : coverTexture(*c.s, cw, full);
				SDL_Rect src{0, 84, cw, 136};
				if (t) G.imageRR(t, x, cy, 252, 136, 10, &src);
				else {
					Color bg = tone(c);
					G.fillRR(x, cy, 252, 136, 10, bg);
					lines(F_ONEST_B, c.title, x + 18, cy + 20, 20, 26, 216, 3, inkOn(bg));
				}
				if (is(id)) G.strokeRR(x - 4, cy - 4, 260, 144, 13, WHITE, 4);
				progress(x, cy + 144, 252, !c.book && c.pages > 0 && c.reading() ? (c.page + 1) / (float)c.pages : c.pct);
				text(F_ONEST_B, fit(F_ONEST_B, c.title, 17, 252), x, cy + 168, 17, TEXT);
				text(F_ONEST, fit(F_ONEST, c.where(), 15, 252), x, cy + 191, 15, MUTED);
			}
			box(id, q, x, 486, 252, 136, Read, 0);
			x += 272;
		}
		G.unclip();
		rw.max = std::max(0.f, x + rw.pos - 20 - (W - 40));
	}

	void section(std::vector<std::pair<std::string, std::vector<int>>>& out, const std::string& name, std::vector<int> refs) {
		if (!refs.empty()) out.push_back({name, std::move(refs)});
	}

	void library(float W, float H) {
		std::vector<std::pair<std::string, std::vector<int>>> sec;
		auto pick = [&](auto f) {
			std::vector<int> r;
			for (size_t i = 0; i < m.items.size(); i++)
				if (f(m.items[i])) r.push_back((int)i);
			return r;
		};
		if (!m.query.empty() || m.filtered) {
			// results in short rows, all of them in sight
			std::string name = m.query.empty() ? m.order : std::string(tr("поиск «")) + m.query + "»";
			for (size_t i = 0; i < m.items.size(); i += 6) {
				std::vector<int> r;
				for (size_t k = i; k < std::min(m.items.size(), i + 6); k++) r.push_back((int)k);
				sec.push_back({i ? "" : name, r});
			}
		} else {
			auto fresh = pick([](const LibEntry& e) { return e.added > 0 && !e.started; });
			std::stable_sort(fresh.begin(), fresh.end(), [&](int a, int b) { return m.items[a].added > m.items[b].added; });
			section(sec, tr("Читаю сейчас"), readingNow(m.items));
			section(sec, tr("Недавно добавлено"), fresh);
			section(sec, tr("Избранное"), pick([](const LibEntry& e) { return e.fav; }));
			section(sec, tr("Хочу прочитать"), pick([](const LibEntry& e) { return e.want; }));
			section(sec, tr("Не начатые"), pick([](const LibEntry& e) { return !e.started; }));
			if (m.tab == 2)
				for (auto& g : grouped(m.items, true))
					if (g.refs.size() > 1 && !m.items[g.refs[0]].series.empty()) section(sec, g.name, g.refs);
			if (m.tab == 2)
				for (auto& g : grouped(m.items, false))
					if (g.refs.size() > 1 && !m.items[g.refs[0]].author.empty()) section(sec, g.name, g.refs);
			section(sec, tr("Прочитанные"), pick([](const LibEntry& e) { return e.done; }));
		}
		const float rowH = 302, cw = 154, ch = 216, open = 510;
		vTop = 92, vBottom = H - 20;
		float y = 44 - vPos;
		G.clip(88, 0, W - 88, H);
		std::string cnt = m.tab == 2 ? trf("Книг: %d", (int)m.items.size()) : trf("Серий: %d", (int)m.items.size());
		text(F_ONEST, cnt + "     − " + tr("Меню"), W - 40, 30 - vPos, 16, MUTED, Align::Right);
		for (size_t k = 0; k < sec.size(); k++) {
			auto& [name, refs] = sec[k];
			bool vis = y < H && y + rowH > 0;
			if (vis) text(F_ONEST_B, name, X0, y + 20, 22, TEXT);
			Row& rw = rows[(int)k];
			rw.left = X0, rw.right = W - 40, rw.y = y, rw.h = rowH;
			float x = X0 - rw.pos, cy = y + 46;
			for (int r : refs) {
				const LibEntry& e = m.items[r];
				std::string id = "k" + std::to_string(k) + ":" + e.path;
				bool on = is(id);
				float w = on ? open : cw;
				if (vis && x < W && x + w > 80) {
					if (on) {
						G.fillRR(x, cy, open, ch, 12, CARD);
						card(e, x + cw + 22, cy, open - cw - 44, ch);
					}
					cover(e, x, cy, cw, ch, 10);
					if (!on && e.reading()) progress(x + 10, cy + ch - 14, cw - 20, e.pct);
					if (e.fav) {
						G.circle(x + cw - 22, cy + 22, 14, rgba(12, 13, 18, 220));
						star(x + cw - 22, cy + 22, 9.5f, C("#ffd25a"));
					}
					if (!on && e.done) {
						G.circle(x + 22, cy + 22, 14, rgba(12, 13, 18, 220));
						check(x + 22, cy + 22, 14, 2.6f, C("#8fe0ab"));
					}
					if (on) G.strokeRR(x - 2, cy - 2, open + 4, ch + 4, 13, WHITE, 4);
				}
				// the box of a closed card, so that rows line up while cards open and close
				box(id, r, x, cy, w, ch, Read, (int)k, true);
				x += w + 16;
			}
			rw.max = std::max(0.f, x + rw.pos - 16 - (W - 40));
			y += rowH;
		}
		G.unclip();
		vMax = std::max(0.f, y + vPos - (H - 20));
	}

	void card(const LibEntry& e, float x, float y, float w, float h) {
		auto ls = wrap(F_ONEST_B, e.title, 26, w, 2);
		float ty = y + 18;
		for (auto& l : ls) text(F_ONEST_B, l, x, ty + 16, 26, TEXT), ty += 31;
		ty += 4;
		std::string a = e.book ? e.author : e.where(), b = e.book ? (e.reading() ? trf("прочитано %s", e.status().c_str()) : e.status()) : e.started && e.total > 1 ? e.status() : "";
		if (a.empty()) std::swap(a, b);
		text(F_ONEST, fit(F_ONEST, a, 17, w), x, ty + 11, 17, C("#cfd4df"));
		if (!b.empty() && a != b) text(F_ONEST, fit(F_ONEST, b, 17, w), x, ty + 34, 17, C("#cfd4df"));
		progress(x, y + h - 80, w, e.pct);
		white(verb(e), x, y + h - 64, 46, 17, false);
	}
};
} // namespace

std::unique_ptr<SkinUi> makeCinema() { return std::make_unique<Cinema>(); }
