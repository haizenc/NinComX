// "Quest": the menu of an old role-playing game; the reader is the hero.
#include "skin_draw.h"
#include <algorithm>
#include <cmath>

namespace {
using namespace sk;
const Color BG = C("#140d26"), PANEL = C("#2a1d4e"), HI = C("#3b2b6b"), WHITE = C("#f5efff"), MUTED = C("#c3b6e6"), LIME = C("#b9f24a"), PINK = C("#ff6fae"),
            GOLD = C("#ffd94f"), CYAN = C("#66e0ff"), OFF = C("#4b3c7c"), DARK = C("#1a1030");

/** Draws rows of characters as big pixels; pal gives the colour of a character, 0 alpha = nothing. */
template <class F> void sprite(const std::vector<const char*>& rows, float x, float y, float z, F pal) {
	for (size_t j = 0; j < rows.size(); j++)
		for (size_t i = 0; rows[j][i]; i++) {
			size_t k = i;
			while (rows[j][k + 1] == rows[j][i]) k++;
			Color c = pal(rows[j][i]);
			if (c.a) G.fillRect(x + i * z, y + j * z, (k - i + 1) * z, z, c);
			i = k;
		}
}

const std::vector<const char*> HERO = {"....hhhhhh......", "...hhhhhhhh.....", "..hhhhhhhhhh....", "..hhsssssshh....", "..hsssssssh.....", "..hskssskss.....", "...ssssssss.....",
                                       "...sssmmss......", "....ssssss......", "..rrrrrrrrrr....", ".rrrrrrrrrrrr...", ".rryyyyyyyyrr...", ".sybbbyybbbys...", ".sybbbyybbbys...",
                                       "..yyyyyyyyyy....", "..rrrrrrrrrr....", "...dddddddd.....", "...ddd..ddd.....", "...ddd..ddd.....", "..kkkk..kkkk...."};
const std::vector<const char*> CURSOR = {"c......", "ccc....", "ccccc..", "ccccccc", "ccccc..", "ccc....", "c......"};
const std::vector<const char*> FLAME = {"...f....", "...ff...", "..fff.f.", ".ffffff.", ".fffyff.", "fffyyfff", "ffyyyyff", ".fyyyyf.", "..fyyf.."};
const std::vector<const char*> TOME = {".cccccccc.", "ccccccccck", "cwccccccck", "cwccaaccck", "cwccaaccck", "cwccccccck", "cwccccccck", "cwccccccck", "ccccccccck", "kwwwwwwwwk", ".kkkkkkkk."};
const std::vector<const char*> TICK = {"......cc", ".....cc.", "cc..cc..", ".cccc...", "..cc...."};
const std::vector<const char*> STAR = {"...s...", "...s...", "sssssss", ".sssss.", "..sss..", ".ss.ss.", ".s...s."};

void cursor(float x, float cy, float z, Color c) {
	sprite(CURSOR, x, cy - 3.5f * z, z, [&](char k) { return k == 'c' ? c : rgba(0, 0, 0, 0); });
}
void tome(float x, float y, float z, Color c) {
	Color a = inkOn(c);
	sprite(TOME, x, y, z, [&](char k) { return k == 'c' ? c : k == 'w' ? C("#fff3d0") : k == 'a' ? a : k == 'k' ? C("#0c0718") : rgba(0, 0, 0, 0); });
}

/** A window with a stepped frame, four pixels a step. */
void window(float x, float y, float w, float h) {
	G.fillRect(x, y - 4, w, h + 8, WHITE);
	G.fillRect(x - 4, y, w + 8, h, WHITE);
	G.fillRect(x, y, w, h, PANEL);
}

void cells(float x, float y, int n, float w, float h, float f, Color c) {
	G.fillRect(x, y, n * (w + 3) + 5, h + 8, BG);
	int full = (int)std::lround(std::clamp(f, 0.f, 1.f) * n);
	if (f > 0 && full == 0) full = 1;
	for (int i = 0; i < n; i++) G.fillRect(x + 4 + i * (w + 3), y + 4, w, h, i < full ? c : OFF);
}

class Quest : public SkinUi {
	Color ink() const override { return WHITE; }
	Color dim() const override { return MUTED; }
	int font(bool b) const override { return b ? F_HANDJET : F_HANDJET; }

	void frame(float W, float H) override {
		sky(W, H);
		menuBar(W, H);
	}

	void sky(float W, float H) {
		G.fillRect(0, 0, W, H, BG);
		static const Color cs[] = {C("#4a3a7a"), C("#6a5aa0"), C("#35285e")};
		for (int i = 0; i < 90; i++) G.fillRect((float)((i * 173) % 1276 / 4 * 4), (float)((i * 97 + i * i * 7) % 716 / 4 * 4), 4, 4, cs[i % 3]);
	}

	void menuBar(float W, float H) {
		(void)H;
		window(36, 632, 1208, 56);
		static const struct {
			const char* name;
			int act;
		} R[] = {{"Герой", Tab0}, {"Комиксы", Tab1}, {"Книги", Tab2}, {"Меню", -1}, {"Настройки", Settings}};
		float x = 58;
		for (int i = 0; i < 5; i++) {
			bool here = R[i].act == Tab0 + m.tab;
			std::string id = "nav" + std::to_string(i);
			float w = width(F_HANDJET, tr(R[i].name), 30);
			if (is(id)) G.fillRect(x - 8, 638, w + 56, 44, HI);
			if (here) cursor(x, 660, 4, GOLD);
			if (R[i].act < 0) text(F_HANDJET, "−", x + 8, 660, 30, MUTED);
			text(F_HANDJET, tr(R[i].name), x + 40, 660, 30, here ? GOLD : WHITE);
			if (R[i].act >= 0) box(id, -1, x - 8, 634, w + 56, 52, R[i].act);
			x += w + 96;
		}
		std::string t = tr("раздел");
		float w = width(F_HANDJET, t, 24);
		text(F_HANDJET, t, W - 58, 660, 24, MUTED, Align::Right);
		text(F_HANDJET, "L R", W - 66 - w, 660, 24, WHITE, Align::Right);
	}

	void title(const std::string& s, float x, float cy) { text(F_PRESS, s, x, cy, 19, GOLD); }

	void paint(float W, float H) override {
		G.smooth = false; // everything is made of squares here
		sky(W, H);
		if (m.tab == 0) home();
		else if (m.tab == 1) comics();
		else books();
		menuBar(W, H);
	}

	float plate(const std::string& id, const std::string& label, float x, float y, float h, float w = 0) {
		float tw = width(F_HANDJET, label, 30);
		if (w <= 0) w = tw + 28 + 14 + 48;
		G.fillRect(x, y, w, h, GOLD);
		float cx = x + (w - tw - 42) / 2;
		cursor(cx, y + h / 2, 4, DARK);
		text(F_HANDJET, label, cx + 42, y + h / 2, 30, DARK);
		if (is(id)) {
			G.fillRect(x - 6, y - 6, w + 12, 4, WHITE), G.fillRect(x - 6, y + h + 2, w + 12, 4, WHITE);
			G.fillRect(x - 6, y - 6, 4, h + 12, WHITE), G.fillRect(x + w + 2, y - 6, 4, h + 12, WHITE);
		}
		return w;
	}

	void home() {
		// the hero
		window(36, 32, 380, 436);
		G.fillRect(60, 54, 116, 132, HI);
		sprite(HERO, 74, 66, 6, [](char k) {
			switch (k) {
			case 'h': return C("#8a4b2a");
			case 's': return C("#ffd2a6");
			case 'k': return C("#1a1030");
			case 'm': return C("#c9543f");
			case 'r': return C("#e2475f");
			case 'y': return C("#fff3d0");
			case 'b': return C("#9fb0d8");
			case 'd': return C("#4a63c9");
			default: return rgba(0, 0, 0, 0);
			}
		});
		double pages = 0;
		for (const char* k : {"stats", "bstats"})
			if (S.contains(k) && S[k].is_object()) pages += S[k].value("pages", 0.0);
		int level = 1 + (int)std::sqrt(pages / 40), comics = 0, books = 0;
		for (auto& e : m.items) (e.book ? books : comics) += e.done;
		text(F_PRESS, fit(F_PRESS, tr("Читатель"), 18, 210), 196, 82, 18, WHITE);
		text(F_HANDJET, trf("Уровень %d", level), 196, 120, 28, GOLD);
		int run = readingStreak();
		if (run > 0) {
			sprite(FLAME, 196, 150, 4, [](char k) { return k == 'f' ? C("#ff7a3c") : k == 'y' ? GOLD : rgba(0, 0, 0, 0); });
			text(F_HANDJET, trf("дней: %d", run), 238, 168, 26, WHITE);
		}
		int goal = dailyGoal(), today = pagesOnDay(time(nullptr));
		text(F_HANDJET, tr("Сегодня"), 60, 218, 26, WHITE);
		text(F_PRESS, goal ? std::to_string(today) + "/" + std::to_string(goal) : std::to_string(today), 392, 218, 16, PINK, Align::Right);
		// without a goal the bar shows the way to the next level
		float lv = (float)((pages - 40.0 * (level - 1) * (level - 1)) / std::max(1.0, 40.0 * (2 * level - 1)));
		cells(60, 238, 20, 13, 20, goal ? today / (float)goal : lv, PINK);
		std::pair<std::string, std::string> st[] = {{tr("Прочитано страниц"), std::to_string((long long)pages)}, {tr("Пройдено серий"), std::to_string(comics)},
		                                            {tr("Пройдено книг"), std::to_string(books)}, {tr("Рекорд, дней"), std::to_string(bestStreak())}};
		float y = 300;
		for (auto& [a, b] : st) {
			text(F_HANDJET, fit(F_HANDJET, a, 26, 230), 60, y, 26, MUTED);
			text(F_PRESS, b, 392, y, 17, WHITE, Align::Right);
			y += 40;
		}
		if (is("stat")) G.fillRect(40, 460, 372, 4, GOLD);
		box("stat", -1, 36, 32, 380, 436, Statistics);
		// quests: what is being read
		auto list = readingNow(m.items);
		bool now = !list.empty();
		if (!now) {
			list = latest(m.items);
			if (list.size() > 12) list.resize(12);
		}
		window(440, 32, 804, 436);
		title(tr(now ? "Текущие квесты" : "Новые квесты"), 466, 64);
		vTop = 94, vBottom = 462;
		G.clip(440, 94, 804, 370);
		for (size_t i = 0; i < list.size(); i++) {
			const LibEntry& e = m.items[list[i]];
			std::string id = "q:" + e.path;
			bool on = is(id), kept = !on && ref == list[i] && (is("yes") || is("all"));
			float ry = 94 + i * 92 - vPos;
			box(id, list[i], 448, ry, 788, 88, Read, -1, true);
			if (ry > 470 || ry < 0) continue;
			if (on || kept) G.fillRect(448, ry, 788, 88, HI);
			if (on) cursor(464, ry + 44, 4, GOLD);
			cover(e, 508, ry + 9, 51, 69, 0, true);
			text(F_HANDJET, fit(F_HANDJET, e.title, 30, 460), 576, ry + 29, 30, WHITE);
			text(F_HANDJET, fit(F_HANDJET, e.where(), 24, 460), 576, ry + 61, 24, MUTED);
			cells(1056, ry + 31, 12, 10, 18, !e.book && e.pages > 0 && e.reading() ? (e.page + 1) / (float)e.pages : e.pct, e.book ? CYAN : LIME);
		}
		G.unclip();
		vMax = std::max(0.f, list.size() * 92 - 368.f);
		// the dialogue
		int r = ref >= 0 && ref < (int)m.items.size() && std::find(list.begin(), list.end(), ref) != list.end() ? ref : list[0];
		const LibEntry& e = m.items[r];
		window(36, 492, 1208, 116);
		std::string all = tr("Все главы");
		bool chapters = !e.book && e.total != 1;
		float aw = chapters ? width(F_HANDJET, all, 30) + 34 : 0;
		float yw = width(F_HANDJET, tr("Да"), 30) + 90, yx = 1216 - aw - yw;
		text(F_HANDJET, fit(F_HANDJET, trf(e.started ? "Продолжить «%s»?" : "Начать «%s»?", e.title.c_str()), 31, yx - 100), 64, 532, 31, WHITE);
		int left = goal - today;
		std::string hint = !goal ? e.where() : left > 0 ? trf("Осталось страниц до цели дня: %d", left) : tr("Дневной квест выполнен!");
		text(F_HANDJET, fit(F_HANDJET, hint, 26, yx - 100), 64, 571, 26, MUTED);
		plate("yes", tr("Да"), yx, 520, 60, yw);
		box("yes", r, yx, 520, yw, 60, Go);
		if (chapters) {
			text(F_HANDJET, all, 1216, 550, 30, WHITE, Align::Right);
			if (is("all")) G.fillRect(1216 - aw + 34, 574, aw - 34, 4, GOLD);
			box("all", r, 1216 - aw + 20, 520, aw, 60, List);
		}
	}

	/** The window on the right: the chosen thing in detail. */
	void info(bool book) {
		window(872, 32, 372, 576);
		int r = ref >= 0 && ref < (int)m.items.size() ? ref : 0;
		const LibEntry& e = m.items[r];
		if (book && !e.path.empty()) {
			G.fillRect(896, 56, 292, 272, HI);
			tome(942, 82, 20, tone(e));
		} else cover(e, 896, 56, 201, 279, 0, true);
		auto ls = wrap(F_HANDJET, e.title, 34, 324, 2);
		float y = 350;
		for (auto& l : ls) text(F_HANDJET, l, 896, y + 18, 34, WHITE), y += 36;
		y += 4;
		std::string a = book ? e.author : e.where(), b = book ? (e.series.empty() ? "" : e.series) : e.reading() && e.total > 1 ? e.status() : "";
		if (book && a.empty()) std::swap(a, b);
		if (!a.empty()) text(F_HANDJET, fit(F_HANDJET, a, 25, 324), 896, y + 13, 25, MUTED), y += 28;
		if (!b.empty() && b != a) text(F_HANDJET, fit(F_HANDJET, b, 25, 324), 896, y + 13, 25, MUTED), y += 28;
		G.fillRect(896, 490, 238, 26, BG);
		if (e.pct > 0) G.fillRect(900, 494, std::max(4.f, 230 * e.pct), 18, e.done ? GOLD : LIME);
		text(F_PRESS, std::to_string((int)std::lround((e.done ? 1.f : e.pct) * 100)) + "%", 1146, 503, 17, WHITE);
		plate("open", verb(e), 896, 532, 58, 324);
		box("open", r, 896, 532, 324, 58, Go);
	}

	void comics() {
		window(36, 32, 812, 576);
		title(tr("Инвентарь"), 62, 64);
		std::string cnt = m.order + " · " + std::to_string(m.items.size());
		text(F_HANDJET, fit(F_HANDJET, cnt, 26, 480), 822, 64, 26, MUTED, Align::Right);
		const float y0 = 102, sh = 146;
		int n = (int)m.items.size(), rowsN = std::max(3, (n + 5) / 6);
		vTop = y0, vBottom = 532;
		G.clip(36, 96, 812, 440);
		for (int i = 0; i < rowsN * 6; i++) {
			float x = 62 + (i % 6) * 129.6f, y = y0 + (i / 6) * sh - vPos;
			x = std::round(x);
			if (i < n) box("s:" + m.items[i].path, i, x, y, 112, 126, Read, -1, true);
			if (y > 540 || y < -60) continue;
			if (i >= n) {
				G.fillRect(x, y, 112, 126, C("#3b2b6b"));
				G.fillRect(x + 4, y + 4, 104, 118, C("#20163c"));
				continue;
			}
			const LibEntry& e = m.items[i];
			bool on = is("s:" + e.path) || (is("open") && ref == i);
			G.fillRect(x, y, 112, 126, on ? GOLD : C("#5a4a94"));
			G.fillRect(x + 4, y + 4, 104, 118, on ? HI : PANEL);
			// a square piece of the cover
			G.clip(x + 6, std::max(96.f, y + 6), 100, std::max(0.f, std::min(100.f, y + 106 - 96)));
			cover(e, x + 6, y - 9, 99, 138, 0, true);
			G.clip(36, 96, 812, 440);
			G.fillRect(x + 6, y + 110, 100, 10, BG);
			if (e.pct > 0) G.fillRect(x + 6, y + 110, std::max(4.f, 100 * e.pct), 10, e.done ? GOLD : LIME);
			if (e.fav) {
				G.fillRect(x + 72, y + 6, 34, 34, BG);
				sprite(STAR, x + 75, y + 9, 4, [](char k) { return k == 's' ? GOLD : rgba(0, 0, 0, 0); });
			}
		}
		G.unclip();
		vMax = std::max(0.f, rowsN * sh - 20 - (532 - y0));
		float x = 62;
		std::pair<Color, const char*> lg[] = {{LIME, "читаю"}, {GOLD, "пройдено"}, {OFF, "новое"}};
		for (auto& [c, l] : lg) {
			G.fillRect(x, 566, 24, 12, c);
			x += 34 + text(F_HANDJET, tr(l), x + 34, 572, 24, MUTED) + 30;
		}
		info(false);
	}

	void books() {
		window(36, 32, 812, 576);
		title(tr("Книга заклинаний"), 62, 64);
		std::string cnt = m.order + " · " + std::to_string(m.items.size());
		text(F_HANDJET, fit(F_HANDJET, cnt, 26, 360), 822, 64, 26, MUTED, Align::Right);
		const float y0 = 96, rh = 55;
		vTop = y0, vBottom = 596;
		int n = (int)m.items.size();
		G.clip(36, y0, 812, 504);
		for (int i = 0; i < n; i++) {
			// two columns, read from left to right
			const LibEntry& e = m.items[i];
			std::string id = "b:" + e.path;
			bool on = is(id) || (is("open") && ref == i);
			float x = i % 2 ? 446 : 50, y = y0 + (i / 2) * rh - vPos;
			box(id, i, x, y, 388, 51, Read, -1, true);
			if (y > 610 || y < 0) continue;
			if (on) {
				G.fillRect(x, y, 388, 51, HI);
				cursor(x + 10, y + 26, 3, GOLD);
			}
			tome(x + 43, y + 9, 3, tone(e));
			float rx = x + 376;
			if (e.done) sprite(TICK, rx - 24, y + 18, 3, [](char k) { return k == 'c' ? GOLD : rgba(0, 0, 0, 0); }), rx -= 34;
			else if (e.reading()) rx -= text(F_PRESS, e.status(), rx, y + 26, 15, LIME, Align::Right) + 10;
			else if (e.want) sprite(STAR, rx - 21, y + 15, 3, [](char k) { return k == 's' ? PINK : rgba(0, 0, 0, 0); }), rx -= 31;
			text(F_HANDJET, fit(F_HANDJET, e.title, 27, rx - x - 85), x + 85, y + 26, 27, WHITE);
		}
		G.unclip();
		vMax = std::max(0.f, (n + 1) / 2 * rh - 500);
		info(true);
	}
};
} // namespace

std::unique_ptr<SkinUi> makeQuest() { return std::make_unique<Quest>(); }
