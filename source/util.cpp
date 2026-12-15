#include "util.h"
#include "platform.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

std::string lowerAscii(std::string s) {
	for (auto& c : s)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}

static bool isDigit(char c) { return c >= '0' && c <= '9'; }

int natCmp(const std::string& a0, const std::string& b0) {
	const std::string a = lowerAscii(a0), b = lowerAscii(b0);
	size_t i = 0, j = 0;
	while (i < a.size() && j < b.size()) {
		if (isDigit(a[i]) && isDigit(b[j])) {
			size_t i2 = i, j2 = j;
			while (i2 < a.size() && isDigit(a[i2])) i2++;
			while (j2 < b.size() && isDigit(b[j2])) j2++;
			size_t si = i, sj = j;
			while (si + 1 < i2 && a[si] == '0') si++;
			while (sj + 1 < j2 && b[sj] == '0') sj++;
			size_t la = i2 - si, lb = j2 - sj;
			if (la != lb) return la < lb ? -1 : 1;
			int c = a.compare(si, la, b, sj, lb);
			if (c) return c < 0 ? -1 : 1;
			i = i2;
			j = j2;
		} else {
			unsigned char x = a[i], y = b[j];
			if (x != y) return x < y ? -1 : 1;
			i++;
			j++;
		}
	}
	return int(i < a.size()) - int(j < b.size());
}

Kind kindOf(const std::string& name) {
	if (name.empty() || name[0] == '.') return Kind::Skip;
	size_t dot = name.rfind('.');
	std::string ext = dot == std::string::npos ? "" : lowerAscii(name.substr(dot + 1));
	if (ext == "cbz" || ext == "zip" || ext == "cbr" || ext == "rar" || ext == "cb7" || ext == "7z" || ext == "cbt" || ext == "tar") return Kind::Zip;
	if (ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "webp" || ext == "gif") return Kind::Img;
	static const char* skip[] = {"txt", "nfo", "pdf", "db", "ini", "json", "xml", "url", "html", "htm",
	                             "md", "epub", "mobi", "avif", "bmp", "tif", "tiff", "sfv", "dat", "bak", "tmp", "part"};
	for (auto s : skip)
		if (ext == s) return Kind::Skip;
	return Kind::Dir;
}

std::string stripExt(const std::string& name) {
	size_t dot = name.rfind('.');
	if (dot == std::string::npos) return name;
	size_t n = name.size() - dot - 1;
	if (n < 2 || n > 4) return name;
	for (size_t k = dot + 1; k < name.size(); k++) {
		char c = name[k];
		if (!(isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return name;
	}
	return name.substr(0, dot);
}

std::string baseName(const std::string& path) {
	size_t s = path.rfind('/');
	return s == std::string::npos ? path : path.substr(s + 1);
}

std::vector<std::string> listNames(const std::string& path, bool* ok) {
	std::vector<std::string> out;
	DIR* d = opendir(sdPath(path).c_str());
	if (ok) *ok = d != nullptr;
	if (!d) return out;
	while (dirent* e = readdir(d)) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		out.emplace_back(e->d_name);
	}
	closedir(d);
	std::sort(out.begin(), out.end(), natLess);
	return out;
}

long long fileSize(const std::string& path) {
	struct stat st;
	if (stat(sdPath(path).c_str(), &st) != 0) return -1;
	return (long long)st.st_size;
}

bool pathExists(const std::string& path) {
	struct stat st;
	return stat(sdPath(path).c_str(), &st) == 0;
}

bool readRange(const std::string& path, uint64_t off, uint64_t len, std::vector<uint8_t>& out) {
	FILE* f = fopen(sdPath(path).c_str(), "rb");
	if (!f) return false;
	out.resize(len);
	bool ok = fseeko(f, (off_t)off, SEEK_SET) == 0 && (len == 0 || fread(out.data(), 1, len, f) == len);
	fclose(f);
	return ok;
}

bool readAll(const std::string& path, std::vector<uint8_t>& out) {
	long long n = fileSize(path);
	if (n < 0) return false;
	return readRange(path, 0, (uint64_t)n, out);
}

bool writeAll(const std::string& path, const void* data, size_t len) {
	size_t s = path.rfind('/');
	if (s != std::string::npos) mkdirs(path.substr(0, s));
	std::string tmp = path + ".tmp";
	FILE* f = fopen(sdPath(tmp).c_str(), "wb");
	if (!f) return false;
	bool ok = len == 0 || fwrite(data, 1, len, f) == len;
	ok = fclose(f) == 0 && ok;
	if (!ok) return false;
	remove(sdPath(path).c_str());
	return rename(sdPath(tmp).c_str(), sdPath(path).c_str()) == 0;
}

bool mkdirs(const std::string& path0) {
	std::string path = sdPath(path0);
	size_t start = path.find(":/");
	start = start == std::string::npos ? (path.size() && path[0] == '/' ? 1 : 0) : start + 2;
	for (size_t i = start; i <= path.size(); i++) {
		if (i == path.size() || path[i] == '/') {
			std::string part = path.substr(0, i);
			if (!part.empty() && part.back() != ':') mkdir(part.c_str(), 0777);
		}
	}
	struct stat st;
	return stat(path.c_str(), &st) == 0;
}

static bool removeReal(const std::string& p) {
	struct stat st;
	if (stat(p.c_str(), &st) != 0) return true;
	if (!S_ISDIR(st.st_mode)) return unlink(p.c_str()) == 0;
	if (DIR* d = opendir(p.c_str())) {
		std::vector<std::string> names;
		while (dirent* e = readdir(d))
			if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.emplace_back(e->d_name);
		closedir(d);
		for (auto& n : names)
			if (!removeReal(p + "/" + n)) return false;
	}
	return rmdir(p.c_str()) == 0;
}

bool removeTree(const std::string& path) { return removeReal(sdPath(path)); }

uint32_t nextCodepoint(const std::string& s, size_t& i) {
	unsigned char c = s[i];
	auto cont = [&](size_t k) { return k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80; };
	if (c < 0x80) {
		i += 1;
		return c;
	}
	if ((c & 0xE0) == 0xC0 && cont(i + 1)) {
		uint32_t cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
		i += 2;
		return cp;
	}
	if ((c & 0xF0) == 0xE0 && cont(i + 1) && cont(i + 2)) {
		uint32_t cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
		i += 3;
		return cp;
	}
	if ((c & 0xF8) == 0xF0 && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
		uint32_t cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
		i += 4;
		return cp;
	}
	i += 1;
	return 0xFFFD;
}

void appendUtf8(std::string& out, uint32_t cp) {
	if (cp < 0x80) out += char(cp);
	else if (cp < 0x800) {
		out += char(0xC0 | (cp >> 6));
		out += char(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += char(0xE0 | (cp >> 12));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	} else {
		out += char(0xF0 | (cp >> 18));
		out += char(0x80 | ((cp >> 12) & 0x3F));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	}
}

bool validUtf8(const char* p, size_t n) {
	std::string s(p, n);
	size_t i = 0;
	while (i < s.size()) {
		size_t before = i;
		uint32_t cp = nextCodepoint(s, i);
		if (cp == 0xFFFD && i - before == 1 && static_cast<unsigned char>(s[before]) >= 0x80) return false;
	}
	return true;
}

std::string jsHash(const std::string& utf8) {
	uint32_t h = 0x811c9dc5u;
	uint32_t n16 = 0;
	auto unit = [&](uint32_t u) {
		h ^= u;
		h *= 0x01000193u;
		n16++;
	};
	size_t i = 0;
	while (i < utf8.size()) {
		uint32_t cp = nextCodepoint(utf8, i);
		if (cp >= 0x10000) {
			cp -= 0x10000;
			unit(0xD800 + (cp >> 10));
			unit(0xDC00 + (cp & 0x3FF));
		} else unit(cp);
	}
	char buf[32];
	snprintf(buf, sizeof buf, "%08x%x", h, n16);
	return buf;
}

double nowMs() {
	using namespace std::chrono;
	return (double)duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

bool isZipFile(const std::string& name) {
	size_t dot = name.rfind('.');
	std::string ext = dot == std::string::npos ? "" : lowerAscii(name.substr(dot + 1));
	return ext == "cbz" || ext == "zip";
}

std::string lowerUtf8(const std::string& s) {
	std::string out;
	size_t i = 0;
	while (i < s.size()) {
		uint32_t cp = nextCodepoint(s, i);
		if (cp >= 'A' && cp <= 'Z') cp += 32;
		else if (cp >= 0x410 && cp <= 0x42F) cp += 32;
		else if (cp >= 0x400 && cp <= 0x40F) cp += 80;
		appendUtf8(out, cp);
	}
	return out;
}

std::string cleanName(const std::string& in) {
	std::string s;
	for (unsigned char c : in) {
		if (c < 32 || strchr("\\/:*?\"<>|", c)) c = ' ';
		if (c == ' ' && (s.empty() || s.back() == ' ')) continue;
		s += (char)c;
	}
	while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
	size_t b = 0;
	while (b < s.size() && (s[b] == ' ' || s[b] == '.')) b++;
	s = s.substr(b);
	// cut to 120 bytes without breaking a UTF-8 sequence
	if (s.size() > 120) {
		size_t k = 120;
		while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
		s.resize(k);
	}
	return s;
}

std::string asciiName(const std::string& in) {
	static const char* TR[] = {"a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
	                           "r", "s", "t", "u", "f", "h", "ts", "ch", "sh", "sch", "", "y", "", "e", "yu", "ya"};
	std::string s = cleanName(in), out;
	size_t i = 0;
	while (i < s.size()) {
		uint32_t cp = nextCodepoint(s, i);
		if (cp < 128) {
			out += (char)cp;
			continue;
		}
		bool upper = (cp >= 0x410 && cp <= 0x42F) || cp == 0x401;
		uint32_t low = upper ? (cp == 0x401 ? 0x451 : cp + 32) : cp;
		std::string t;
		if (low >= 0x430 && low <= 0x44F) t = TR[low - 0x430];
		else if (low == 0x451) t = "yo";
		else {
			out += '_';
			continue;
		}
		if (upper && !t.empty()) t[0] = (char)toupper((unsigned char)t[0]);
		out += t;
	}
	return cleanName(out);
}
