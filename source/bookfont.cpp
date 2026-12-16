#include "bookfont.h"
#include "platform.h"
#include "stb_truetype.h"
#include "util.h"
#include <cmath>
#include <map>

BookFonts BF;

struct BookFonts::Face {
	std::vector<uint8_t> data;
	const uint8_t* ptr = nullptr;
	stbtt_fontinfo info;
};

static const char* USER_FONTS = "sdmc:/switch/nincomx/fonts";

bool BookFonts::init() {
	static const char* builtin[][2] = {{"ptserif", "PT Serif"}, {"ptsans", "PT Sans"},       {"spectral", "Spectral"},
	                                   {"oldstandard", "Old Standard"}, {"plexserif", "IBM Plex Serif"}, {"firasans", "Fira Sans"}};
	static const char* styleFiles[] = {"regular.ttf", "bold.ttf", "italic.ttf", "bolditalic.ttf"};
	for (auto& b : builtin) {
		FontFamily f;
		f.id = b[0];
		f.name = b[1];
		for (int s = 0; s < 4; s++) f.files[s] = romfsPath(std::string("fonts/") + b[0] + "/" + styleFiles[s]);
		fams.push_back(f);
	}
	// the user's own fonts: Name-Regular.ttf, Name-Bold.otf, Name-Italic.ttf ... grouped by name
	std::map<std::string, FontFamily> user;
	for (auto& n : listNames(USER_FONTS)) {
		std::string low = lowerAscii(n);
		if (low.size() < 5 || (low.compare(low.size() - 4, 4, ".ttf") != 0 && low.compare(low.size() - 4, 4, ".otf") != 0)) continue;
		std::string base = n.substr(0, n.size() - 4), lb = low.substr(0, low.size() - 4);
		int style = 0;
		bool bold = lb.find("bold") != std::string::npos || lb.find("black") != std::string::npos || lb.find("heavy") != std::string::npos;
		bool italic = lb.find("italic") != std::string::npos || lb.find("oblique") != std::string::npos;
		style = (bold ? 1 : 0) + (italic ? 2 : 0);
		size_t cut = base.find_last_of("-_ ");
		std::string family = cut != std::string::npos && cut > 0 ? base.substr(0, cut) : base;
		if (cut != std::string::npos && cut > 0) {
			std::string suffix = lowerAscii(base.substr(cut + 1));
			// "Book-Regular" keeps "Book"; a name without a style word keeps the whole name
			if (suffix.find("regular") == std::string::npos && suffix.find("bold") == std::string::npos && suffix.find("italic") == std::string::npos &&
			    suffix.find("oblique") == std::string::npos && suffix.find("book") == std::string::npos && suffix.find("roman") == std::string::npos &&
			    suffix.find("black") == std::string::npos)
				family = base;
		}
		FontFamily& f = user[lowerAscii(family)];
		f.id = "user:" + lowerAscii(family);
		f.name = family;
		f.user = true;
		if (f.files[style].empty()) f.files[style] = std::string(USER_FONTS) + "/" + n;
	}
	for (auto& [k, f] : user) {
		if (f.files[0].empty())
			for (int s = 1; s < 4; s++)
				if (!f.files[s].empty()) {
					f.files[0] = f.files[s];
					break;
				}
		fams.push_back(f);
	}
	faces.assign(fams.size() * 4, nullptr);
	tried.assign(fams.size() * 4, false);
	for (auto& f : systemFonts()) {
		Face* fc = new Face();
		int off = stbtt_GetFontOffsetForIndex(f.first, 0);
		if (off >= 0 && stbtt_InitFont(&fc->info, f.first, off)) {
			fc->ptr = f.first;
			fallback.push_back(fc);
		} else delete fc;
	}
	std::lock_guard<std::mutex> lk(m);
	if (!faceAt(0)) logLine("book fonts: PT Serif not found in romfs");
	if (!user.empty()) logLine("user fonts: " + std::to_string(user.size()) + " families");
	return true;
}

int BookFonts::familyIndex(const std::string& id) const {
	std::string i = id == "serif" ? "ptserif" : id == "sans" ? "ptsans" : id;
	for (size_t k = 0; k < fams.size(); k++)
		if (fams[k].id == i) return (int)k;
	return 0;
}

int BookFonts::face(int family, uint8_t style) {
	if (style & 16) return 1 * 4; // monospace text: plain PT Sans
	int f = family * 4;
	if (style & 2) f += 1;
	if (style & 1) f += 2;
	return f;
}

BookFonts::Face* BookFonts::faceAt(int face) {
	if (face < 0 || face >= (int)faces.size()) return nullptr;
	if (tried[face]) return faces[face];
	tried[face] = true;
	const std::string& file = fams[face / 4].files[face % 4];
	if (file.empty()) return nullptr;
	Face* fc = new Face();
	if (readAll(file, fc->data) && !fc->data.empty()) {
		int off = stbtt_GetFontOffsetForIndex(fc->data.data(), 0);
		if (off >= 0 && stbtt_InitFont(&fc->info, fc->data.data(), off)) {
			fc->ptr = fc->data.data();
			faces[face] = fc;
			return fc;
		}
	}
	logLine("font not loaded: " + file);
	delete fc;
	return nullptr;
}

BookFonts::Face* BookFonts::pick(int face, uint32_t cp, int& gi) {
	// the requested style, the regular face of the family, PT Serif, then the system fonts
	int fam = face / 4;
	int st = face % 4;
	int tries[] = {face, fam * 4 + (st & 1), fam * 4, st, 0};
	for (int t : tries) {
		Face* f = faceAt(t);
		if (f && (gi = stbtt_FindGlyphIndex(&f->info, (int)cp))) return f;
	}
	for (Face* f : fallback)
		if ((gi = stbtt_FindGlyphIndex(&f->info, (int)cp))) return f;
	Face* f = faceAt(face);
	if (!f) f = faceAt(0);
	if (!f && !fallback.empty()) f = fallback[0];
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
	std::lock_guard<std::mutex> lk(m);
	Face* f = faceAt(face);
	if (!f) f = faceAt((face / 4) * 4);
	if (!f) f = faceAt(0);
	if (!f && !fallback.empty()) f = fallback[0];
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
