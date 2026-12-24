#pragma once
#include <SDL.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct Color {
	uint8_t r = 0, g = 0, b = 0, a = 255;
};
Color hex(const char* s, uint8_t a = 255);
inline Color rgba(int r, int g, int b, int a = 255) { return Color{(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a}; }

struct Theme {
	Color bg, bar, card, raised, track, text, muted, accent, on, ibg, itx, ok;
};
/** Current theme: the one from the settings, or the colours of the chosen skin outside the readers. */
const Theme& T();
/** Readers count themselves here: while one is open the skin's colours stay out of it. */
extern int gReadersOpen;
const Theme& themeById(const std::string& id);
static const char* const THEME_IDS[] = {"dark", "mono", "graphite", "paper"};
static const char* const THEME_NAMES[] = {"Тёмная", "Манга (ч/б)", "Графит", "Бумага"};
/** Theme of the reader: always dark, only the accent follows the chosen theme. */
const Theme& RT();

enum class Align { Left, Center, Right };

/** Typefaces of the skins (assets/fonts/ui); the system font fills in missing characters. */
enum Face : int { F_SYS, F_MANROPE, F_MANROPE_B, F_OSWALD, F_SERIF, F_ONEST, F_ONEST_B, F_GOLOS, F_GOLOS_B, F_HANDJET, F_PRESS, F_COUNT };

Color mix(Color a, Color b, float t);
/** Relative luminance 0..1, for choosing dark or light text. */
float luma(Color c);

/** Drawing on the logical (possibly rotated) screen. */
class Gfx {
public:
	SDL_Renderer* r = nullptr;
	/** Typeface used by text, textW and fit. */
	int face = F_SYS;
	/** Soft edges for rounded shapes, circles, lines and polygons. */
	bool smooth = false;
	bool init(SDL_Renderer* renderer);
	void fillRect(float x, float y, float w, float h, Color c);
	void fillRR(float x, float y, float w, float h, float rad, Color c);
	void strokeRR(float x, float y, float w, float h, float rad, Color c, float lw = 3);
	void circle(float cx, float cy, float rad, Color c);
	void line(float x1, float y1, float x2, float y2, float lw, Color c);
	/** Text drawn with its vertical middle at y. Returns the width. */
	float text(const std::string& s, float x, float y, int px, Color c, Align al = Align::Left);
	float textW(const std::string& s, int px);
	/** Text turned to read from the bottom up, centred on (cx, cy). */
	void textUp(const std::string& s, float cx, float cy, int px, Color c);
	/** Cuts a string with an ellipsis so that it fits into maxW pixels. */
	std::string fit(const std::string& s, int px, float maxW);
	void image(SDL_Texture* t, float x, float y, float w, float h, const SDL_Rect* src = nullptr, uint8_t alpha = 255);
	/** A rectangle with a colour in every corner: top left, top right, bottom right, bottom left. */
	void grad(float x, float y, float w, float h, Color tl, Color tr, Color br, Color bl);
	/** A thick line through several points with round joints. */
	void path(const std::vector<SDL_FPoint>& pts, float lw, Color c);
	/** Part of a ring, clockwise from the top; from and to are fractions of a turn. */
	void arc(float cx, float cy, float rad, float lw, float from, float to, Color c);
	/** A picture with rounded corners. */
	void imageRR(SDL_Texture* t, float x, float y, float w, float h, float rad, const SDL_Rect* src = nullptr);
	void clip(float x, float y, float w, float h);
	void unclip();
	/** A filled polygon, drawn as a fan around (cx, cy). */
	void fan(const std::vector<SDL_FPoint>& pts, float cx, float cy, Color c);

private:
	struct Glyph {
		SDL_Texture* tex = nullptr;
		int w = 0, h = 0, xoff = 0, yoff = 0;
		float adv = 0;
	};
	struct Font;
	std::vector<Font*> fonts;
	Font* faces[F_COUNT] = {};
	bool faceTried[F_COUNT] = {};
	Font* faceFont(int f);
	std::unordered_map<uint64_t, Glyph> glyphs;
	const Glyph& glyph(uint32_t cp, int px);
	float ascent(int px);
};

extern Gfx G;
