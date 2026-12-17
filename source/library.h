#pragma once
#include <ctime>
#include "json.hpp"
#include "arc.h"
#include "zip.h"
#include <memory>
#include <string>
#include <vector>

using json = nlohmann::json;

extern const char* ROOT; // sdmc:/comics
extern const char* DATA; // sdmc:/switch/nincomx
/** Files were added or removed outside the views (uploads): rescan the library. */
extern bool libraryDirty;

struct Book {
	std::string title, path;
	bool zip = false; // an archive file (ZIP, CBR, 7z...), otherwise a folder of images
};

/** A volume: a sub-folder of a series, or the series folder itself (name ""). */
struct Group {
	std::string name, path;
	bool listed = false;
	std::vector<Book> books;
};

struct Series {
	std::string title, path;
	bool single = false; // the series is one archive file
	bool scanned = false;
	bool counted = false;
	std::vector<Group> groups;
};

struct Loc {
	int gi = -1, bi = -1;
	bool ok() const { return gi >= 0 && bi >= 0; }
};

struct Progress {
	int p = 0, n = 0;
	bool d = false;
	double t = 0;
};

// ---------- persistent state (shared with the nx.js version: same file and keys) ----------

extern json S;
void loadState();
void saveState();    // debounced
void saveStateNow();
void tickState();    // call every frame
std::string sget(const char* key, const std::string& def);
bool bget(const char* key, bool def);
int iget(const char* key, int def);
double dget(const char* key, double def);
bool getProgress(const std::string& path, Progress& out);
void setProgress(const std::string& path, const Progress& pr);
void delProgress(const std::string& path);
/** Forgets the reading progress under a path; everything = also names and counts (after deleting). */
void forgetTree(const std::string& path, bool everything = true);

struct SeriesOpt {
	bool rtl = true, crop = true;
	std::string fit = "page"; // page | width | strip
};
SeriesOpt seriesOpt(const Series& s);
void setSeriesOpt(const Series& s, const char* key, const json& v);

struct Stats {
	double t = 0;
	int done = 0, started = 0;
	Progress last;
	bool hasLast = false;
};
Stats statsFor(const std::string& path);

// ---------- library ----------

std::vector<Series> scanLibrary();
void scanSeries(Series& s, bool force = false);
std::vector<Book>& ensureGroup(Series& s, int gi);
const Book* bookAt(Series& s, Loc l);
Loc locate(Series& s, const std::string& bookPath);
Loc neighbor(Series& s, Loc loc, int dir);
Loc firstBook(Series& s);
Loc resumeLoc(Series& s);
/** Number of books in the series, or -1 if not known yet. */
int totalFor(Series& s);
/** Lists every volume once and caches the total. */
void countAll(Series& s);

/** An opened book: a sorted list of pages that can be read one by one (thread-safe reads). */
class OpenBook {
public:
	Book book;
	std::vector<std::string> pages;
	bool open(std::string& err);
	bool read(int i, std::vector<uint8_t>& out, std::string& err) const;

private:
	std::vector<ZipEntry> entries;
	std::shared_ptr<ArcReader> arc;
	std::vector<int> arcIdx;
};

/** Thread-safe look at a series folder (does not touch the state): first book and book counts. */
struct Probe {
	std::string firstBook;
	bool firstZip = false;
	int total = 0;
	std::vector<std::pair<std::string, int>> counts; // folder -> number of books
};
Probe probeSeries(const std::string& path, bool single);
/** Stores the counts of a probe in the state. */
void applyProbe(Series& s, const Probe& p);
/** Reading statistics: pages read and time spent. */
void addStats(int pages, double ms, const char* key = "stats");
/** Pages read on the day of t (comics and books), the daily goal (0 = none), days in a row with reading. */
int pagesOnDay(time_t t);
int dailyGoal();
int readingStreak();
int bestStreak();
