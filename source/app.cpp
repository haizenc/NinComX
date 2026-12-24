#include "i18n.h"
#include "app.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "worker.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace {
SDL_Renderer* R = nullptr;
int PW = 1280, PH = 720;
SDL_Texture* targets[2] = {nullptr, nullptr}; // landscape, portrait
std::vector<View*> stack;
std::vector<View*> graveyard; // views are deleted at the end of the frame
bool dirty = true;
double animUntil = 0, toastUntil = 0, lastDraw = 0, lastT = 0;
std::string toastText, fatal;
int rotOverride = -1;
bool runningFlag = true;

// input state
uint64_t prevHeld = 0;
double nextRepeat[16] = {0};
bool tActive = false, tMoved = false, pinching = false, tLong = false;
float tsx = 0, tsy = 0, tlx = 0, tly = 0, pinchD = 0;
double tStartT = 0;
size_t prevTouches = 0;
} // namespace

namespace app {

double now() {
	using namespace std::chrono;
	return (double)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count() / 1000.0;
}

void invalidate() { dirty = true; }
void animate(int ms) { animUntil = std::max(animUntil, now() + ms); }

void toast(const std::string& s, int ms) {
	toastText = s;
	toastUntil = now() + ms;
	animate(ms + 50);
	dirty = true;
}

void showError(const std::string& s) {
	fatal = s;
	logLine("ERROR " + s);
	dirty = true;
}

static void countReaders() {
	gReadersOpen = 0;
	for (auto* v : stack) gReadersOpen += v->isReader();
}

View* top() { return stack.empty() ? nullptr : stack.back(); }

void push(View* v) {
	stack.push_back(v);
	countReaders();
	v->enter();
	dirty = true;
}

void pop() {
	if (stack.size() > 1) {
		graveyard.push_back(stack.back());
		stack.pop_back();
		countReaders();
		stack.back()->enter();
		dirty = true;
	}
}

void replaceTop(View* v) {
	if (!stack.empty()) {
		graveyard.push_back(stack.back());
		stack.pop_back();
	}
	push(v);
}

int rot() { return rotOverride >= 0 ? rotOverride : std::clamp(iget("rotation", 0), 0, 2); }

void setRotOverride(int r) {
	if (rotOverride != r) {
		rotOverride = r;
		dirty = true;
	}
}

void cycleRotation() {
	int r = (std::clamp(iget("rotation", 0), 0, 2) + 1) % 3;
	S["rotation"] = r;
	saveState();
	if (top()) top()->enter();
	static const char* names[] = {"Горизонтально", "Вертикально (правый край вверх)", "Вертикально (левый край вверх)"};
	toast(tr(names[r]));
}

float width() { return rot() == 0 ? (float)PW : (float)PH; }
float height() { return rot() == 0 ? (float)PH : (float)PW; }
void quit() { runningFlag = false; }
bool running() { return runningFlag; }

void init(SDL_Renderer* r, int physW, int physH) {
	R = r;
	PW = physW;
	PH = physH;
	lastT = now();
}

void shutdown() {
	for (auto* v : stack) delete v;
	for (auto* v : graveyard) delete v;
	stack.clear();
	graveyard.clear();
	for (auto& t : targets)
		if (t) SDL_DestroyTexture(t);
}

} // namespace app

using namespace app;

// ---------- input ----------

static void toLogical(float px, float py, float& x, float& y) {
	if (rot() == 1) x = py, y = PW - px;
	else if (rot() == 2) x = PH - py, y = px;
	else x = px, y = py;
}

static void vecLogical(float dx, float dy, float& x, float& y) {
	if (rot() == 1) x = dy, y = -dx;
	else if (rot() == 2) x = -dy, y = dx;
	else x = dx, y = dy;
}

static Key dirLogical(Key k) {
	static const Key dirs[] = {Key::Up, Key::Right, Key::Down, Key::Left};
	int i = -1;
	for (int j = 0; j < 4; j++)
		if (dirs[j] == k) i = j;
	if (i < 0 || rot() == 0) return k;
	return dirs[(i + (rot() == 1 ? 3 : 1)) % 4];
}

static void dispatchKey(Key k) {
	View* v = top();
	if (!v) return;
	if (!fatal.empty()) {
		fatal.clear();
		dirty = true;
		return;
	}
	if (k == Key::Plus) {
		quit();
		return;
	}
	if (k == Key::Y && !v->ownsY()) return cycleRotation();
	v->key(dirLogical(k));
	dirty = true;
}

static float dz(float v) { return std::fabs(v) < 0.2f ? 0 : v; }

static void handlePad(const RawInput& in, double t, float dt) {
	struct M {
		uint64_t bit;
		Key key;
		bool repeat;
	};
	static const M map[] = {
	    {BTN_A, Key::A, false},       {BTN_B, Key::B, false},         {BTN_X, Key::X, false},        {BTN_Y, Key::Y, false},
	    {BTN_L, Key::L, true},        {BTN_ZL, Key::L, true},         {BTN_R, Key::R, true},         {BTN_ZR, Key::R, true},
	    {BTN_MINUS, Key::Minus, false}, {BTN_PLUS, Key::Plus, false}, {BTN_UP, Key::Up, true},       {BTN_DOWN, Key::Down, true},
	    {BTN_LEFT, Key::Left, true},  {BTN_RIGHT, Key::Right, true},  {BTN_RSTICK, Key::StickR, false},
	};
	int idx = 0;
	for (auto& m : map) {
		bool down = in.held & m.bit, was = prevHeld & m.bit;
		if (down && !was) {
			nextRepeat[idx] = t + 420;
			dispatchKey(m.key);
		} else if (down && m.repeat && t >= nextRepeat[idx]) {
			nextRepeat[idx] = t + 110;
			dispatchKey(m.key);
		}
		idx++;
	}
	prevHeld = in.held;
	float lx, ly, rx, ry;
	vecLogical(dz(in.lx), dz(in.ly), lx, ly);
	vecLogical(dz(in.rx), dz(in.ry), rx, ry);
	if ((lx || ly || rx || ry) && top()) top()->analog(lx, ly, rx, ry, dt);
}

static void handleTouch(const RawInput& in, double t) {
	View* v = top();
	size_t n = in.touches.size();
	if (n >= 2) {
		float ax, ay, bx, by;
		toLogical(in.touches[0].x, in.touches[0].y, ax, ay);
		toLogical(in.touches[1].x, in.touches[1].y, bx, by);
		float d = std::hypot(ax - bx, ay - by);
		if (!pinching) {
			if (tActive && tMoved && v) v->dragEnd(0, 0);
			pinching = true;
			tActive = true;
			tMoved = true;
		} else if (pinchD > 20 && d > 20 && v) {
			v->pinch(d / pinchD, (ax + bx) / 2, (ay + by) / 2);
			dirty = true;
		}
		pinchD = d;
	} else if (n == 1) {
		float x, y;
		toLogical(in.touches[0].x, in.touches[0].y, x, y);
		if (pinching) {
			// one finger left after a pinch: wait until it is lifted
		} else if (!tActive) {
			tActive = true;
			tMoved = false;
			tLong = false;
			tsx = tlx = x;
			tsy = tly = y;
			tStartT = t;
		} else {
			if (!tMoved && std::hypot(x - tsx, y - tsy) >= 14) tMoved = true;
			if (!tMoved && !tLong && t - tStartT >= 500 && v) {
				tLong = true;
				v->longPress(tsx, tsy);
				dirty = true;
			}
			if (tMoved && (x != tlx || y != tly)) {
				if (v) v->drag(x - tlx, y - tly, x, y);
				tlx = x;
				tly = y;
				dirty = true;
			}
		}
	} else if (prevTouches > 0) {
		if (pinching) pinching = false;
		else if (tActive && v) {
			if (!fatal.empty()) fatal.clear();
			else if (tMoved) v->dragEnd(tlx - tsx, tly - tsy);
			else if (!tLong && t - tStartT < 600) v->tap(tsx, tsy);
		}
		tActive = false;
		dirty = true;
	}
	prevTouches = n;
}

// ---------- drawing ----------

void header(float W, const std::string& title, const std::string& right) {
	const Theme& t = T();
	G.fillRect(0, 0, W, HEADER_H, t.bar);
	float rw = right.empty() ? 0 : G.textW(right, 15) + 24;
	G.text(G.fit(title, 22, W - 64 - rw), 32, HEADER_H / 2, 22, t.text);
	if (!right.empty()) G.text(right, W - 32, HEADER_H / 2, 15, t.muted, Align::Right);
}

float keyCap(const std::string& label, float x, float cy, const Theme& t, float h) {
	float w = label.size() > 1 ? G.textW(label, 13) + 18 : h;
	G.fillRR(x, cy - h / 2, w, h, h / 2, t.ibg);
	G.text(label, x + w / 2, cy, 13, t.itx, Align::Center);
	return w;
}

void footer(float W, float H, const std::vector<std::pair<std::string, std::string>>& hints) {
	const Theme& t = T();
	G.fillRect(0, H - FOOTER_H, W, FOOTER_H, t.bar);
	float cy = H - FOOTER_H / 2, x = 32;
	for (auto& [k, label] : hints) {
		float kw = k.size() > 1 ? G.textW(k, 13) + 18 : 26;
		float need = kw + 8 + G.textW(label, 15) + 26;
		if (x + need > W - 8) break;
		x += keyCap(k, x, cy, t) + 8;
		G.text(label, x, cy, 15, t.muted);
		x += G.textW(label, 15) + 26;
	}
}

void bar(float x, float y, float w, float h, float frac, const Theme& t, bool fromRight) {
	G.fillRR(x, y, w, h, h / 2, t.track);
	float fw = std::clamp(frac, 0.f, 1.f) * w;
	if (fw > 0.5f) G.fillRR(fromRight ? x + w - fw : x, y, fw, h, h / 2, t.accent);
}

void placeholderCover(float x, float y, float w, float h, const std::string& title) {
	uint32_t hsh = 0;
	for (unsigned char c : title) hsh = hsh * 31 + c;
	float hue = (float)(hsh % 360);
	auto hsl = [&](float s, float l) {
		float c = (1 - std::fabs(2 * l - 1)) * s, hp = hue / 60, xx = c * (1 - std::fabs(std::fmod(hp, 2.f) - 1));
		float r = 0, g = 0, b = 0;
		if (hp < 1) r = c, g = xx;
		else if (hp < 2) r = xx, g = c;
		else if (hp < 3) g = c, b = xx;
		else if (hp < 4) g = xx, b = c;
		else if (hp < 5) r = xx, b = c;
		else r = c, b = xx;
		float m = l - c / 2;
		return rgba(int((r + m) * 255), int((g + m) * 255), int((b + m) * 255));
	};
	G.fillRR(x, y, w, h, 8, hsl(0.32f, 0.30f));
	size_t i = 0;
	std::string first;
	if (!title.empty()) {
		uint32_t cp = nextCodepoint(title, i);
		if (cp >= 'a' && cp <= 'z') cp -= 32;
		if (cp >= 0x430 && cp <= 0x44F) cp -= 32;
		appendUtf8(first, cp);
	}
	G.text(first, x + w / 2, y + h / 2, (int)(w * 0.42f), hsl(0.40f, 0.62f), Align::Center);
}

static SDL_Texture* targetFor(int r) {
	int i = r == 0 ? 0 : 1;
	if (!targets[i]) {
		targets[i] = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, i == 0 ? PW : PH, i == 0 ? PH : PW);
		SDL_SetTextureBlendMode(targets[i], SDL_BLENDMODE_NONE);
	}
	return targets[i];
}

static void drawFrame() {
	int r = rot();
	float W = width(), H = height();
	SDL_Texture* tg = targetFor(r);
	SDL_SetRenderTarget(R, tg);
	const Theme& t = T();
	SDL_SetRenderDrawColor(R, t.bg.r, t.bg.g, t.bg.b, 255);
	SDL_RenderClear(R);
	if (top()) top()->draw(W, H);
	G.unclip();
	if (!toastText.empty() && now() < toastUntil) {
		float tw = G.textW(toastText, 22) + 48;
		G.fillRR((W - tw) / 2, H - 150, tw, 52, 26, rgba(0, 0, 0, 220));
		G.text(toastText, W / 2, H - 124, 22, rgba(255, 255, 255), Align::Center);
	}
	if (!fatal.empty()) {
		G.fillRect(0, H / 2 - 90, W, 180, rgba(60, 0, 0, 240));
		G.text(tr("Ошибка"), W / 2, H / 2 - 50, 28, hex("#ff8a80"), Align::Center);
		G.text(G.fit(fatal, 22, W - 60), W / 2, H / 2, 22, rgba(255, 255, 255), Align::Center);
		G.text(tr("Нажмите любую кнопку"), W / 2, H / 2 + 50, 20, rgba(187, 187, 187), Align::Center);
	}
	SDL_SetRenderTarget(R, nullptr);
	SDL_SetRenderDrawColor(R, 0, 0, 0, 255);
	SDL_RenderClear(R);
	if (r == 0) SDL_RenderCopy(R, tg, nullptr, nullptr);
	else {
		SDL_Rect d{PW / 2 - PH / 2, PH / 2 - PW / 2, PH, PW};
		SDL_RenderCopyEx(R, tg, nullptr, &d, r == 1 ? 90 : -90, nullptr, SDL_FLIP_NONE);
	}
}

void app::frame(const RawInput& in) {
	double t = now();
	float dt = (float)std::min(0.1, (t - lastT) / 1000);
	if (t - lastT > 4000) logLine("resume after " + std::to_string((int)((t - lastT) / 1000)) + "s pause");
	lastT = t;
	if (W.runMain()) dirty = true;
	handlePad(in, t, dt);
	handleTouch(in, t);
	if (top()) top()->update();
	tickState();
	if (t < animUntil + 80) dirty = true;
	if (dirty || t - lastDraw > 1000) {
		dirty = false;
		lastDraw = t;
		drawFrame();
		SDL_RenderPresent(R);
	} else {
		SDL_Delay(4);
	}
	for (auto* v : graveyard) delete v;
	graveyard.clear();
}
