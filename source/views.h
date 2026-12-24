#pragma once
#include <atomic>
#include "app.h"
#include "image.h"
#include "library.h"
#include "skin.h"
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
	std::unique_ptr<SkinUi> ui;
	bool uiOld = true;
	/** The skin that draws this tab, or null for the classic look. */
	SkinUi* skin();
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
	bool isReader() override { return true; }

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
		std::vector<IRect> panels; // in reading order, full-picture coordinates
		bool panelsDone = false, panelsBusy = false;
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
	double autoT0 = 0, autoLast = 0, autoDrawn = 0;
	void autoStep();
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
	/** Two pages side by side: on in the settings, page mode, landscape, not zoomed. */
	bool dualOn() const;
	/** Pages k and k + 1 can be shown together. */
	bool pairAt(int k) const;
	/** The page to show after a turn by dir (by two pages when a pair is on the screen). */
	int stepFrom(int dir) const;
	// panel by panel
	bool panelMode = false;
	int panel = -1, wantPanel = -1; // wantPanel: 0 = first, -2 = last, once the panels are known
	struct {
		bool on = false;
		float z0, x0, y0, z1, x1, y1;
		double t0;
	} pan;
	void ensurePanels(int i);
	bool goPanel(int k);
	const std::vector<IRect>* panelsNow() const;
	void savePicture();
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
	int sel = 0, first = 0, visible = 0;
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
	void drag(float dx, float dy, float x, float y) override;
	static constexpr int CAT_IMAGE = 2, CAT_BOOKS = 3;

private:
	int cat = 0, sel = 0;
	float scroll = 0, maxScroll = 0;
	struct Geo {
		bool wide;
		float x, y, w;
	};
	Geo geo(float W);
	void change(int dir);
};

/** Settings in a sheet over the page: every change shows on the page at once. */
class QuickSettingsView : public View {
public:
	static constexpr int COMICS = 0, BOOKS = 1;
	QuickSettingsView(View* below, int kind);
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;
	void update() override { below->update(); }

private:
	View* below;
	int kind, sel = 0;
	std::vector<std::pair<int, int>> rows; // (category, row) in the settings
	std::vector<int> shown;                // rows shown now
	void refresh();
	struct Geo {
		float y0, rowH, colW;
		int cols, perCol;
	};
	Geo geo(float W, float H);
	void rowRect(const Geo& g, int i, float& x, float& y);
	void change(int i, int dir);
	void applied();
};

class StatsView : public View {
public:
	explicit StatsView(int tab = 0) : tab(tab) {}
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;

private:
	int tab; // 0 comics, 1 books
};

/** In-app update from the GitHub releases. */
class UpdateView : public View {
public:
	UpdateView();
	~UpdateView() override;
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void update() override;

private:
	enum { Checking, Latest, Available, Downloading, Done, Failed } st = Checking;
	std::string remote, err;
	std::shared_ptr<bool> alive;
	std::shared_ptr<std::atomic<long long>> got, total;
	std::shared_ptr<std::atomic<bool>> cancel;
	void check();
	void start();
};

/** The running app's version ("0.10.0") and the path of its NRO on the memory card. */
const char* appVersion();
extern std::string gNroPath;
bool newerVersion(const std::string& remote, const std::string& local);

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
	std::string path, title, author, series;
	double seriesNo = 0;
	bool want = false; // on the "want to read" shelf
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
	void search();
	std::unique_ptr<SkinUi> ui;
	bool uiOld = true;
	SkinUi* skin();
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
	bool isReader() override { return true; }
	/** Jumps to a chapter and block (from the table of contents, a link, a bookmark or a search hit). */
	void jump(int chapter, int block, int offset = 0);
	std::shared_ptr<BookDoc> document() { return doc; }
	int chapterNow() const { return chapter; }
	const std::string& bookPath() const { return path; }
	/** Adds a bookmark on the current page, or removes the one that is there. */
	void toggleBookmark();
	void longPress(float x, float y) override;

	struct SearchHit {
		int c, b, o, len;
		std::string pre, match, post;
		double pct;
	};
	std::string searchQuery;
	std::vector<SearchHit> hits;
	bool searching = false, searchCapped = false;
	int searchSel = 0;
	void startSearch(const std::string& q);
	/** Marks a search hit on the page until the page is turned. */
	void highlight(int c, int b, int o, int len) { hl = {c, b, o, len}; }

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
	SDL_Texture* staleTex = nullptr;       // the old page, shown while the new layout is computed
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
	struct {
		int c = -1, b = 0, o = 0, len = 0;
	} hl;
	double autoT0 = 0, autoDrawn = 0;
	// words of the page for the dictionary
	struct WordBox {
		float x, y, w, h;
		std::string text;
	};
	std::vector<WordBox> words;
	long long wordsFor = -1;
	bool picking = false;
	int pick = 0;
	void buildWords();
	int wordAt(float x, float y);
	void lookUp(int i);
	void movePick(Key k);
	int quickCount();
	int bookmarkHere();
	std::string pageSnippet();
	void drawMarks(float x, float W, float H);
	std::string timeLeft();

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
	explicit TocView(BookReaderView* reader, int tab = 0);
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void drag(float dx, float dy, float x, float y) override;

private:
	BookReaderView* reader;
	int tab = 0; // 0 contents, 1 bookmarks, 2 search
	int sel = 0, tocSel = 0, bmSel = 0;
	float scroll = 0;
	void ensureVisible(float H);
	int count();
	float rowH() const;
	void setTab(int t);
	void activate();
	void askSearch();
};

/** Dictionary articles for a word, over the page. */
class DictView : public View {
public:
	DictView(View* below, std::string word);
	~DictView() override { *alive = false; }
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float, float) override { app::pop(); }
	void drag(float dx, float dy, float x, float y) override;

private:
	View* below;
	std::string word;
	std::shared_ptr<bool> alive;
	bool done = false;
	std::vector<std::pair<std::string, std::string>> parts; // (dictionary · headword, text)
	float scroll = 0, maxScroll = 0, contentH = 60;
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

/** Switches the book font to the next (d=1) or previous (d=-1) family. */
void nextBookFont(int d);

/** Page colours of the book reader. */
int bookThemeCount();
const char* bookThemeId(int i);
const char* bookThemeName(int i);
int bookThemeIndex();

/** Auto page turn, on until the reader is closed. */
extern bool gAutoTurn;

/** Removes everything the app remembers about a book (after the file is deleted). */
void forgetBook(const std::string& path);

// ---------- the home tab ----------

/** Switches the library tab: 0 home, 1 comics, 2 books. */
void switchTab(int tab);
/** Opens a series at a chapter (or its list of chapters). */
void openSeries(SeriesPtr s, const std::string& book = "");
/** Reads a series on from where it was left, or from its first chapter. */
void readSeries(SeriesPtr s);
/** Menu entry that lets the user choose the look of the library. */
MenuView::Item skinMenuItem(View* below);
SDL_Texture* bookCoverFor(const std::string& path, int w, int h, bool pixels = false);
/** Main colour of a book's cover; false while it is a guess (the book is then read in the background). */
bool bookTone(const std::string& path, const std::string& title, Color& out);
void bookPlaceholderFor(float x, float y, float w, float h, const std::string& title, const std::string& author);
void bookInfo(const std::string& path, std::string& title, std::string& author, double& pct);
/** Remembers a file that was just added over Wi-Fi, for "Recently added" (main thread). */
void noteAdded(const std::string& path, bool book);

class StartView : public View {
public:
	StartView();
	void draw(float W, float H) override;
	void key(Key k) override;
	void tap(float x, float y) override;
	void enter() override;

private:
	struct Item {
		enum Kind { Comic, Book, Stats, Added } kind;
		float x, y, w, h;
		std::string path, book; // series path (comics) or book path; the chapter for "continue"
	};
	std::vector<SeriesPtr> series;
	std::vector<Item> items;
	int sel = 0;
	void reload();
	void layout(float W, float H);
	SeriesPtr seriesAt(const std::string& path);
	void activate(const Item& it);
	void menu();
	std::unique_ptr<SkinUi> ui;
	int uiRev = -1;
	SkinUi* skin();
	void drag(float dx, float dy, float x, float y) override;
	void update() override;
};
