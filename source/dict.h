#pragma once
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/** One article found in a dictionary. */
struct DictHit {
	std::string dict, word, text;
};

/** StarDict dictionaries (.ifo + .idx[.gz] + .dict[.dz]) in sdmc:/switch/nincomx/dict. */
class Dictionaries {
public:
	static const char* DIR;
	/** Looks a word up in every dictionary (worker thread). Tries the word as it is, in lower case and simple word forms. */
	std::vector<DictHit> lookup(const std::string& word);
	/** Number of dictionaries (loads the list on first use). */
	int count();
	/** There is at least one dictionary in the folder (cheap: lists the folder only). */
	bool available();
	std::vector<std::string> names();
	/** New files were added: read the folder again on the next lookup. */
	void changed();

private:
	struct Dict;
	std::mutex m;
	std::vector<std::shared_ptr<Dict>> dicts;
	bool loaded = false;
	int avail = -1;
	void load(); // needs m
};

extern Dictionaries DICT;

/** File names that belong to a StarDict dictionary. */
bool isDictFile(const std::string& name);
