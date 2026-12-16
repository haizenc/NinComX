#pragma once
#include "gfx.h"
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

/** A typeface for book text: built in (romfs) or added by the user (sdmc:/switch/nincomx/fonts). */
struct FontFamily {
	std::string id, name;
	bool user = false;
	std::string files[4]; // regular, bold, italic, bold italic ("" = missing)
};

/** Fonts for book text in four styles; the system font is the fallback for missing characters. */
class BookFonts {
public:
	bool init();
	const std::vector<FontFamily>& families() const { return fams; }
	/** Index of a family by its id; legacy "serif" / "sans" are understood. 0 if unknown. */
	int familyIndex(const std::string& id) const;
	/** Face index for a family and a text style (bold +1, italic +2). */
	static int face(int family, uint8_t style);
	/** Width of a character (thread-safe). */
	float advance(int face, uint32_t cp, int px);
	float width(int face, const std::string& s, int px);
	/** Ascent (positive) and descent (negative) in pixels. */
	void vmetrics(int face, int px, float& asc, float& desc);
	/** Draws a string with its baseline at y (main thread). */
	void draw(const std::string& s, float x, float y, int face, int px, Color c);
	void clearGlyphs();

private:
	struct Face;
	std::vector<FontFamily> fams;
	std::vector<Face*> faces; // family * 4 + style, loaded on first use
	std::vector<bool> tried;
	std::vector<Face*> fallback; // system fonts
	std::mutex m;
	std::unordered_map<uint64_t, float> adv;
	struct Glyph {
		SDL_Texture* tex = nullptr;
		int w = 0, h = 0, xoff = 0, yoff = 0;
	};
	std::unordered_map<uint64_t, Glyph> glyphs;
	Face* faceAt(int face); // needs m
	Face* pick(int face, uint32_t cp, int& gi); // needs m
	const Glyph& glyph(int face, uint32_t cp, int px);
};

extern BookFonts BF;
