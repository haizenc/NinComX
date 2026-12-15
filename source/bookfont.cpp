#include "bookfont.h"
#include "platform.h"
#include "stb_truetype.h"
#include "util.h"
#include <cmath>

BookFonts BF;

struct BookFonts::Face {
	std::vector<uint8_t> data;
	const uint8_t* ptr = nullptr;
	stbtt_fontinfo info;
};

bool BookFonts::init() {
	static const char* files[] = {"serif.ttf", "serif-b.ttf", "serif-i.ttf", "serif-bi.ttf", "sans.ttf", "sans-b.ttf", "sans-i.ttf", "sans-bi.ttf"};
	int ok = 0;
	for (auto f : files) {
		Face* fc = new Face();
		if (readAll(romfsPath(std::string("fonts/") + f), fc->data) && stbtt_InitFont(&fc->info, fc->data.data(), stbtt_GetFontOffsetForIndex(fc->data.data(), 0))) {
			fc->ptr = fc->data.data();
			faces.push_back(fc);
			ok++;
		} else {
			delete fc;
			faces.push_back(nullptr);
		}
	}
	for (auto& f : systemFonts()) {
		Face* fc = new Face();
		int off = stbtt_GetFontOffsetForIndex(f.first, 0);
		if (off >= 0 && stbtt_InitFont(&fc->info, f.first, off)) {
			fc->ptr = f.first;
			fallback.push_back(fc);
		} else delete fc;
	}
	if (ok < 8) logLine("book fonts: " + std::to_string(ok) + " of 8 loaded");
	return ok > 0 || !fallback.empty();
}

int BookFonts::face(bool serif, uint8_t style) {
	int f = serif ? 0 : 4;
	if (style & 16) return 4; // monospace: plain sans
	if (style & 2) f += 1;
	if (style & 1) f += 2;
	return f;
}

BookFonts::Face* BookFonts::pick(int face, uint32_t cp, int& gi) {
	// the requested style, then the regular face of the family, then the system fonts
	int tries[] = {face, face & 4, (face & 4) ^ 4};
	for (int t : tries) {
		Face* f = t < (int)faces.size() ? faces[t] : nullptr;
		if (f && (gi = stbtt_FindGlyphIndex(&f->info, (int)cp))) return f;
	}
	for (Face* f : fallback)
		if ((gi = stbtt_FindGlyphIndex(&f->info, (int)cp))) return f;
	Face* f = faces.size() > (size_t)face && faces[face] ? faces[face] : (fallback.empty() ? nullptr : fallback[0]);
	gi = f ? stbtt_FindGlyphIndex(&f->info, '?') : 0;
	return f;
}

float BookFonts::advance(int face, uint32_t cp, int px) {
	if (cp == 0xAD || cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0xFEFF) return 0;
	if (cp == 0xA0) cp = ' ';
	uint64_t key = (uint64_t)face << 48 | (uint64_t)px << 32 | cp;
	std::lock_guard<std::mutex> lk(m);
	auto it = adv.find(key);
	if (it != adv.end()) return it->second;
	int gi = 0;
	Face* f = pick(face, cp, gi);
	float a = 0;
	if (f) {
		int aw, lsb;
		stbtt_GetGlyphHMetrics(&f->info, gi, &aw, &lsb);
		a = aw * stbtt_ScaleForMappingEmToPixels(&f->info, (float)px);
	}
	adv[key] = a;
	return a;
}

float BookFonts::width(int face, const std::string& s, int px) {
	float w = 0;
	size_t i = 0;
	while (i < s.size()) w += advance(face, nextCodepoint(s, i), px);
	return w;
}

void BookFonts::vmetrics(int face, int px, float& asc, float& desc) {
	Face* f = face < (int)faces.size() && faces[face] ? faces[face] : (fallback.empty() ? nullptr : fallback[0]);
	if (!f) {
		asc = px * 0.8f;
		desc = -px * 0.2f;
		return;
	}
	int a, d, g;
	stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
	float sc = stbtt_ScaleForMappingEmToPixels(&f->info, (float)px);
	asc = a * sc;
	desc = d * sc;
}

const BookFonts::Glyph& BookFonts::glyph(int face, uint32_t cp, int px) {
	uint64_t key = (uint64_t)face << 48 | (uint64_t)px << 32 | cp;
	auto it = glyphs.find(key);
	if (it != glyphs.end()) return it->second;
	Glyph g;
	int gi = 0;
	Face* f;
	{
		std::lock_guard<std::mutex> lk(m);
		f = pick(face, cp == 0xA0 ? ' ' : cp, gi);
	}
	if (f && cp != 0xAD) {
		float sc = stbtt_ScaleForMappingEmToPixels(&f->info, (float)px);
		int aw, lsb;
		stbtt_GetGlyphHMetrics(&f->info, gi, &aw, &lsb);
		g.adv = aw * sc;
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
			g.tex = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, g.w, g.h);
			if (g.tex) {
				SDL_UpdateTexture(g.tex, nullptr, rgba.data(), g.w * 4);
				SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_BLEND);
			}
		}
	}
	return glyphs.emplace(key, g).first->second;
}

void BookFonts::draw(const std::string& s, float x, float y, int face, int px, Color c) {
	float pen = x;
	size_t i = 0;
	while (i < s.size()) {
		uint32_t cp = nextCodepoint(s, i);
		const Glyph& g = glyph(face, cp, px);
		if (g.tex) {
			SDL_SetTextureColorMod(g.tex, c.r, c.g, c.b);
			SDL_SetTextureAlphaMod(g.tex, c.a);
			SDL_FRect d{std::round(pen + g.xoff), std::round(y) + g.yoff, (float)g.w, (float)g.h};
			SDL_RenderCopyF(G.r, g.tex, nullptr, &d);
		}
		pen += advance(face, cp, px);
	}
}

void BookFonts::clearGlyphs() {
	for (auto& [k, g] : glyphs)
		if (g.tex) SDL_DestroyTexture(g.tex);
	glyphs.clear();
}
