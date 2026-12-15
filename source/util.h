#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class Kind { Zip, Img, Dir, Skip };

std::string lowerAscii(std::string s);
/** Natural comparison: "Глава 2" goes before "Глава 10". */
int natCmp(const std::string& a, const std::string& b);
inline bool natLess(const std::string& a, const std::string& b) { return natCmp(a, b) < 0; }
/** Guesses what a directory entry is from its name alone. */
Kind kindOf(const std::string& name);
std::string stripExt(const std::string& name);
std::string baseName(const std::string& path);
/** Names inside a directory, naturally sorted. */
std::vector<std::string> listNames(const std::string& path, bool* ok = nullptr);
long long fileSize(const std::string& path);
bool pathExists(const std::string& path);
bool readRange(const std::string& path, uint64_t off, uint64_t len, std::vector<uint8_t>& out);
bool readAll(const std::string& path, std::vector<uint8_t>& out);
bool writeAll(const std::string& path, const void* data, size_t len);
bool mkdirs(const std::string& path);
bool removeTree(const std::string& path);
/** Same hash as the nx.js version (FNV-1a over UTF-16), so cached covers are reused. */
std::string jsHash(const std::string& utf8);
uint32_t nextCodepoint(const std::string& s, size_t& i);
void appendUtf8(std::string& out, uint32_t cp);
bool validUtf8(const char* p, size_t n);
double nowMs();
/** The archive is a ZIP (read with our own fast reader); other archives go through libarchive. */
bool isZipFile(const std::string& name);
/** Lower case for ASCII and Cyrillic. */
std::string lowerUtf8(const std::string& s);
/** Removes path separators and characters that are not allowed in file names. */
std::string cleanName(const std::string& s);
/** Name that is safe for the SD card: Cyrillic is transliterated, other non-ASCII becomes "_". */
std::string asciiName(const std::string& s);
