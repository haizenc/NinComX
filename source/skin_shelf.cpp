// "Shelf": a green wall with wooden shelves; comics face out, books by their spines.
#include "skin_draw.h"
#include <algorithm>
#include <cmath>

namespace {
using namespace sk;
const Color WALL = C("#12352c"), TEXT = C("#f3f1e8"), SOFT = C("#cfddd5"), MUTED = C("#b9cdc3"), GOLD = C("#ffc94a"), DARK = C("#17231e"), RED = C("#e9583a"),
            WOOD = C("#b9783f"), WOOD2 = C("#7c4c25"), PLATE = C("#f3f1e8");

struct Spine {
	int ref, face, px;
	float w, h;
	std::vector<std::string> lines;
	Color bg, fg;
};

class Shelf : public SkinUi {
	Color ink() const override { return TEXT; }
	Color dim() const override { return MUTED; }
	int font(bool b) const override { return b ? F_MANROPE_B : F_MANROPE; }

	void frame(float W, float H) override {
		G.fillRect(0, 0, W, H, WALL);
		header(W);
		footer(W, H);
	}

	void header(float W) {
		text(F_MANROPE_B, "NinComX", 48, 32, 20, TEXT);
		static const char* names[] = {"Главная", "Комиксы", "Книги"};
		float x = 48 + width(F_MANROPE_B, "NinComX", 20) + 44;
		for (int i = 0; i < 3; i++) {
			bool on = i == m.tab;
			float w = width(F_MANROPE_B, tr(names[i]), 17);
			text(on ? F_MANROPE_B : F_MANROPE, tr(names[i]), x, 32, 17, on ? GOLD : MUTED);
			tabs[i] = {x - 16, w + 32};
			x += w + 36;
		}
		// today's goal and the streak
		time_t now = time(nullptr);
		int goal = dailyGoal(), today = pagesOnDay(now), run = readingStreak();
		std::string a = goal ? trf("%d из %d страниц", today, goal) : trf("%d стр.", today), b = trf("дней подряд: %d", run);
		float rx = W - 48;
		if (run > 1) {
			rx -= width(F_MANROPE, b, 16);
			text(F_MANROPE, b, rx, 32, 16, MUTED);
			rx -= 28;
		}
		rx -= width(F_MANROPE_B, a, 16);
		text(F_MANROPE_B, a, rx, 32, 16, TEXT);
		std::string t = std::string(tr("Сегодня")) + " ";
		text(F_MANROPE, t, rx - width(F_MANROPE, t, 16), 32, 16, MUTED);
		statX = rx - width(F_MANROPE, t, 16);
	}

	void footer(float W, float H) {
		(void)W;
		float x = 48, cy = H - 26;
		std::pair<const char*, const char*> h[] = {{"A", "Читать"}, {"X", "Настройки"}, {"−", "Меню"}, {"L R", "Вкладки"}, {"Y", "Поворот экрана"}, {"+", "Выход"}};
		for (auto& [k, l] : h) {
			x += text(F_MANROPE_B, k, x, cy, 16, TEXT) + 6;
			x += text(F_MANROPE, tr(l), x, cy, 16, MUTED) + 30;
		}
	}

	void navBoxes(float W) {
		for (int i = 0; i < 3; i++) box("tab" + std::to_string(i), -1, tabs[i].first, 8, tabs[i].second, 48, Tab0 + i);
		box("stat", -1, statX - 8, 8, W - 40 - statX, 48, Statistics);
	}

	void wood(float y, float W) {
		G.fillRect(0, y, W, 10, WOOD);
		G.fillRect(0, y + 10, W, 6, WOOD2);
	}

	void scrollbar(float W, float y, float h, float view, float total) {
		if (total <= view + 1) return;
		G.fillRR(W - 22, y, 6, h, 3, C("#1c4a3e"));
		float th = std::max(40.f, h * view / total);
		G.fillRR(W - 22, y + (h - th) * (vMax > 0 ? vPos / vMax : 0), 6, th, 3, MUTED);
	}

	/** Size, typeface and colours of a spine; the same book always looks the same. */
	Spine spine(int r, float maxH) {
		const LibEntry& e = m.items[r];
		uint32_t h = hash(e.path);
		static const int faces[] = {F_OSWALD, F_SERIF, F_MANROPE_B};
		Spine s;
		s.ref = r;
		s.face = faces[h % 3];
		s.px = s.face == F_MANROPE_B ? 15 : s.face == F_SERIF ? 16 : 17;
		s.h = std::round(maxH - 6 - (float)((h >> 4) % 5) * maxH * 0.035f);
		std::string t = e.title;
		if (!e.book && t.empty()) t = "?";
		float room = s.h - 22 - (e.done ? 20 : 0);
		if (width(s.face, t, s.px) <= room) {
			s.lines = {t};
			s.w = (s.face == F_MANROPE_B ? 34 : 42) + (float)((h >> 8) % 4) * 4;
		} else {
			s.lines = wrap(s.face, t, s.px, room, 2);
			s.w = s.lines.size() > 1 ? 58 : 46;
		}
		s.bg = tone(e);
		// a spine as dark as the wall would vanish
		float d = std::abs(s.bg.r - WALL.r) + std::abs(s.bg.g - WALL.g) + std::abs(s.bg.b - WALL.b);
		if (d < 60) s.bg = mix(s.bg, C("#ffffff"), 0.16f);
		s.fg = inkOn(s.bg);
		return s;
	}

	void drawSpine(const Spine& s, float x, float bottom, bool on) {
		const LibEntry& e = m.items[s.ref];
		float y = bottom - s.h - (on ? 8 : 0);
		G.fillRR(x, y, s.w, s.h, 3, s.bg);
		G.fillRect(x, y + s.h - 4, s.w, 4, s.bg);
		G.fillRect(x, y + 3, 2, s.h - 3, rgba(255, 255, 255, 34));
		float cy = y + s.h / 2 - (e.done ? 10 : 0), lh = s.px * 1.2f, x0 = x + s.w / 2 - lh * (s.lines.size() - 1) / 2;
		G.face = s.face;
		for (size_t i = 0; i < s.lines.size(); i++) G.textUp(s.lines[i], x0 + i * lh, cy, s.px, s.fg);
		G.face = F_SYS;
		if (e.done) check(x + s.w / 2, y + s.h - 14, 13, 2.6f, s.fg);
		if (e.reading()) ribbon(x + s.w - 18, y - 9, 12, 32, luma(s.bg) > 0.1f && s.bg.r > 170 && s.bg.g < 130 ? GOLD : RED);
		if (on) G.strokeRR(x, y, s.w, s.h, 4, GOLD, 4);
	}

	/** A cover with its page edges, bookmark and marks. */
	void face(int r, float x, float y, float w, float h, bool on, bool edges) {
		const LibEntry& e = m.items[r];
		if (edges)
			for (int i = 0; i < 4; i++) G.fillRect(x + w + i * 2, y + 6, 1.5f, h - 6, i % 2 ? C("#9c9a86") : C("#e9e4d2"));
		cover(e, x, y, w, h);
		if (e.fav) {
			G.circle(x + 23, y + 23, 15, C("#0f1f1a"));
			star(x + 23, y + 23, 10, GOLD);
		}
		if (e.done) {
			const char* t = tr("прочитано");
			float tw = width(F_MANROPE_B, t, 14) + 24;
			G.fillRR(x + w - tw - 8, y + h - 38, tw, 30, 15, C("#0f1f1a"));
			text(F_MANROPE_B, t, x + w - 8 - tw / 2, y + h - 23, 14, C("#8fe0ab"), Align::Center);
		} else if (e.reading()) {
			Color t = tone(e);
			ribbon(x + w - 34, y - 8, 20, 28 + e.pct * h * 0.7f, t.r > 190 && t.g > 140 && t.b < 140 ? RED : GOLD);
		}
		if (on) G.strokeRR(x - 2, y - 2, w + 4, h + 4, 2, GOLD, 4);
	}

	void paint(float W, float H) override {
		G.fillRect(0, 0, W, H, WALL);
		if (m.tab == 0) home(W, H);
		else if (m.tab == 1) comics(W, H);
		else books(W, H);
		G.fillRect(0, 0, W, 64, WALL);
		if (m.tab) G.fillRect(0, H - 52, W, 52, WALL);
		header(W);
		footer(W, H);
		navBoxes(W);
	}

	void home(float W, float H) {
		// a comic and a book that are being read stand on the upper shelf
		auto now = readingNow(m.items), all = latest(m.items);
		std::vector<int> top;
		for (bool book : {false, true})
			for (int r : now)
				if (m.items[r].book == book) {
					top.push_back(r);
					break;
				}
		for (auto* v : {&now, &all})
			for (int r : *v)
				if (top.size() < 2 && std::find(top.begin(), top.end(), r) == top.end()) top.push_back(r);
		if (top.size() == 2 && m.items[top[1]].t > m.items[top[0]].t) std::swap(top[0], top[1]);
		const float sy = 368;
		wood(sy, W);
		if (!top.empty()) {
			int r = top[0];
			const LibEntry& e = m.items[r];
			std::string id = "top0";
			bool on = is(id);
			float y = sy - 280 - (on ? 4 : 0);
			face(r, 48, y, 200, 280, on, false);
			box(id, r, 48, sy - 280, 200, 280);
			auto ls = wrap(F_MANROPE_B, e.title, 34, 350, 2);
			float ty = sy - 20 - 52 - 10 - 48 - 10 - ls.size() * 38;
			for (auto& l : ls) text(F_MANROPE_B, l, 276, ty + 19, 34, TEXT), ty += 38;
			ty += 10;
			std::string a = e.book ? e.author : e.chapter, b = e.book || !e.started ? e.status() : trf("Страница %d из %d", e.page + 1, std::max(1, e.pages));
			if (a.empty()) a = e.status(), b = e.status() == b ? "" : b;
			text(F_MANROPE, fit(F_MANROPE, a, 17, 350), 276, ty + 12, 17, SOFT);
			text(F_MANROPE, fit(F_MANROPE, b, 17, 350), 276, ty + 36, 17, SOFT);
			button(F_MANROPE_B, verb(e), 276, sy - 72, 52, 6, 18, on ? GOLD : C("#1c4a3e"), on ? DARK : TEXT, on);
		}
		if (top.size() > 1) {
			int r = top[1];
			const LibEntry& e = m.items[r];
			bool on = is("top1");
			float x = 664;
			face(r, x, sy - 224 - (on ? 4 : 0), 160, 224, on, false);
			box("top1", r, x, sy - 224, 160, 224);
			float mw = W - 48 - (x + 184);
			auto ls = wrap(F_MANROPE_B, e.title, 24, mw, 3);
			float ty = sy - 22 - (on ? 60 : 0) - 50 - ls.size() * 28;
			for (auto& l : ls) text(F_MANROPE_B, l, x + 184, ty + 14, 24, TEXT), ty += 28;
			ty += 4;
			std::string a = e.book ? e.author : e.chapter;
			if (!a.empty()) text(F_MANROPE, fit(F_MANROPE, a, 16, mw), x + 184, ty + 12, 16, SOFT), ty += 23;
			text(F_MANROPE, fit(F_MANROPE, e.book || !e.started ? e.status() : trf("Страница %d из %d", e.page + 1, std::max(1, e.pages)), 16, mw), x + 184, ty + 12, 16, SOFT);
			if (on) button(F_MANROPE_B, verb(e), x + 184, sy - 68, 48, 6, 17, GOLD, DARK);
		}
		// the library below, spine by spine
		const float by = 652;
		wood(by, W);
		Row& rw = rows[0];
		rw.left = 48, rw.right = W - 48, rw.y = 390, rw.h = 270;
		float x = 48 - rw.pos;
		float selX = 0, selW = 0;
		int selR = -1;
		G.clip(0, 384, W, by - 384);
		for (int r : all) {
			std::string id = "s:" + m.items[r].path;
			Spine s = spine(r, 238);
			if (x < W && x + s.w > -4) {
				drawSpine(s, x, by, is(id));
				if (is(id)) selX = x, selW = s.w, selR = r;
			}
			box(id, r, x, by - 238, s.w, 238, Read, 0);
			x += s.w + 3;
		}
		G.unclip();
		rw.max = std::max(0.f, x + rw.pos - 3 - (W - 48));
		if (selR >= 0) {
			std::string t = m.items[selR].title;
			t = fit(F_MANROPE_B, t, 15, 520);
			float pw = width(F_MANROPE_B, t, 15) + 22, px = std::clamp(selX + selW / 2 - pw / 2, 48.f, W - 48 - pw);
			G.fillRR(px, by, pw, 28, 5, GOLD);
			text(F_MANROPE_B, t, px + 11, by + 14, 15, DARK);
		}
	}

	void comics(float W, float H) {
		const float vh = H - 52, y0 = 100, rowH = 284, cw = 152, ch = 212, step = (W - 96 - 160) / 6;
		vTop = y0 - 6, vBottom = vh;
		// the series read last leads the first shelf, unless something is searched for
		int lead = -1;
		if (m.query.empty())
			for (size_t i = 0; i < m.items.size(); i++)
				if (m.items[i].reading() && (lead < 0 || m.items[i].t > m.items[lead].t)) lead = (int)i;
		std::vector<int> rest;
		for (size_t i = 0; i < m.items.size(); i++)
			if ((int)i != lead) rest.push_back((int)i);
		int first = lead >= 0 ? 4 : 7, n = (int)rest.size();
		int rowsN = n <= first ? 1 : 1 + (n - first + 6) / 7;
		G.clip(0, 64, W, vh - 64);
		float ty = 82 - vPos;
		std::string cnt = trf("Серий: %d", (int)m.items.size());
		float cx = 48 + text(F_MANROPE_B, cnt, 48, ty, 16, TEXT);
		text(F_MANROPE, ", " + m.order, cx, ty, 16, MUTED);
		for (int k = 0; k < rowsN; k++) {
			float base = y0 + k * rowH + 236 - vPos;
			if (base > -80 && base < H + 260) wood(base, W);
			if (k == 0 && lead >= 0) {
				const LibEntry& e = m.items[lead];
				bool on = is("lead");
				face(lead, 48, base - 224 - (on ? 4 : 0), 160, 224, on, false);
				box("lead", lead, 48, base - 226, 160, 226 + 50, Read, -1, true);
				auto ls = wrap(F_MANROPE_B, e.title, 30, 320, 2);
				float t = base - 16 - 48 - 9 - 46 - 9 - ls.size() * 34;
				for (auto& l : ls) text(F_MANROPE_B, l, 224, t + 17, 30, TEXT), t += 34;
				t += 9;
				std::string a = e.chapter.empty() ? e.status() : e.chapter, b = trf("Страница %d из %d", e.page + 1, std::max(1, e.pages));
				text(F_MANROPE, fit(F_MANROPE, a, 16, 320), 224, t + 11, 16, SOFT);
				text(F_MANROPE, fit(F_MANROPE, b, 16, 320), 224, t + 34, 16, SOFT);
				button(F_MANROPE_B, verb(e), 224, base - 64, 48, 6, 17, on ? GOLD : C("#1c4a3e"), on ? DARK : TEXT, on);
			}
			int from = k == 0 ? 0 : first + (k - 1) * 7, cnt7 = k == 0 ? first : 7;
			for (int j = 0; j < cnt7 && from + j < n; j++) {
				int r = rest[from + j];
				const LibEntry& e = m.items[r];
				float x = 48 + (7 - cnt7 + j) * step;
				std::string id = "c:" + e.path;
				bool on = is(id);
				box(id, r, x, base - ch - 12, 160, ch + 12 + 50, Read, -1, true);
				if (base < 0 || base - ch > H) continue;
				face(r, x, base - ch - (on ? 6 : 0), cw, ch, on, true);
				// the plate on the shelf
				Color pb = on ? GOLD : PLATE;
				G.fillRR(x, base, 160, 48, 5, pb);
				G.fillRect(x, base, 160, 8, pb);
				text(F_MANROPE_B, fit(F_MANROPE_B, e.title, 15, 144), x + 9, base + 15, 15, DARK);
				text(F_MANROPE, fit(F_MANROPE, e.status(), 13, 144), x + 9, base + 34, 13, C("#3b463f"));
			}
		}
		G.unclip();
		vMax = std::max(0.f, y0 + rowsN * rowH - vh);
		scrollbar(W, 72, H - 132, vh - 64, y0 + rowsN * rowH - 64);
	}

	void books(float W, float H) {
		const float topH = 200, vh = H - 52, rowH = 202, y0 = 64 + topH;
		// the chosen book shows its cover above the shelves
		int r = ref >= 0 && ref < (int)m.items.size() ? ref : 0;
		const LibEntry& e = m.items[r];
		// spines line by line; books of one author (or series) stand together under a plate
		bool byGroup = m.sort == "author" || m.sort == "series";
		std::vector<Shelfful> gs;
		if (byGroup) gs = grouped(m.items, m.sort == "series");
		else {
			Shelfful g;
			for (size_t i = 0; i < m.items.size(); i++) g.refs.push_back((int)i);
			gs.push_back(g);
		}
		struct Piece {
			std::string name;
			std::vector<Spine> s;
			float w = 0;
		};
		std::vector<std::vector<Piece>> line(1);
		const float full = W - 96;
		float used = 0;
		for (auto& g : gs) {
			float plate = g.name.empty() ? 0 : width(F_MANROPE_B, g.name, 14) + 18;
			Piece p;
			p.name = g.name;
			for (int b : g.refs) {
				Spine s = spine(b, 164);
				float gap = line.back().empty() ? 0 : 32;
				float need = std::max(plate, p.w + s.w);
				if (used + gap + need > full && !(p.s.empty() && line.back().empty())) {
					// the rest of the group goes on to the next shelf
					if (!p.s.empty()) line.back().push_back(p);
					p.s.clear();
					p.w = 0;
					line.emplace_back();
					used = 0;
				}
				p.w += s.w + 3;
				p.s.push_back(std::move(s));
			}
			if (!p.s.empty()) {
				p.w -= 3;
				used += (line.back().empty() ? 0 : 32) + std::max(plate, p.w);
				line.back().push_back(p);
			}
		}
		vTop = y0, vBottom = vh;
		G.clip(0, y0, W, vh - y0);
		for (size_t k = 0; k < line.size(); k++) {
			float base = y0 + k * rowH + 174 - vPos;
			bool vis = base > y0 - 40 && base - 180 < vh;
			if (vis) wood(base, W);
			// full shelves are spread over the whole width
			float sum = 0;
			for (auto& p : line[k]) sum += std::max(p.w, p.name.empty() ? 0.f : width(F_MANROPE_B, p.name, 14) + 18);
			float gap = line[k].size() > 1 ? std::min(k + 1 == line.size() ? 32.f : 90.f, (full - sum) / (line[k].size() - 1)) : 0, x = 48;
			for (auto& p : line[k]) {
				float sx = x;
				for (auto& s : p.s) {
					std::string id = "b:" + m.items[s.ref].path;
					if (vis) drawSpine(s, sx, base, is(id));
					box(id, s.ref, sx, base - 172, s.w, 172 + 28, Read, -1, true);
					sx += s.w + 3;
				}
				float pw = 0;
				if (!p.name.empty()) {
					pw = width(F_MANROPE_B, p.name, 14) + 18;
					if (vis) {
						G.fillRR(x, base, pw, 24, 4, PLATE);
						G.fillRect(x, base, pw, 6, PLATE);
						text(F_MANROPE_B, p.name, x + 9, base + 12, 14, DARK);
					}
				}
				x += std::max(p.w, pw) + gap;
			}
		}
		G.unclip();
		vMax = std::max(0.f, line.size() * rowH - (vh - y0));
		scrollbar(W, y0 + 8, vh - y0 - 16, vh - y0, line.size() * rowH);
		// preview
		G.fillRect(0, 64, W, topH - 14, WALL);
		float by = 64 + topH - 14;
		cover(e, 48, by - 174, 124, 174);
		float tx = 196, mw = 760;
		text(F_MANROPE_B, fit(F_MANROPE_B, e.title, 32, mw), tx, by - 148, 32, TEXT);
		std::string l1 = e.author.empty() ? e.series : e.author, l2 = e.reading() ? trf("прочитано %s", e.status().c_str()) : e.status();
		if (!e.series.empty() && !e.author.empty()) l1 += ", " + e.series;
		if (e.want && !e.started) l2 = tr("хочу прочитать");
		if (l1.empty()) l1 = l2, l2 = "";
		text(F_MANROPE, fit(F_MANROPE, l1, 17, mw), tx, by - 113, 17, SOFT);
		text(F_MANROPE, l2, tx, by - 88, 17, SOFT);
		button(F_MANROPE_B, verb(e), tx, by - 62, 48, 6, 17, GOLD, DARK);
		G.fillRect(0, by, W, 9, WOOD);
		G.fillRect(0, by + 9, W, 5, WOOD2);
		std::string cnt = trf("Книг: %d", (int)m.items.size()), ord = ", " + m.order;
		float ox = W - 48 - width(F_MANROPE, ord, 16);
		text(F_MANROPE, ord, ox, 84, 16, MUTED);
		text(F_MANROPE_B, cnt, ox, 84, 16, TEXT, Align::Right);
	}

	std::pair<float, float> tabs[3];
	float statX = 0;
};
} // namespace

std::unique_ptr<SkinUi> makeShelf() { return std::make_unique<Shelf>(); }
