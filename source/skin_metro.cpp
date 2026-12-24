// "Metro": every title is a line of a metro map, its chapters are the stations.
#include "skin_draw.h"
#include <algorithm>
#include <cmath>

namespace {
using namespace sk;
const Color INK = C("#15171c"), MUTED = C("#535a66"), PAPER = C("#ffffff"), SIDE = C("#eef1f4"), RED = C("#d8232a"), PALE = C("#c9cfd6"), MARK = C("#ffe45c");
const char* const LINES[] = {"#d8232a", "#0b6bb8", "#00834f", "#d86a00", "#8a4799", "#007fa3", "#85552f", "#c2185b", "#5a6b00"};
constexpr float SW = 204;
enum Stop { Past, Here, Ahead };

Color lineOf(int i) { return C(LINES[((i % 9) + 9) % 9]); }

void station(float x, float y, Color c, Stop s, float r = 9) {
	if (s == Past) G.circle(x, y, r + 1.5f, PAPER), G.circle(x, y, r - 1.5f, c);
	else if (s == Here) G.circle(x, y, r + 10, INK), G.circle(x, y, r + 3.5f, PAPER), G.circle(x, y, r - 3, c);
	else G.circle(x, y, r + 1, c), G.circle(x, y, r - 3, PAPER);
}

class Metro : public SkinUi {
	Color ink() const override { return INK; }
	Color dim() const override { return MUTED; }
	int font(bool b) const override { return b ? F_GOLOS_B : F_GOLOS; }

	void frame(float W, float H) override {
		G.fillRect(0, 0, W, H, PAPER);
		side(H);
	}

	/** The navigation is a line with four stations. */
	void side(float H) {
		G.fillRect(0, 0, SW, H, SIDE);
		G.fillRect(35, 0, 10, 344, INK);
		static const struct {
			const char* name;
			int act;
		} R[] = {{"Главная", Tab0}, {"Комиксы", Tab1}, {"Книги", Tab2}, {"Настройки", Settings}};
		for (int i = 0; i < 4; i++) {
			float cy = 92 + i * 84;
			bool here = R[i].act == Tab0 + m.tab, on = is("nav" + std::to_string(i));
			if (on) G.fillRR(68, cy - 24, SW - 78, 48, 10, MARK);
			if (here) G.circle(40, cy, 19, INK), G.circle(40, cy, 10, RED);
			else G.circle(40, cy, 13, INK), G.circle(40, cy, 7, PAPER);
			int px = here ? 21 : 18;
			text(here ? F_GOLOS_B : F_GOLOS, fit(F_GOLOS_B, tr(R[i].name), px, SW - 90), 80, cy, px, here || on ? INK : MUTED);
			box("nav" + std::to_string(i), -1, 0, cy - 26, SW, 52, R[i].act);
		}
		std::pair<const char*, const char*> h[] = {{"A", "Читать"}, {"−", "Меню"}, {"L R", "Раздел"}, {"Y", "Поворот"}, {"+", "Выход"}};
		float y = H - 152;
		for (auto& [k, l] : h) {
			text(F_GOLOS_B, k, 28, y, 16, INK);
			text(F_GOLOS, tr(l), 68, y, 16, MUTED);
			y += 29;
		}
	}

	void paint(float W, float H) override {
		G.fillRect(0, 0, W, H, PAPER);
		if (m.tab == 0) home(W, H);
		else if (m.tab == 1) comics(W, H);
		else books(W, H);
		side(H);
	}

	void home(float W, float H) {
		(void)H;
		const float cx = 742, cy = 360, R = 104;
		auto now = readingNow(m.items), all = latest(m.items);
		std::vector<int> list = now;
		for (int r : all)
			if (list.size() < 4 && std::find(list.begin(), list.end(), r) == list.end()) list.push_back(r);
		if (list.size() > 4) list.resize(4);
		// top right, top left, bottom left, bottom right
		static const int SX[] = {1, -1, -1, 1}, SY[] = {-1, -1, 1, 1};
		for (size_t i = 0; i < list.size(); i++) {
			const LibEntry& e = m.items[list[i]];
			std::string id = "h:" + e.path;
			bool on = is(id);
			int sx = SX[i], sy = SY[i];
			// colours of lines that meet must differ: by place, not by title
			static const int CI[] = {0, 1, 4, 2};
			Color c = lineOf(CI[i]);
			float x0 = cx + sx * 74, y0 = cy + sy * 74, y = sy < 0 ? 206 : 524, dx = std::fabs(y0 - y), xa = x0 + sx * dx, xe = sx > 0 ? W - 30 : 234;
			G.path({{x0, y0}, {xa, y}, {xe, y}}, on ? 16 : 12, c);
			float a = sx > 0 ? 946 : 258, b = sx > 0 ? 1226 : 538;
			if (!e.book && e.total > 1) {
				// five chapters around the current one
				int n = std::min(5, e.total), here = std::max(1, e.cur), from = std::clamp(here - 2, 1, e.total - n + 1);
				for (int k = 0; k < n; k++) {
					float x = n > 1 ? a + (b - a) * k / (n - 1) : a;
					int ch = from + k;
					Stop s = !e.started ? Ahead : e.done || ch < here ? Past : ch == here ? Here : Ahead;
					station(x, y, c, s, on ? 10 : 9);
					text(s == Here ? F_GOLOS_B : F_GOLOS, std::to_string(ch), x, y + 36, s == Here ? 18 : 16, s == Ahead ? MUTED : INK, Align::Center);
				}
			} else {
				// a book or a single file: quarters of the way
				for (int k = 0; k <= 4; k++) {
					float x = a + (b - a) * k / 4;
					if (!e.started || std::fabs(e.pct - k / 4.f) > 0.06f) station(x, y, c, e.done || (e.started && e.pct >= k / 4.f) ? Past : Ahead, 8);
					text(F_GOLOS, std::to_string(k * 25) + "%", x, y + 36, 16, e.started && e.pct >= k / 4.f ? INK : MUTED, Align::Center);
				}
				if (e.reading()) station(a + (b - a) * e.pct, y, c, Here, on ? 10 : 9);
			}
			float x = a - 12, top = y - 150;
			cover(e, x, top, 82, 115);
			if (on) G.strokeRR(x - 2, top - 2, 86, 119, 3, INK, 4);
			float mw = (sx > 0 ? W - 24 : 560) - (x + 98);
			auto ls = wrap(F_GOLOS_B, e.title, 23, mw, 2);
			std::string s1 = e.book ? e.author : e.chapter.empty() ? e.status() : e.chapter, s2 = e.book || !e.started ? e.status() : trf("страница %d из %d", e.page + 1, std::max(1, e.pages));
			if (s1.empty() || s1 == s2) s1 = s2, s2 = "";
			float ty = top + 113 - (s2.empty() ? 21 : 42) - 6 - ls.size() * 26;
			for (auto& l : ls) text(F_GOLOS_B, l, x + 98, ty + 13, 23, INK), ty += 26;
			ty += 6;
			text(F_GOLOS, fit(F_GOLOS, s1, 16, mw), x + 98, ty + 10, 16, MUTED);
			if (!s2.empty()) text(F_GOLOS, fit(F_GOLOS, s2, 16, mw), x + 98, ty + 31, 16, MUTED);
			if (on) button(F_GOLOS_B, verb(e), a - 12, y + 60, 50, 25, 18, RED, PAPER);
			box(id, list[i], a - 24, top - 6, b - a + 48, 150 + 60);
		}
		// the ring line is the goal of the day
		int goal = dailyGoal(), today = pagesOnDay(time(nullptr));
		float f = goal ? std::min(1.f, today / (float)goal) : 0;
		G.circle(cx, cy, R + 7, PAPER);
		G.arc(cx, cy, R, 16, 0, 1, PALE);
		if (f > 0) G.arc(cx, cy, R, 16, 0, f, lineOf(6));
		int dots = goal ? std::clamp(goal, 8, 24) : 20;
		for (int i = 0; i < dots; i++) {
			float t = 2 * (float)M_PI * (i + 0.5f) / dots;
			G.circle(cx + R * std::sin(t), cy - R * std::cos(t), 4, PAPER);
		}
		if (is("stat")) G.circle(cx, cy, R - 14, MARK);
		text(F_GOLOS_B, std::to_string(today), cx, cy - 26, 52, INK, Align::Center);
		text(F_GOLOS, goal ? trf("из %d страниц", goal) : std::string(tr("страниц")), cx, cy + 18, 16, MUTED, Align::Center);
		text(F_GOLOS, tr("сегодня"), cx, cy + 39, 16, MUTED, Align::Center);
		box("stat", -1, cx - 76, cy - 76, 152, 152, Statistics);
		// legend
		float x = 246, y = 676;
		std::pair<Stop, const char*> lg[] = {{Past, "прочитано"}, {Here, "вы здесь"}, {Ahead, "впереди"}};
		for (auto& [s, l] : lg) {
			station(x + 20, y, RED, s);
			x += 48 + text(F_GOLOS, tr(l), x + 48, y, 16, MUTED) + 28;
		}
		if (int run = readingStreak(); run > 1) text(F_GOLOS, trf("дней подряд: %d", run), W - 30, y, 16, MUTED, Align::Right);
	}

	void comics(float W, float H) {
		const float y0 = 60, rh = 82, a = 650, b = W - 54;
		vTop = y0, vBottom = H - 4;
		G.clip(SW, 0, W - SW, H);
		float cw = text(F_GOLOS_B, trf("Серий: %d", (int)m.items.size()), 238, 30 - vPos, 17, INK);
		text(F_GOLOS, ", " + m.order, 238 + cw, 30 - vPos, 17, MUTED);
		for (size_t i = 0; i < m.items.size(); i++) {
			const LibEntry& e = m.items[i];
			std::string id = "c:" + e.path;
			bool on = is(id);
			float y = y0 + i * rh - vPos, my = y + rh / 2;
			box(id, (int)i, SW + 20, y + 3, W - SW - 40, rh - 6, Read, -1, true);
			if (y > H || y + rh < 0) continue;
			Color c = lineOf(e.rank), under = on ? MARK : PAPER;
			if (on) G.fillRR(SW + 20, y + 3, W - SW - 40, rh - 6, 14, MARK);
			cover(e, 238, y + 9, 46, 64);
			text(F_GOLOS_B, fit(F_GOLOS_B, e.title, 21, 300), 302, my - 11, 21, INK);
			float sx = 302;
			if (e.fav) star(sx + 8, my + 16, 8.5f, on ? INK : C("#d86a00")), sx += 24;
			text(F_GOLOS, fit(F_GOLOS, e.status(), 16, 290), sx, my + 16, 16, on ? INK : MUTED);
			int n = e.total > 1 ? std::min(e.total, 16) : 5;
			float at = e.total > 1 ? (std::max(1, e.cur) - 1) / (float)(e.total - 1) : e.pct, xn = a + (b - a) * at;
			G.fillRect(a, my - 5, b - a, 10, mix(under, c, 0.34f));
			if (e.done) G.fillRect(a, my - 5, b - a, 10, c);
			else if (e.started) G.fillRect(a, my - 5, xn - a, 10, c);
			for (int k = 0; k < n; k++) {
				float x = a + (b - a) * k / (n - 1);
				if (e.reading() && std::fabs(x - xn) < 22) continue;
				G.circle(x, my, 6.5f, c);
				G.circle(x, my, 3.5f, e.done || (e.started && x < xn) ? mix(c, PAPER, 0.85f) : PAPER);
			}
			if (e.reading()) station(xn, my, c, Here, 7);
		}
		G.unclip();
		vMax = std::max(0.f, y0 + m.items.size() * rh - (H - 4));
	}

	void books(float W, float H) {
		// an author (or a series) is a line, a book is a station
		bool bySeries = m.sort == "series";
		auto gs = grouped(m.items, bySeries);
		// neighbours in the alphabet get different colours
		std::map<std::string, int> colour;
		for (size_t i = 0; i < gs.size(); i++) colour[gs[i].name] = (int)i;
		// lines with a book that is being read come first
		std::stable_sort(gs.begin(), gs.end(), [&](const Shelfful& x, const Shelfful& y) {
			auto last = [&](const Shelfful& g) {
				double t = 0;
				for (int r : g.refs)
					if (m.items[r].reading()) t = std::max(t, m.items[r].t);
				return t;
			};
			return last(x) > last(y);
		});
		const float rh = 128, y0 = 48, x0 = 500, dx = 120;
		vTop = y0, vBottom = H - 6;
		G.clip(SW, 0, W - SW, H);
		text(F_GOLOS_B, trf("Книг: %d", (int)m.items.size()), W - 24, 26 - vPos, 17, INK, Align::Right);
		if (m.filtered || !m.query.empty()) text(F_GOLOS, m.query.empty() ? m.order : std::string(tr("поиск «")) + m.query + "»", 238, 26 - vPos, 17, MUTED);
		for (size_t k = 0; k < gs.size(); k++) {
			auto& g = gs[k];
			float y = y0 + k * rh + 66 - vPos;
			bool vis = y > -80 && y < H + 80;
			Color c = lineOf(colour[g.name]);
			Row& rw = rows[(int)k];
			rw.left = x0 - 70, rw.right = W - 20, rw.y = y - 64, rw.h = rh;
			int n = (int)g.refs.size();
			float end = x0 + dx * (n - 1);
			rw.max = std::max(0.f, end + 60 - (W - 20));
			if (vis) {
				float l = x0 - 30 - rw.pos, r = end + 26 - rw.pos;
				G.clip(410, 0, W - 410, H);
				G.fillRect(l, y - 6, r - l, 12, c);
				G.fillRect(l - 6, y - 13, 12, 26, c);
			}
			for (int j = 0; j < n; j++) {
				const LibEntry& e = m.items[g.refs[j]];
				std::string id = "b:" + e.path;
				bool on = is(id), up = j % 2 == 0;
				float x = x0 + dx * j - rw.pos;
				box(id, g.refs[j], x - 58, y - 60, 116, 120, Read, (int)k, true);
				if (!vis || x < 380 || x > W + 100) continue;
				station(x, y, c, e.done ? Past : e.reading() ? Here : Ahead, 10);
				int f = on ? F_GOLOS_B : F_GOLOS;
				// names stand by turns above and below, so each has the room of two
				std::string t = e.title, tail = e.reading() ? ", " + e.status() : "";
				t = fit(f, t, 17, (n > 1 ? dx * 2 - 18 : 420) - width(f, tail, 17)) + tail;
				float w = width(f, t, 17), ly = up ? y - 30 - (e.reading() ? 7 : 0) : y + 32 + (e.reading() ? 7 : 0);
				float lx = std::clamp(x, 414 + w / 2, std::max(414 + w / 2, W - 16 - w / 2));
				if (on) G.fillRR(lx - w / 2 - 10, ly - 14, w + 20, 28, 8, MARK);
				text(f, t, lx, ly, 17, INK, Align::Center);
				bookTone(e);
			}
			if (vis) {
				G.clip(SW, 0, W - SW, H);
				lines(F_GOLOS_B, g.name, 238, y - (wrap(F_GOLOS_B, g.name, 20, 164, 2).size() > 1 ? 24 : 12), 20, 24, 164, 2, c);
			}
		}
		G.unclip();
		vMax = std::max(0.f, y0 + gs.size() * rh - (H - 6));
	}

	/** Asks for the title and the author of a book that was not opened yet. */
	void bookTone(const LibEntry& e) { tone(e); }
};
} // namespace

std::unique_ptr<SkinUi> makeMetro() { return std::make_unique<Metro>(); }
