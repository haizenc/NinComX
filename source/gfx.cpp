#include "gfx.h"
#include "library.h"
#include "platform.h"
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

const Theme& T() { return themeById(sget("theme", "dark")); }

const Theme& RT() {
	static Theme rt;
	const Theme& t = T();
	if (&t == &PAPER) return DARK;
	rt = DARK;
	rt.accent = t.accent;
	rt.on = t.on;
	return rt;
}

struct Gfx::Font {
	stbtt_fontinfo info;
};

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
	if (fonts.empty()) return px * 0.8f;
	int asc, desc, gap;
	stbtt_GetFontVMetrics(&fonts[0]->info, &asc, &desc, &gap);
	float sc = stbtt_ScaleForMappingEmToPixels(&fonts[0]->info, (float)px);
	return (asc + desc) * sc / 2; // distance from the middle line to the baseline
}

const Gfx::Glyph& Gfx::glyph(uint32_t cp, int px) {
	uint64_t key = ((uint64_t)px << 32) | cp;
	auto it = glyphs.find(key);
	if (it != glyphs.end()) return it->second;
	Glyph g;
	Font* f = nullptr;
	int gi = 0;
	for (auto* fo : fonts)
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

static int segsFor(float rad) { return rad < 6 ? 3 : rad < 16 ? 6 : 10; }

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

void Gfx::fan(const std::vector<SDL_FPoint>& pts, float cx, float cy, Color c) {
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

void Gfx::clip(float x, float y, float w, float h) {
	SDL_Rect c{(int)std::floor(x), (int)std::floor(y), (int)std::ceil(w), (int)std::ceil(h)};
	SDL_RenderSetClipRect(r, &c);
}

void Gfx::unclip() { SDL_RenderSetClipRect(r, nullptr); }
