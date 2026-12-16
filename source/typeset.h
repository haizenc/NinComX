#pragma once
#include "bookdoc.h"
#include <string>
#include <vector>

struct TypeSettings {
	int px = 26;           // body text size
	float line = 1.45f;    // line height, in text sizes
	int W = 720, H = 1200; // page size
	int mx = 40, my = 50;  // margins (top and bottom include room for the header and footer)
	int family = 0; // index in BF.families()
	bool justify = true, hyphen = true, indent = true;
	float paraGap = 0; // space between paragraphs, in lines
	bool operator==(const TypeSettings& o) const {
		return px == o.px && line == o.line && W == o.W && H == o.H && mx == o.mx && my == o.my && family == o.family && justify == o.justify &&
		       hyphen == o.hyphen && indent == o.indent && paraGap == o.paraGap;
	}
	bool operator!=(const TypeSettings& o) const { return !(*this == o); }
};

/** One positioned piece of a page. */
struct Frag {
	enum Kind : uint8_t { Text, Image, Rule } kind = Text;
	float x = 0, y = 0; // text: baseline start; image / rule: top left
	float w = 0, h = 0;
	std::string text;
	uint8_t face = 0, px = 0;
	bool dim = false; // footnote marks and links are drawn in the accent colour
	int link = -1, block = -1;
	int off = -1; // byte offset of the text in its block (text only)
};

struct Page {
	std::vector<Frag> frags;
	int block = 0, offset = 0; // where the page starts in the chapter
};

std::vector<Page> paginate(const BookDoc& doc, int chapter, const TypeSettings& ts);
/** Index of the page that contains the position. */
int pageAt(const std::vector<Page>& pages, int block, int offset);
