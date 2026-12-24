#pragma once
#include "gfx.h"
#include "image.h"
#include "library.h"
#include <SDL.h>
#include <map>
#include <memory>
#include <tuple>

/** Textures of one cover in the sizes used lately, plain or as pixel art. */
class CoverTextures {
public:
	SDL_Texture* get(const Img& img, int w, int h, bool pixels = false);
	void clear();

private:
	std::map<std::tuple<int, int, bool>, SDL_Texture*> t;
};

/** Cover of a series at exactly w×h, or null while it is being prepared. */
SDL_Texture* coverTexture(Series& s, int w, int h, bool pixels = false);
void dropCover(const std::string& seriesPath);
/** Main colour of the cover; false while it is not known yet (the cover is then loaded). */
bool seriesTone(Series& s, Color& out);
/** Remembers the main colour of a series (main thread). */
void storeTone(const std::string& path, uint32_t rgb);

/** A wide strip of the first page (comics) or the cover (books), or null while it is prepared or missing. */
SDL_Texture* heroTexture(const std::string& path, bool book, bool single, int& w, int& h);
