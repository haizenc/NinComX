#pragma once
#include "library.h"
#include <SDL.h>
#include <memory>

/** Cover of a series at exactly w×h, or null while it is being prepared. */
SDL_Texture* coverTexture(Series& s, int w, int h);
void dropCover(const std::string& seriesPath);
