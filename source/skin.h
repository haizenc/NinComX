#pragma once
#include "app.h"
#include "library.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

/** Looks of the library (home, comics, books). The readers are the same in all of them. */
enum { SKIN_CLASSIC, SKIN_SHELF, SKIN_CINEMA, SKIN_METRO, SKIN_QUEST, SKIN_COUNT };

int skinId();
const char* skinName(int i);
void setSkin(int i);
/** The skins are drawn for the landscape position; the portrait one keeps the classic layout. */
inline bool skinOn() { return skinId() != SKIN_CLASSIC && app::rot() == 0; }

struct BookItem;
using SeriesPtr = std::shared_ptr<Series>;

/** A comic series or a book, with everything the skins show about it. */
struct LibEntry {
	bool book = false;
	SeriesPtr s;      // comics
	std::string path; // folder or file
	std::string title, author, series;
	double seriesNo = 0;
	std::string chapter; // the chapter read last (comics)
	int page = 0, pages = 0;
	int cur = 0, total = 0; // chapters (comics)
	float pct = 0;
	bool started = false, done = false, fav = false, want = false;
	double t = 0, added = 0;
	int rank = 0; // position in the alphabet, a stable number for colours

	bool reading() const { return started && !done; }
	/** "Chapter 47, page 12 of 38" or "5%". */
	std::string where() const;
	/** "chapter 47 of 52", "finished", "not started". */
	std::string status() const;
};

std::vector<LibEntry> comicEntries(const std::vector<SeriesPtr>& list);
std::vector<LibEntry> bookEntries(const std::vector<BookItem>& list);
/** Every book in the library with its data (for the home tab). */
std::vector<BookItem> allBooks();
/** Grows whenever a title, a colour or a number of chapters was found in the background. */
extern int gLibRev;

struct LibModel {
	int tab = 0; // 0 home, 1 comics, 2 books
	std::vector<LibEntry> items;
	std::string order;  // "recent first · reading"
	std::string sort;   // id of the sorting (books)
	std::string query;  // search text
	bool filtered = false;
};

/** Draws one tab in one of the skins and moves the selection around. */
class SkinUi {
public:
	static std::unique_ptr<SkinUi> make(int skin);
	virtual ~SkinUi() {}
	int skin = 0;
	std::function<void(const LibEntry&, bool list)> open; // list = show the chapters instead of reading on
	std::function<void()> menu, search;

	void set(LibModel&& model);
	void draw(float W, float H);
	/** Returns false when the key means nothing here. */
	bool key(Key k);
	void tap(float x, float y);
	void drag(float dx, float dy, float x, float y);
	/** The chosen comic or book, or null. */
	const LibEntry* current() const;
	void select(const std::string& path);

protected:
	LibModel m;
	struct Box {
		std::string uid;
		int ref; // entry, -1 = none
		float x, y, w, h;
		int act;  // Act
		int row;  // horizontally scrolling row, -1 = none
		bool v;   // scrolls vertically
	};
	enum Act { Read, Go, List, Tab0, Tab1, Tab2, Settings, Search, Upload, Statistics };
	std::vector<Box> boxes;
	std::string cur;
	int ref = -1; // the entry chosen last, also while a button is chosen

	float vPos = 0, vTo = 0, vTop = 0, vBottom = 720, vMax = 0;
	struct Row {
		float pos = 0, to = 0, left = 0, right = 1280, max = 0, y = 0, h = 0;
	};
	std::map<int, Row> rows;

	virtual void paint(float W, float H) = 0;
	/** Background and navigation only (nothing to show). */
	virtual void frame(float W, float H) = 0;
	virtual Color ink() const = 0;
	virtual Color dim() const = 0;
	virtual int font(bool bold) const = 0;

	bool is(const std::string& uid) const { return cur == uid; }
	void box(const std::string& uid, int ref, float x, float y, float w, float h, int act = Read, int row = -1, bool v = false);
	void activate(const Box& b);

private:
	bool reveal = true, dragged = false;
	const Box* find(const std::string& uid) const;
	void empty(float W, float H);
};
