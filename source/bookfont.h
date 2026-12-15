#pragma once
#include "gfx.h"
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

/** Fonts for book text: PT Serif and PT Sans in four styles, the system font as a fallback. */
class BookFonts {
public:
	bool init();
	/** Face index: 0..3 serif (regular, bold, italic, bold italic), 4..7 sans. */
	static int face(bool serif, uint8_t style);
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
	std::vector<Face*> faces;    // 8 book faces (may be null)
	std::vector<Face*> fallback; // system fonts
	std::mutex m;
	std::unordered_map<uint64_t, float> adv;
	struct Glyph {
		SDL_Texture* tex = nullptr;
		int w = 0, h = 0, xoff = 0, yoff = 0;
		float adv = 0;
	};
	std::unordered_map<uint64_t, Glyph> glyphs;
	Face* pick(int face, uint32_t cp, int& gi);
	const Glyph& glyph(int face, uint32_t cp, int px);
};

extern BookFonts BF;
