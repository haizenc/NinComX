#include "bookfont.h"
#include "views.h"
#include "i18n.h"
#include "app.h"
#include "library.h"
#include "platform.h"
#include "views.h"
#include "util.h"
#include "worker.h"
#include <SDL.h>
#include <SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

static const char* VERSION = "0.13.0";
const char* appVersion() {
#ifndef __SWITCH__
	if (const char* v = getenv("NCX_VER")) return v;
#endif
	return VERSION;
}

#ifndef __SWITCH__
// ---------- PC test runner: replays a script of inputs and saves screenshots ----------
static SDL_Renderer* gR = nullptr;
static RawInput cur;

static void step(int frames = 1) {
	for (int i = 0; i < frames; i++) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {
		}
		app::frame(cur);
		SDL_Delay(8);
	}
}

static uint64_t btn(const std::string& n) {
	static const std::pair<const char*, uint64_t> m[] = {{"A", BTN_A},       {"B", BTN_B},       {"X", BTN_X},          {"Y", BTN_Y},
	                                                    {"L", BTN_L},       {"R", BTN_R},       {"ZL", BTN_ZL},        {"ZR", BTN_ZR},
	                                                    {"MINUS", BTN_MINUS}, {"PLUS", BTN_PLUS}, {"UP", BTN_UP},       {"DOWN", BTN_DOWN},
	                                                    {"LEFT", BTN_LEFT}, {"RIGHT", BTN_RIGHT}, {"RS", BTN_RSTICK}};
	for (auto& p : m)
		if (n == p.first) return p.second;
	return 0;
}

static void waitMs(int ms) {
	double end = app::now() + ms;
	while (app::now() < end) step();
}

static void shot(const std::string& name) {
	app::invalidate();
	step(2);
	app::invalidate();
	step(1);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_ARGB8888);
	SDL_RenderReadPixels(gR, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
	const char* out = getenv("NCX_OUT");
	std::string path = std::string(out ? out : ".") + "/" + name + ".png";
	IMG_SavePNG(s, path.c_str());
	SDL_FreeSurface(s);
	printf("shot %s\n", name.c_str());
}

static void runScript(const char* file) {
	std::ifstream in(file);
	std::string line;
	while (std::getline(in, line) && app::running()) {
		std::istringstream ss(line);
		std::string cmd;
		ss >> cmd;
		if (cmd.empty() || cmd[0] == '#') continue;
		if (cmd == "wait") {
			int ms;
			ss >> ms;
			waitMs(ms);
		} else if (cmd == "press" || cmd == "hold") {
			std::string b;
			int ms = 0;
			ss >> b >> ms;
			cur.held |= btn(b);
			step(2);
			if (ms) waitMs(ms);
			cur.held &= ~btn(b);
			step(2);
		} else if (cmd == "stick") {
			int ms;
			ss >> cur.lx >> cur.ly >> cur.rx >> cur.ry >> ms;
			waitMs(ms);
			cur.lx = cur.ly = cur.rx = cur.ry = 0;
			step(2);
		} else if (cmd == "tap") {
			float x, y;
			ss >> x >> y;
			cur.touches = {{x, y}};
			step(2);
			cur.touches.clear();
			step(2);
		} else if (cmd == "swipe" || cmd == "swipehold") {
			float x1, y1, x2, y2;
			int n;
			ss >> x1 >> y1 >> x2 >> y2 >> n;
			for (int i = 0; i <= n; i++) {
				cur.touches = {{x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n}};
				step(1);
			}
			if (cmd == "swipe") {
				cur.touches.clear();
				step(1);
			}
		} else if (cmd == "release") {
			cur.touches.clear();
			step(1);
		} else if (cmd == "pinch") {
			float cx, cy, d1, d2;
			int n;
			ss >> cx >> cy >> d1 >> d2 >> n;
			for (int i = 0; i <= n; i++) {
				float d = d1 + (d2 - d1) * i / n;
				cur.touches = {{cx - d / 2, cy}, {cx + d / 2, cy}};
				step(1);
			}
			cur.touches.clear();
			step(2);
		} else if (cmd == "shot") {
			std::string name;
			ss >> name;
			shot(name);
		} else if (cmd == "pause") {
			// simulates sleep: no frames for the given time
			int ms;
			ss >> ms;
			SDL_Delay(ms);
		} else if (cmd == "kb") {
			// answer of the next on-screen keyboard; "kb" alone = cancel
			std::string rest;
			std::getline(ss, rest);
			if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
			pcSetKeyboard(rest.empty() ? nullptr : rest.c_str());
		} else if (cmd == "quit") break;
	}
}
#endif

int main(int argc, char** argv) {
	// the NRO being run, replaced by the in-app update
	if (argc > 0 && argv && argv[0]) {
		std::string a = argv[0];
		if (a.rfind("sdmc:/", 0) == 0 && a.size() > 4 && lowerAscii(a.substr(a.size() - 4)) == ".nro") gNroPath = a;
	}
#ifndef __SWITCH__
	setenv("SDL_VIDEODRIVER", "dummy", 0);
#endif
	if (SDL_Init(SDL_INIT_VIDEO) != 0) return 1;
	IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG | IMG_INIT_WEBP);
	platformInit();
	SDL_Window* win = SDL_CreateWindow("NinComX", 0, 0, 1280, 720, 0);
#ifdef __SWITCH__
	SDL_Renderer* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
#else
	SDL_Renderer* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE);
	gR = r;
#endif
	if (!win || !r) {
		logLine(std::string("SDL init failed: ") + SDL_GetError());
		return 1;
	}
	loadState();
	refreshLang();
	logLine(std::string("--- start native ") + VERSION + " ---");
	G.init(r);
	app::init(r, 1280, 720);
	W.start();
	BF.init();
	std::string tab = sget("tab", "home");
	if (tab == "books") app::push(new BooksView());
	else if (tab == "comics") app::push(new HomeView());
	else app::push(new StartView());
#ifdef __SWITCH__
	while (app::running()) {
		SDL_Event e;
		while (SDL_PollEvent(&e))
			if (e.type == SDL_QUIT) app::quit();
		RawInput in;
		platformInput(in);
		app::frame(in);
	}
#else
	if (const char* script = getenv("NCX_SCRIPT")) runScript(script);
#endif
	app::shutdown(); // closing the views stores where reading stopped
	saveStateNow();
	W.stop();
	SDL_DestroyRenderer(r);
	SDL_DestroyWindow(win);
	platformExit();
	IMG_Quit();
	SDL_Quit();
	return 0;
}
