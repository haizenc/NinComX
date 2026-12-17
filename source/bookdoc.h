#pragma once
#include "zip.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

/** Inline text styles. */
enum : uint8_t { ST_ITALIC = 1, ST_BOLD = 2, ST_SUP = 4, ST_SMALL = 8, ST_MONO = 16 };

struct Run {
	std::string text;
	uint8_t style = 0;
	int link = -1; // index into BookDoc::links
};

struct Block {
	enum Kind : uint8_t { Para, Heading, Image, Rule, Gap };
	Kind kind = Para;
	uint8_t align = 0;  // 0 justify, 1 left, 2 center, 3 right
	uint8_t level = 0;  // heading level 1..6
	uint8_t margin = 0; // left (and right) margin in em, for quotes and poems
	bool indent = true; // first line indent
	bool keep = false;  // keep whitespace and line breaks (poems, pre)
	float size = 1;     // font size relative to the body text
	float before = 0;   // space before, in lines
	std::vector<Run> runs;
	std::string image; // image reference (path inside the EPUB or FB2 binary id)
	int iw = 0, ih = 0;
	int chars = 0; // number of bytes of text
};

/** The text of a block, all runs together (byte offsets match the typesetter). */
std::string blockText(const Block& b);

struct Chapter {
	std::string title, file;
	std::vector<Block> blocks;
	long chars = 0;
};

struct TocItem {
	std::string title;
	int chapter = 0, block = 0, level = 0;
};

struct Link {
	std::string target; // "file#id" or "#id"
	bool note = false;
};

class BookDoc {
public:
	std::string path, title, author, lang, coverRef;
	std::string series; // the series the book belongs to, if the file says so
	double seriesNo = 0;
	std::vector<Chapter> chapters;
	std::vector<TocItem> toc;
	std::vector<Link> links;
	std::map<std::string, std::string> notes;              // link target -> note text
	std::map<std::string, std::pair<int, int>> anchors; // "file#id" -> chapter, block
	long totalChars = 0;

	bool load(const std::string& path, std::string& err);
	/** Bytes of an image referenced by the book (thread-safe after load). */
	bool image(const std::string& ref, std::vector<uint8_t>& out) const;
	/** Position of a chapter start in the whole book, 0..1. */
	double chapterStart(int c) const;

private:
	bool epub = false;
	std::vector<ZipEntry> zip;
	std::map<std::string, size_t> zipIndex;
	std::map<std::string, std::string> binaries; // FB2: id -> base64
	bool loadEpub(std::string& err);
	bool loadFb2(const std::string& xml, std::string& err);
	bool loadTxt(const std::string& data);
	void finish();
	friend struct EpubParser;
	friend struct Fb2Parser;
};

/** Title, author and cover only (for the library). */
struct BookMeta {
	std::string title, author, series;
	double seriesNo = 0;
	std::vector<uint8_t> cover;
};
bool loadBookMeta(const std::string& path, BookMeta& out, bool wantCover);
/** File types the book library shows. */
bool isBookFile(const std::string& name);
/** Width and height from the header of a JPEG / PNG / GIF / WEBP picture. */
bool imageSize(const uint8_t* d, size_t n, int& w, int& h);
