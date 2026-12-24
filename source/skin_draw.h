#pragma once
// Drawing helpers shared by the skins.
#include "gfx.h"
#include "i18n.h"
#include "skin.h"

namespace sk {
float text(int face, const std::string& s, float x, float y, int px, Color c, Align al = Align::Left);
float width(int face, const std::string& s, int px);
std::string fit(int face, const std::string& s, int px, float maxW);
/** Breaks a text into at most n lines; the last one gets an ellipsis when it does not fit. */
std::vector<std::string> wrap(int face, const std::string& s, int px, float maxW, int n);
/** Draws wrapped lines from the top y; returns the height used. */
float lines(int face, const std::string& s, float x, float y, int px, float lh, float maxW, int n, Color c, Align al = Align::Left);
/** Cover of a comic or a book, or a drawn one while there is none. */
void cover(const LibEntry& e, float x, float y, float w, float h, float rad = 0, bool pixels = false);
/** Main colour of the cover. */
Color tone(const LibEntry& e);
/** A text colour that reads well on bg. */
Color inkOn(Color bg);
void star(float cx, float cy, float r, Color c);
void check(float cx, float cy, float size, float lw, Color c);
/** A ribbon bookmark hanging from y. */
void ribbon(float x, float y, float w, float h, Color c);
/** The A button and a label in a coloured plate; returns the width. */
float button(int face, const std::string& label, float x, float y, float h, float rad, int px, Color bg, Color fg, bool key = true);
/** "Read", "Read on" or "Read again". */
std::string verb(const LibEntry& e);
/** Minutes to the end of the chapter at the usual speed, 0 = unknown. */
int minutesLeft(const LibEntry& e);
uint32_t hash(const std::string& s);
inline Color C(const char* s, int a = 255) { return hex(s, (uint8_t)a); }
/** Entries being read, latest first. */
std::vector<int> readingNow(const std::vector<LibEntry>& v);
/** Entries by the time they were read or added, latest first. */
std::vector<int> latest(const std::vector<LibEntry>& v);
struct Shelfful {
	std::string name;
	std::vector<int> refs;
};
/** Books by author (or by series), in the order of the names; books without one come last. */
std::vector<Shelfful> grouped(const std::vector<LibEntry>& v, bool series);
/** "Dostoevsky" from "F. M. Dostoevsky". */
std::string surname(const std::string& author);
} // namespace sk

std::unique_ptr<SkinUi> makeShelf();
std::unique_ptr<SkinUi> makeCinema();
std::unique_ptr<SkinUi> makeMetro();
std::unique_ptr<SkinUi> makeQuest();
