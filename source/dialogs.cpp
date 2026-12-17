#include "i18n.h"
#include "views.h"
#include <algorithm>

// ---------- menu ----------

void MenuView::box(float W, float H, float& x, float& y, float& w, float& h) {
	w = std::min(W - 48, 520.f);
	// long menus scroll: as many rows as fit on the screen
	int fit = std::max(3, (int)((H - 40 - 76 - 16) / 56));
	int rows = std::min((int)items.size(), fit);
	h = 76 + rows * 56 + 16;
	x = (W - w) / 2;
	y = (H - h) / 2;
	if (sel < first) first = sel;
	if (sel >= first + rows) first = sel - rows + 1;
	first = std::clamp(first, 0, std::max(0, (int)items.size() - rows));
	visible = rows;
}

void MenuView::draw(float W, float H) {
	below->draw(W, H);
	const Theme& t = T();
	G.fillRect(0, 0, W, H, rgba(0, 0, 0, 184));
	float x, y, w, h;
	box(W, H, x, y, w, h);
	G.fillRR(x, y, w, h, 16, t.card);
	G.text(G.fit(title, 22, w - 48), x + 24, y + 40, 22, t.text);
	for (int i = first; i < (int)items.size() && i < first + visible; i++) {
		float iy = y + 76 + (i - first) * 56;
		bool on = i == sel;
		if (on) G.fillRR(x + 12, iy, w - 24, 50, 12, t.accent);
		G.text(G.fit(items[i].first, 18, w - 64), x + 32, iy + 25, 18, on ? t.on : t.text);
	}
	float ax = x + w - 28;
	if (first > 0) G.fan({{ax - 7, y + 70}, {ax + 7, y + 70}, {ax, y + 62}}, ax, y + 67, t.muted);
	if (first + visible < (int)items.size()) G.fan({{ax - 7, y + h - 14}, {ax + 7, y + h - 14}, {ax, y + h - 6}}, ax, y + h - 11, t.muted);
}

void MenuView::run(int i) {
	auto fn = items[i].second;
	app::pop();
	fn();
}

void MenuView::key(Key k) {
	int n = (int)items.size();
	if (k == Key::Up) sel = (sel + n - 1) % n;
	else if (k == Key::Down) sel = (sel + 1) % n;
	else if (k == Key::B || k == Key::Minus) app::pop();
	else if (k == Key::A) run(sel);
}

void MenuView::tap(float tx, float ty) {
	float x, y, w, h;
	box(app::width(), app::height(), x, y, w, h);
	if (tx < x || tx > x + w || ty < y || ty > y + h) return app::pop();
	int i = first + (int)((ty - y - 76) / 56);
	if (ty >= y + 76 && i >= first && i < (int)items.size() && i < first + visible) run(i);
}

// ---------- confirm ----------

void ConfirmView::draw(float W, float H) {
	below->draw(W, H);
	const Theme& t = T();
	G.fillRect(0, 0, W, H, rgba(0, 0, 0, 184));
	float w = std::min(W - 48, 560.f), h = 150 + lines.size() * 28;
	float x = (W - w) / 2, y = (H - h) / 2;
	G.fillRR(x, y, w, h, 16, t.card);
	G.text(G.fit(title, 24, w - 48), x + 24, y + 40, 24, t.text);
	for (size_t i = 0; i < lines.size(); i++) G.text(G.fit(lines[i], 17, w - 48), x + 24, y + 82 + i * 28, 17, t.muted);
	float bw = (w - 48 - 16) / 2, by = y + h - 72;
	const std::string labels[] = {tr("Отмена"), yes};
	for (int i = 0; i < 2; i++) {
		float bx = x + 24 + i * (bw + 16);
		G.fillRR(bx, by, bw, 48, 24, i == sel ? t.accent : t.raised);
		G.text(labels[i], bx + bw / 2, by + 24, 17, i == sel ? t.on : t.text, Align::Center);
	}
}

void ConfirmView::answer(bool y) {
	auto fn = onYes;
	app::pop();
	if (y) fn();
}

void ConfirmView::key(Key k) {
	if (k == Key::Left || k == Key::Right) sel = 1 - sel;
	else if (k == Key::B) app::pop();
	else if (k == Key::A) answer(sel == 1);
}

void ConfirmView::tap(float tx, float ty) {
	float W = app::width(), H = app::height();
	float w = std::min(W - 48, 560.f), h = 150 + lines.size() * 28;
	float x = (W - w) / 2, by = (H - h) / 2 + h - 72;
	if (ty < by || ty > by + 48) return;
	float bw = (w - 48 - 16) / 2;
	if (tx >= x + 24 && tx <= x + 24 + bw) answer(false);
	else if (tx >= x + 40 + bw && tx <= x + 40 + 2 * bw) answer(true);
}
