#include "gfx.h"
#include "library.h"
#include "platform.h"
#include "skin.h"
#include "util.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

Gfx G;

Color hex(const char* s, uint8_t a) {
	unsigned v = 0;
	sscanf(s + 1, "%x", &v);
	return Color{(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, a};
}

static Theme mk(const char* bg, const char* bar, const char* card, const char* raised, const char* track, const char* text, const char* muted,
                const char* accent, const char* on, const char* ibg, const char* itx, const char* ok) {
	return Theme{hex(bg), hex(bar), hex(card), hex(raised), hex(track), hex(text), hex(muted), hex(accent), hex(on), hex(ibg), hex(itx), hex(ok)};
}

static const Theme DARK = mk("#0b0c0f", "#14161b", "#181a20", "#22252d", "#2f333d", "#f2f0ea", "#a9adb8", "#ff6b4a", "#14110f", "#f2f0ea", "#0b0c0f", "#7fd69a");
static const Theme MONO = mk("#000000", "#0d0d0d", "#151515", "#262626", "#3a3a3a", "#ffffff", "#b4b4b4", "#ffffff", "#000000", "#ffffff", "#000000", "#d6d6d6");
static const Theme GRAPHITE = mk("#2b2d31", "#232528", "#383b40", "#474b52", "#5a5f66", "#ffffff", "#c8ccd3", "#48d6ea", "#06181c", "#ffffff", "#232528", "#8fe0a6");
static const Theme PAPER = mk("#f4efe6", "#e9e2d5", "#ffffff", "#e2dacb", "#d2c8b6", "#1d1a16", "#5e574c", "#b83f28", "#ffffff", "#1d1a16", "#f4efe6", "#2e7d4f");

const Theme& themeById(const std::string& t) {
	if (t == "mono") return MONO;
	if (t == "graphite") return GRAPHITE;
	if (t == "paper") return PAPER;
	return DARK;
}

static const Theme SHELF = mk("#12352c", "#0c261f", "#1a4438", "#275c4d", "#3d7062", "#f3f1e8", "#b9cdc3", "#ffc94a", "#17231e", "#f3f1e8", "#12352c", "#8fe0ab");
static const Theme CINEMA = mk("#0c0d12", "#14161d", "#1b1e28", "#2b2f3c", "#3a3e4b", "#f4f5f8", "#aeb4c2", "#6fd6ff", "#04222e", "#f4f5f8", "#0c0d12", "#7fd69a");
static const Theme METRO = mk("#ffffff", "#eef1f4", "#f3f5f7", "#e0e6eb", "#c9cfd6", "#15171c", "#535a66", "#d8232a", "#ffffff", "#15171c", "#ffffff", "#00834f");
static const Theme QUEST = mk("#140d26", "#1e1438", "#2a1d4e", "#3b2b6b", "#4b3c7c", "#f5efff", "#c3b6e6", "#ffd94f", "#1a1030", "#f5efff", "#1a1030", "#b9f24a");

int gReadersOpen = 0;

static const Theme& userTheme() { return themeById(sget("theme", "dark")); }

const Theme& T() {
	if (gReadersOpen > 0) return userTheme();
	switch (skinId()) {
	case SKIN_SHELF: return SHELF;
	case SKIN_CINEMA: return CINEMA;
	case SKIN_METRO: return METRO;
	case SKIN_QUEST: return QUEST;
	default: return userTheme();
	}
}

Color mix(Color a, Color b, float t) {
	auto f = [&](uint8_t x, uint8_t y) { return (int)std::lround(x + (y - x) * t); };
	return rgba(f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), f(a.a, b.a));
}

float luma(Color c) {
	auto f = [](uint8_t v) {
		float x = v / 255.f;
		return x <= 0.03928f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
	};
	return 0.2126f * f(c.r) + 0.7152f * f(c.g) + 0.0722f * f(c.b);
}

const Theme& RT() {
	static Theme rt;
	const Theme& t = userTheme();
	if (&t == &PAPER) return DARK;
	rt = DARK;
	rt.accent = t.accent;
	rt.on = t.on;
	return rt;
}

struct Gfx::Font {
	stbtt_fontinfo info;
	std::vector<uint8_t> data;
	float cap = 0.7f; // height of capitals, in ems
};

Gfx::Font* Gfx::faceFont(int f) {
	if (f <= F_SYS || f >= F_COUNT) return nullptr;
	if (!faceTried[f]) {
		faceTried[f] = true;
		static const char* files[] = {"", "ui/manrope-600", "ui/manrope-800", "ui/oswald-600", "ptserif/bold", "ui/onest-500", "ui/onest-800",
		                              "ui/golos-500", "ui/golos-800", "ui/handjet-600", "ui/pressstart-400"};
		auto* fo = new Font();
		int off;
		if (readAll(romfsPath(std::string("fonts/") + files[f] + ".ttf"), fo->data) && !fo->data.empty() &&
		    (off = stbtt_GetFontOffsetForIndex(fo->data.data(), 0)) >= 0 && stbtt_InitFont(&fo->info, fo->data.data(), off)) {
			int x0, y0, x1, y1;
			if (stbtt_GetCodepointBox(&fo->info, 0x41D, &x0, &y0, &x1, &y1)) fo->cap = y1 * stbtt_ScaleForMappingEmToPixels(&fo->info, 1);
			faces[f] = fo;
		} else {
			logLine(std::string("no skin font ") + files[f]);
			delete fo;
		}
	}
	return faces[f];
}

bool Gfx::init(SDL_Renderer* renderer) {
	r = renderer;
	for (auto& f : systemFonts()) {
		auto* fo = new Font();
		int off = stbtt_GetFontOffsetForIndex(f.first, 0);
		if (off >= 0 && stbtt_InitFont(&fo->info, f.first, off)) fonts.push_back(fo);
		else delete fo;
	}
	if (fonts.empty()) logLine("no system font");
	return !fonts.empty();
}

float Gfx::ascent(int px) {
	if (Font* f = faceFont(face)) return f->cap * px / 2;
	if (fonts.empty()) return px * 0.8f;
	int asc, desc, gap;
	stbtt_GetFontVMetrics(&fonts[0]->info, &asc, &desc, &gap);
	float sc = stbtt_ScaleForMappingEmToPixels(&fonts[0]->info, (float)px);
	return (asc + desc) * sc / 2; // distance from the middle line to the baseline
}

const Gfx::Glyph& Gfx::glyph(uint32_t cp, int px) {
	uint64_t key = ((uint64_t)face << 48) | ((uint64_t)px << 32) | cp;
	auto it = glyphs.find(key);
	if (it != glyphs.end()) return it->second;
	Glyph g;
	Font* f = nullptr;
	int gi = 0;
	if (Font* own = faceFont(face))
		if ((gi = stbtt_FindGlyphIndex(&own->info, (int)cp))) f = own;
	if (!f) for (auto* fo : fonts)
		if ((gi = stbtt_FindGlyphIndex(&fo->info, (int)cp))) {
			f = fo;
			break;
		}
	if (!f && !fonts.empty()) {
		f = fonts[0];
		gi = stbtt_FindGlyphIndex(&f->info, '?');
	}
	if (f) {
		float sc = stbtt_ScaleForMappingEmToPixels(&f->info, (float)px);
		int adv, lsb;
		stbtt_GetGlyphHMetrics(&f->info, gi, &adv, &lsb);
		g.adv = adv * sc;
		int x0, y0, x1, y1;
		stbtt_GetGlyphBitmapBox(&f->info, gi, sc, sc, &x0, &y0, &x1, &y1);
		g.w = x1 - x0;
		g.h = y1 - y0;
		g.xoff = x0;
		g.yoff = y0;
		if (g.w > 0 && g.h > 0) {
			std::vector<uint8_t> a((size_t)g.w * g.h);
			stbtt_MakeGlyphBitmap(&f->info, a.data(), g.w, g.h, g.w, sc, sc, gi);
			std::vector<uint32_t> rgba((size_t)g.w * g.h);
			for (size_t i = 0; i < a.size(); i++) rgba[i] = 0x00FFFFFFu | ((uint32_t)a[i] << 24);
			g.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, g.w, g.h);
			if (g.tex) {
				SDL_UpdateTexture(g.tex, nullptr, rgba.data(), g.w * 4);
				SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_BLEND);
			}
		}
	}
	return glyphs.emplace(key, g).first->second;
}

float Gfx::textW(const std::string& s, int px) {
	float w = 0;
	size_t i = 0;
	while (i < s.size()) w += glyph(nextCodepoint(s, i), px).adv;
	return w;
}

float Gfx::text(const std::string& s, float x, float y, int px, Color c, Align al) {
	float w = textW(s, px);
	if (al == Align::Center) x -= w / 2;
	else if (al == Align::Right) x -= w;
	float base = std::round(y + ascent(px));
	float pen = x;
	size_t i = 0;
	while (i < s.size()) {
		const Glyph& g = glyph(nextCodepoint(s, i), px);
		if (g.tex) {
			SDL_SetTextureColorMod(g.tex, c.r, c.g, c.b);
			SDL_SetTextureAlphaMod(g.tex, c.a);
			SDL_FRect d{std::round(pen + g.xoff), base + g.yoff, (float)g.w, (float)g.h};
			SDL_RenderCopyF(r, g.tex, nullptr, &d);
		}
		pen += g.adv;
	}
	return w;
}

void Gfx::textUp(const std::string& s, float cx, float cy, int px, Color c) {
	// the line starts at (ox, oy) and runs upwards
	float ox = std::round(cx + ascent(px)), oy = std::round(cy + textW(s, px) / 2), pen = 0;
	size_t i = 0;
	while (i < s.size()) {
		const Glyph& g = glyph(nextCodepoint(s, i), px);
		if (g.tex) {
			SDL_SetTextureColorMod(g.tex, c.r, c.g, c.b);
			SDL_SetTextureAlphaMod(g.tex, c.a);
			SDL_FRect d{ox + std::round(pen + g.xoff), oy + g.yoff, (float)g.w, (float)g.h};
			SDL_FPoint p{ox - d.x, oy - d.y};
			SDL_RenderCopyExF(r, g.tex, nullptr, &d, -90, &p, SDL_FLIP_NONE);
		}
		pen += g.adv;
	}
}

std::string Gfx::fit(const std::string& s, int px, float maxW) {
	if (textW(s, px) <= maxW) return s;
	const float ell = textW("…", px);
	std::string out;
	float w = 0;
	size_t i = 0;
	while (i < s.size()) {
		size_t st = i;
		uint32_t cp = nextCodepoint(s, i);
		float a = glyph(cp, px).adv;
		if (w + a + ell > maxW) break;
		w += a;
		out.append(s, st, i - st);
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	return out + "…";
}

void Gfx::fillRect(float x, float y, float w, float h, Color c) {
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
	SDL_FRect rc{x, y, w, h};
	SDL_RenderFillRectF(r, &rc);
}

static int segsFor(float rad) { return rad < 6 ? 3 : rad < 16 ? 6 : rad < 40 ? 10 : 20; }

static void arcPts(std::vector<SDL_FPoint>& pts, float cx, float cy, float rad, float a0, int N) {
	for (int i = 0; i <= N; i++) {
		float a = a0 + (float)M_PI / 2 * i / N;
		pts.push_back({cx + std::cos(a) * rad, cy + std::sin(a) * rad});
	}
}

/** Outline of a rounded rectangle; n = segments per corner (same n gives the same number of points). */
static std::vector<SDL_FPoint> rrPoints(float x, float y, float w, float h, float rad, int n) {
	std::vector<SDL_FPoint> pts;
	arcPts(pts, x + w - rad, y + rad, rad, -(float)M_PI / 2, n); // top right
	arcPts(pts, x + w - rad, y + h - rad, rad, 0, n);             // bottom right
	arcPts(pts, x + rad, y + h - rad, rad, (float)M_PI / 2, n);   // bottom left
	arcPts(pts, x + rad, y + rad, rad, (float)M_PI, n);           // top left
	return pts;
}

/** Moves every point of a closed outline (clockwise on the screen) outwards by d. */
static std::vector<SDL_FPoint> offsetPts(const std::vector<SDL_FPoint>& p, float d) {
	std::vector<SDL_FPoint> out(p.size());
	size_t n = p.size();
	for (size_t i = 0; i < n; i++) {
		size_t a = (i + n - 1) % n, b = (i + 1) % n;
		// skip points that lie on each other
		for (size_t k = 0; k < n && std::hypot(p[a].x - p[i].x, p[a].y - p[i].y) < 0.01f; k++) a = (a + n - 1) % n;
		for (size_t k = 0; k < n && std::hypot(p[b].x - p[i].x, p[b].y - p[i].y) < 0.01f; k++) b = (b + 1) % n;
		float x1 = p[i].x - p[a].x, y1 = p[i].y - p[a].y, x2 = p[b].x - p[i].x, y2 = p[b].y - p[i].y;
		float l1 = std::max(0.001f, std::hypot(x1, y1)), l2 = std::max(0.001f, std::hypot(x2, y2));
		float nx = y1 / l1 + y2 / l2, ny = -x1 / l1 - x2 / l2, l = std::hypot(nx, ny);
		if (l < 0.01f) {
			out[i] = p[i];
			continue;
		}
		nx /= l;
		ny /= l;
		float k = std::min(2.f, 1 / std::max(0.3f, nx * (y1 / l1) + ny * (-x1 / l1)));
		out[i] = {p[i].x + nx * d * k, p[i].y + ny * d * k};
	}
	return out;
}

/** The strip between two outlines with the same number of points. */
static void ring(SDL_Renderer* r, const std::vector<SDL_FPoint>& a, const std::vector<SDL_FPoint>& b, SDL_Color ca, SDL_Color cb) {
	std::vector<SDL_Vertex> v;
	std::vector<int> idx;
	int n = (int)a.size();
	for (int i = 0; i < n; i++) {
		v.push_back({a[i], ca, {0, 0}});
		v.push_back({b[i], cb, {0, 0}});
		int p = 2 * i, q = 2 * ((i + 1) % n);
		idx.insert(idx.end(), {p, p + 1, q, q, p + 1, q + 1});
	}
	SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::grad(float x, float y, float w, float h, Color tl, Color tr, Color br, Color bl) {
	auto sc = [](Color c) { return SDL_Color{c.r, c.g, c.b, c.a}; };
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_Vertex v[4] = {{{x, y}, sc(tl), {0, 0}}, {{x + w, y}, sc(tr), {0, 0}}, {{x + w, y + h}, sc(br), {0, 0}}, {{x, y + h}, sc(bl), {0, 0}}};
	int idx[6] = {0, 1, 2, 0, 2, 3};
	SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void Gfx::path(const std::vector<SDL_FPoint>& p, float lw, Color c) {
	for (size_t i = 0; i + 1 < p.size(); i++) line(p[i].x, p[i].y, p[i + 1].x, p[i + 1].y, lw, c);
	for (size_t i = 1; i + 1 < p.size(); i++) circle(p[i].x, p[i].y, lw / 2, c);
}

void Gfx::arc(float cx, float cy, float rad, float lw, float from, float to, Color c) {
	if (to <= from) return;
	int n = std::max(2, (int)std::ceil((to - from) * 96));
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	float e[4] = {rad - lw / 2 - 0.5f, rad - lw / 2 + 0.5f, rad + lw / 2 - 0.5f, rad + lw / 2 + 0.5f};
	std::vector<SDL_Vertex> v;
	std::vector<int> idx;
	for (int i = 0; i <= n; i++) {
		float a = (from + (to - from) * i / n) * 2 * (float)M_PI, s = std::sin(a), k = -std::cos(a);
		for (int j = 0; j < 4; j++) v.push_back({{cx + s * e[j], cy + k * e[j]}, {c.r, c.g, c.b, (uint8_t)(j == 0 || j == 3 ? 0 : c.a)}, {0, 0}});
		if (i < n)
			for (int j = 0; j < 3; j++) {
				int p = i * 4 + j;
				idx.insert(idx.end(), {p, p + 1, p + 4, p + 4, p + 1, p + 5});
			}
	}
	SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::fan(const std::vector<SDL_FPoint>& given, float cx, float cy, Color c) {
	std::vector<SDL_FPoint> inner;
	if (smooth) {
		inner = offsetPts(given, -0.5f);
		ring(r, inner, offsetPts(given, 0.5f), {c.r, c.g, c.b, c.a}, {c.r, c.g, c.b, 0});
	}
	const std::vector<SDL_FPoint>& pts = smooth ? inner : given;
	SDL_Color col{c.r, c.g, c.b, c.a};
	std::vector<SDL_Vertex> v;
	v.reserve(pts.size() + 1);
	v.push_back({{cx, cy}, col, {0, 0}});
	for (auto& p : pts) v.push_back({p, col, {0, 0}});
	std::vector<int> idx;
	for (size_t i = 1; i < v.size(); i++) {
		idx.push_back(0);
		idx.push_back((int)i);
		idx.push_back((int)(i + 1 < v.size() ? i + 1 : 1));
	}
	SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::fillRR(float x, float y, float w, float h, float rad, Color c) {
	if (w <= 0 || h <= 0) return;
	rad = std::max(0.f, std::min({rad, w / 2, h / 2}));
	if (rad < 1) return fillRect(x, y, w, h, c);
	fan(rrPoints(x, y, w, h, rad, segsFor(rad)), x + w / 2, y + h / 2, c);
}

void Gfx::strokeRR(float x, float y, float w, float h, float rad, Color c, float lw) {
	if (w <= 0 || h <= 0) return;
	rad = std::max(0.f, std::min({rad, w / 2, h / 2}));
	float hl = lw / 2;
	int n = segsFor(rad + hl);
	auto outer = rrPoints(x - hl, y - hl, w + lw, h + lw, rad + hl, n);
	auto inner = rrPoints(x + hl, y + hl, w - lw, h - lw, std::max(0.f, rad - hl), n);
	SDL_Color col{c.r, c.g, c.b, c.a};
	if (smooth && rad > 1) {
		SDL_Color no{c.r, c.g, c.b, 0};
		auto o1 = offsetPts(outer, -0.5f), i1 = offsetPts(inner, 0.5f);
		ring(r, o1, offsetPts(outer, 0.5f), col, no);
		ring(r, i1, offsetPts(inner, -0.5f), col, no);
		return ring(r, o1, i1, col, col);
	}
	std::vector<SDL_Vertex> v;
	for (size_t i = 0; i < outer.size(); i++) {
		v.push_back({outer[i], col, {0, 0}});
		v.push_back({inner[i], col, {0, 0}});
	}
	std::vector<int> idx;
	int np = (int)outer.size();
	for (int i = 0; i < np; i++) {
		int a = 2 * i, b = 2 * ((i + 1) % np);
		idx.insert(idx.end(), {a, a + 1, b, b, a + 1, b + 1});
	}
	SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::circle(float cx, float cy, float rad, Color c) { fillRR(cx - rad, cy - rad, rad * 2, rad * 2, rad, c); }

void Gfx::line(float x1, float y1, float x2, float y2, float lw, Color c) {
	float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.01f) return;
	float nx = -dy / len * lw / 2, ny = dx / len * lw / 2;
	SDL_Color col{c.r, c.g, c.b, c.a};
	if (smooth && std::fabs(dx) > 0.5f && std::fabs(dy) > 0.5f)
		return fan({{x1 - nx, y1 - ny}, {x2 - nx, y2 - ny}, {x2 + nx, y2 + ny}, {x1 + nx, y1 + ny}}, (x1 + x2) / 2, (y1 + y2) / 2, c);
	SDL_Vertex v[4] = {{{x1 + nx, y1 + ny}, col, {0, 0}}, {{x2 + nx, y2 + ny}, col, {0, 0}}, {{x2 - nx, y2 - ny}, col, {0, 0}}, {{x1 - nx, y1 - ny}, col, {0, 0}}};
	int idx[6] = {0, 1, 2, 0, 2, 3};
	SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

void Gfx::image(SDL_Texture* t, float x, float y, float w, float h, const SDL_Rect* src, uint8_t alpha) {
	if (!t) return;
	SDL_SetTextureAlphaMod(t, alpha);
	SDL_FRect d{x, y, w, h};
	SDL_RenderCopyF(r, t, src, &d);
}

void Gfx::imageRR(SDL_Texture* t, float x, float y, float w, float h, float rad, const SDL_Rect* src) {
	if (!t) return;
	int tw = 1, th = 1;
	SDL_QueryTexture(t, nullptr, nullptr, &tw, &th);
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
	if (src) u0 = src->x / (float)tw, v0 = src->y / (float)th, u1 = (src->x + src->w) / (float)tw, v1 = (src->y + src->h) / (float)th;
	SDL_SetTextureAlphaMod(t, 255);
	auto pts = rrPoints(x, y, w, h, rad, 8);
	std::vector<SDL_Vertex> v;
	std::vector<int> idx;
	auto put = [&](float px, float py) { v.push_back({{px, py}, {255, 255, 255, 255}, {u0 + (px - x) / w * (u1 - u0), v0 + (py - y) / h * (v1 - v0)}}); };
	put(x + w / 2, y + h / 2);
	for (auto& p : pts) put(p.x, p.y);
	int n = (int)pts.size();
	for (int i = 1; i <= n; i++) idx.insert(idx.end(), {0, i, i < n ? i + 1 : 1});
	SDL_RenderGeometry(r, t, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::clip(float x, float y, float w, float h) {
	SDL_Rect c{(int)std::floor(x), (int)std::floor(y), (int)std::ceil(w), (int)std::ceil(h)};
	SDL_RenderSetClipRect(r, &c);
}

void Gfx::unclip() { SDL_RenderSetClipRect(r, nullptr); }
