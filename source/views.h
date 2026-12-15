#pragma once
#include "app.h"
#include "image.h"
#include "library.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

using SeriesPtr = std::shared_ptr<Series>;

/** Called by the cover loader with the book counts it found. */
void coverProbed(const std::string& seriesPath, const Probe& p);

class HomeView : public View {
public:
	HomeView();
	~HomeView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void enter() override;
	void onProbe(const std::string& path, const Probe& p);

private:
	struct Layout {
		float pad, gap, colW, coverH, tileH, contY, gridY, viewH;
		int cols;
	};
	std::vector<SeriesPtr> items, all;
	std::string query;
	std::map<std::string, Stats> stats;
	int sel = 0; // -1 = the "continue" strip
	float scroll = 0;
	void reload();
	void refresh();
	Layout layout(float W, float H);
	void ensureVisible(const Layout& L);
	void clampScroll(const Layout& L);
	SeriesPtr contSeries(std::string& book, Progress& pr);
	void open(SeriesPtr s, const std::string& book = "");
	void drawTile(int i, const Layout& L);
	void menu();
	void search();
	void rename(SeriesPtr s);
	void askDelete(SeriesPtr s);
	void selectPath(const std::string& path);
};

class SeriesView : public View {
public:
	explicit SeriesView(SeriesPtr s);
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void enter() override;

private:
	SeriesPtr s;
	int group = 0, sel = 0;
	float scroll = 0;
	std::vector<std::pair<float, float>> chips;
	bool vols() const { return s->groups.size() > 1; }
	std::vector<Book>& list();
	void read(int i);
	void setGroup(int d);
	void askDelete();
	struct Geo {
		bool wide;
		float listX, listY, listW, listH, chipsY;
	};
	Geo geo(float W, float H);
	void ensureVisible(const Geo& g);
};

class ReaderView : public View {
public:
	ReaderView(SeriesPtr s, Loc loc);
	~ReaderView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void dragEnd(float dx, float dy) override;
	void pinch(float k, float x, float y) override;
	void analog(float lx, float ly, float rx, float ry, float dt) override;
	void enter() override;
	void update() override;
	bool ownsY() override { return true; }

private:
	struct Slot {
		std::shared_ptr<Img> full;
		IRect crop;
		bool hasCrop = false, loading = false, scaling = false;
		SDL_Texture* tex = nullptr;
		int tw = 0, th = 0;
		IRect texSrc;
		int fxv = -1;    // picture settings the texture was made with
		uint32_t bg = 0; // colour of the page edges
		std::string error;
	};
	struct Rest {
		float x, y, w, h;
	};
	SeriesPtr s;
	Loc loc;
	Book book;
	std::shared_ptr<OpenBook> ob;
	std::shared_ptr<bool> alive;
	bool ready = false, closed = false;
	int index = 0, maxSeen = -1, spreadShown = -1;
	std::map<int, Slot> slots;
	float zoom = 1, px = 0, py = 0, sy = 0, swipeX = 0;
	bool hud = false, scrubbing = false, dragging = false, atBottom = false;
	enum { None, Swipe, Pan } swipeMode = None;
	double labelUntil = 0, moving = 0, lastTap = 0, endAsked = 0, swipeT0 = 0, lastTurn = 0;
	struct Anim {
		float from, to;
		double start, dur;
		int commit;
	};
	bool animOn = false;
	Anim anim{};
	std::map<int, SDL_Texture*> thumbs;
	bool thumbBusy = false;
	int focus = -1; // focused quick button in the panel, -1 = none
	struct Hud {
		float topH, y, thumbY, thumbW, thumbH, thumbX0, thumbStep, sliderX, sliderW, sliderY, numY, quickY, quickW;
		int thumbN;
	};
	struct Quick {
		int icon;
		std::string label;
		bool on;
		std::function<void()> run;
	};
	Hud hudGeo(float W, float H);
	std::vector<Quick> quick();
	void pumpThumbs();
	int minutesLeft();
	void openHud();
	void closeHud();

	SeriesOpt opt() const { return seriesOpt(*s); }
	bool strip() const { return opt().fit == "strip"; }
	int pages() const { return ob ? (int)ob->pages.size() : 0; }
	void load(int i, bool high);
	void preload();
	void show(int i, bool bottom);
	void note();
	void dispose();
	void applySpread();
	IRect srcOf(const Slot& sl, int i) const;
	int half = 0; // split spreads: 0 = the half read first
	bool pendingView = false;
	float lastW = 0;
	float viewZ = 1, viewX = 0, viewY = 0;
	bool splitOn() const;
	bool wide(int i) const;
	int halfFor(int i) const { return i == index ? half : i < index ? 1 : 0; }
	/** The step dir stays inside the current split spread. */
	bool splitStep(int dir) const;
	void saveView();
	void restoreView();
	bool geom(int i, float& w, float& h, IRect& src);
	Rest restRect(int i);
	void clampPan();
	void resetPan();
	void turn(int dir);
	void changeChapter(int dir);
	void go(int i);
	int swipeDir(float dx) const;
	float slideDist();
	void finishAnim();
	void cycleFit();
	void scrollBy(float frac);
	float pageH(int i);
	bool scrollStrip(float dy);
	void wantTexture(int i, int tw, int th, const IRect& src);
	void drawSlot(int i, float x, float y, float w, float h);
	void drawStrip(float W, float H);
	void drawHud(float W, float H);
	void nightOverlay(float W, float H);
	int sliderPage(float x, const Hud& h);
};

/** A small list of actions drawn above the view below it. */
class MenuView : public View {
public:
	using Item = std::pair<std::string, std::function<void()>>;
	MenuView(View* below, std::string title, std::vector<Item> items) : below(below), title(std::move(title)), items(std::move(items)) {}
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;

private:
	View* below;
	std::string title;
	std::vector<Item> items;
	int sel = 0;
	void box(float W, float H, float& x, float& y, float& w, float& h);
	void run(int i);
};

/** Modal yes/no question. */
class ConfirmView : public View {
public:
	ConfirmView(View* below, std::string title, std::vector<std::string> lines, std::string yes, std::function<void()> onYes)
	    : below(below), title(std::move(title)), lines(std::move(lines)), yes(std::move(yes)), onYes(std::move(onYes)) {}
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;

private:
	View* below;
	std::string title;
	std::vector<std::string> lines;
	std::string yes;
	std::function<void()> onYes;
	int sel = 0; // 0 = cancel
	void answer(bool y);
};

class SettingsView : public View {
public:
	explicit SettingsView(int cat = 0) : cat(cat) {}
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	static constexpr int CAT_IMAGE = 2, CAT_BOOKS = 3;

private:
	int cat = 0, sel = 0;
	struct Geo {
		bool wide;
		float x, y, w;
	};
	Geo geo(float W);
	void change(int dir);
};

class StatsView : public View {
public:
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float, float) override { app::pop(); }
};

class UploadServer;
class UploadView : public View {
public:
	UploadView();
	~UploadView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void update() override;

private:
	UploadServer* server = nullptr;
	std::string ip, error;
	unsigned seen = 0;
	void close();
};

// ---------- books ----------

/** Header bar with the app name and the Comics / Books tabs. */
void libraryHeader(float W, int active);
/** Which tab a tap in the header hits: 0 comics, 1 books, -1 none. */
int libraryTabAt(float x, float y, float W);

struct BookItem {
	std::string path, title, author;
	double t = 0;   // last read
	double pct = 0; // progress 0..1
	bool done = false;
};

class BooksView : public View {
public:
	BooksView();
	~BooksView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void enter() override;
	void update() override;

private:
	struct Layout {
		float pad, gap, colW, coverH, tileH, contY, gridY, viewH;
		int cols;
	};
	std::vector<BookItem> all, items;
	std::string query;
	int sel = 0;
	float scroll = 0;
	void reload();
	void refresh();
	Layout layout(float W, float H);
	void ensureVisible(const Layout& L);
	void clampScroll(const Layout& L);
	int contIndex();
	void open(const BookItem& b);
	void drawTile(int i, const Layout& L);
	void menu();
	void askDelete(BookItem b);
	void selectPath(const std::string& p);
};

class BookDoc;
struct Page;
class BookReaderView : public View {
public:
	explicit BookReaderView(const std::string& path);
	~BookReaderView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void dragEnd(float dx, float dy) override;
	void enter() override;
	void update() override;
	/** Jumps to a chapter and block (from the table of contents or a link). */
	void jump(int chapter, int block);
	std::shared_ptr<BookDoc> document() { return doc; }
	int chapterNow() const { return chapter; }

private:
	struct PageTex {
		SDL_Texture* tex = nullptr;
		int w = 0, h = 0;
		unsigned gen = 0;
	};
	std::string path;
	std::shared_ptr<BookDoc> doc;
	std::shared_ptr<bool> alive;
	std::string error;
	bool ready = false;
	int chapter = 0, page = 0;
	int wantBlock = 0, wantOffset = 0; // position to restore after (re)pagination
	bool wantEnd = false;              // open the chapter at its last page
	std::map<int, std::shared_ptr<std::vector<Page>>> chapters;
	std::set<int> paginating;
	unsigned texGen = 1;
	std::map<long long, PageTex> texCache; // chapter * 100000 + page
	std::map<std::string, SDL_Texture*> imageTex;
	std::set<std::string> imageLoading;
	bool hud = false, scrubbing = false, dragging = false;
	float swipeX = 0;
	double swipeT0 = 0, lastTurn = 0, labelUntil = 0;
	bool animOn = false;
	struct {
		float from, to;
		double start, dur;
		int commit;
	} anim{};
	int focus = -1;
	std::string settingsKey;

	void startPagination(int c);
	std::vector<Page>* pagesOf(int c);
	void applyWanted();
	void turn(int dir);
	bool neighbour(int dir, int& c, int& p);
	void savePos();
	void drawPage(int c, int p, float x, float W, float H);
	SDL_Texture* pageTexture(int c, int p, float W, float H);
	void renderPage(const Page& pg, float W, float H);
	void clearTextures();
	void finishAnim();
	double bookPct(int c, int p);
	void drawHud(float W, float H);
	void goPct(double f);
	std::string currentKey();
};

class TocView : public View {
public:
	explicit TocView(BookReaderView* reader);
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;

private:
	BookReaderView* reader;
	int sel = 0;
	float scroll = 0;
	void ensureVisible(float H);
};

class NoteView : public View {
public:
	NoteView(View* below, std::string text) : below(below), text(std::move(text)) {}
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float, float) override { app::pop(); }
	void drag(float dx, float dy, float x, float y) override;

private:
	View* below;
	std::string text;
	float scroll = 0, maxScroll = 0;
};
