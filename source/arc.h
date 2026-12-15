#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct archive;

/**
 * Archives other than ZIP (CBR/RAR, 7z, tar) read through libarchive.
 * These formats are streams, so an open handle is kept and moved forward;
 * going back reopens the file. Recently passed images are kept in memory.
 */
class ArcReader {
public:
	~ArcReader();
	/** Lists the files of the archive in their order inside it. */
	bool open(const std::string& path, std::vector<std::string>& names, std::string& err);
	/** Reads the file with the given position in the archive (thread-safe). */
	bool read(int idx, std::vector<uint8_t>& out, std::string& err);
	/** Positions worth keeping when they are passed on the way to another one. */
	void setWanted(std::vector<bool> w) { wanted = std::move(w); }

private:
	std::string path;
	std::mutex m;
	archive* a = nullptr;
	int pos = -1; // index of the header last read, its data not yet consumed when hdr is true
	bool hdr = false;
	long long curSize = -1;
	std::vector<bool> wanted;
	std::map<int, std::vector<uint8_t>> cache;
	bool reopen(std::string& err);
	void closeArc();
};
