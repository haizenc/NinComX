#include "dict.h"
#include "platform.h"
#include "util.h"
#include "xml.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <zlib.h>

Dictionaries DICT;
const char* Dictionaries::DIR = "sdmc:/switch/nincomx/dict";

bool isDictFile(const std::string& name) {
	std::string l = lowerAscii(name);
	auto ends = [&](const char* e) {
		size_t n = strlen(e);
		return l.size() > n && l.compare(l.size() - n, n, e) == 0;
	};
	return ends(".ifo") || ends(".idx") || ends(".idx.gz") || ends(".dict") || ends(".dict.dz") || ends(".syn");
}

namespace {
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/** StarDict's order: ASCII letters compared without case, then exactly. */
int asciiCaseCmp(const char* a, const char* b) {
	for (;; a++, b++) {
		int x = (unsigned char)*a, y = (unsigned char)*b;
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y || !x) return x - y;
	}
}

bool gunzipFile(const std::string& path, std::vector<uint8_t>& out) {
	gzFile g = gzopen(sdPath(path).c_str(), "rb");
	if (!g) return false;
	uint8_t buf[65536];
	int n;
	while ((n = gzread(g, buf, sizeof buf)) > 0) out.insert(out.end(), buf, buf + n);
	gzclose(g);
	return n >= 0;
}

/** Random access into a dictzip (.dict.dz) file: gzip compressed in chunks listed in the header. */
struct DictZip {
	std::string path;
	uint64_t dataStart = 0;
	uint32_t chunkLen = 0;
	std::vector<uint64_t> chunkOff;   // offset of each compressed chunk
	std::vector<uint32_t> chunkSize;  // its compressed size
	std::vector<uint8_t> whole;       // plain gzip without the chunk table: kept unpacked
	bool open(const std::string& p) {
		path = p;
		std::vector<uint8_t> h;
		long long fs = fileSize(p);
		if (fs < 18 || !readRange(p, 0, (uint64_t)std::min(fs, 65536LL), h) || h.size() < 18 || h[0] != 0x1f || h[1] != 0x8b) return false;
		uint8_t flg = h[3];
		size_t pos = 10;
		if (flg & 4) {
			size_t xlen = h[pos] | h[pos + 1] << 8, x = pos + 2, end = x + xlen;
			pos = end;
			while (x + 4 <= end && end <= h.size()) {
				uint8_t si1 = h[x], si2 = h[x + 1];
				size_t len = h[x + 2] | h[x + 3] << 8;
				if (si1 == 'R' && si2 == 'A' && x + 4 + len <= end && len >= 6) {
					const uint8_t* d = &h[x + 4];
					chunkLen = d[2] | d[3] << 8;
					uint32_t cnt = d[4] | d[5] << 8;
					for (uint32_t i = 0; i < cnt && 6 + i * 2 + 1 < len; i++) chunkSize.push_back(d[6 + i * 2] | d[7 + i * 2] << 8);
				}
				x += 4 + len;
			}
		}
		if (flg & 8)
			while (pos < h.size() && h[pos++]) {}
		if (flg & 16)
			while (pos < h.size() && h[pos++]) {}
		if (flg & 2) pos += 2;
		dataStart = pos;
		if (chunkSize.empty() || !chunkLen) {
			// an ordinary gzip file: unpack it once (dictionaries like this are small)
			if (fileSize(p) > 48ll << 20) return false;
			return gunzipFile(p, whole);
		}
		uint64_t off = dataStart;
		for (uint32_t s : chunkSize) {
			chunkOff.push_back(off);
			off += s;
		}
		return true;
	}
	bool read(uint64_t off, uint32_t len, std::string& out) {
		if (!whole.empty() || chunkSize.empty()) {
			if (off + len > whole.size()) return false;
			out.assign((const char*)whole.data() + off, len);
			return true;
		}
		uint64_t first = off / chunkLen, last = (off + len - 1) / chunkLen;
		if (last >= chunkSize.size()) return false;
		std::string plain;
		for (uint64_t c = first; c <= last; c++) {
			std::vector<uint8_t> comp;
			if (!readRange(path, chunkOff[c], chunkSize[c], comp)) return false;
			z_stream z{};
			if (inflateInit2(&z, -15) != Z_OK) return false;
			std::vector<uint8_t> buf(chunkLen);
			z.next_in = comp.data();
			z.avail_in = (uInt)comp.size();
			z.next_out = buf.data();
			z.avail_out = (uInt)buf.size();
			int r = inflate(&z, Z_SYNC_FLUSH);
			size_t got = buf.size() - z.avail_out;
			inflateEnd(&z);
			if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) return false;
			plain.append((const char*)buf.data(), got);
		}
		uint64_t skip = off - first * chunkLen;
		if (skip + len > plain.size()) return false;
		out = plain.substr(skip, len);
		return true;
	}
};

/** Article text for showing: HTML and XDXF markup becomes plain text with line breaks. */
std::string cleanArticle(const std::string& data, char type) {
	if (type != 'h' && type != 'x' && type != 'g') return data;
	std::string o;
	size_t i = 0;
	while (i < data.size()) {
		if (data[i] == '<') {
			size_t e = data.find('>', i);
			if (e == std::string::npos) break;
			std::string tag = lowerAscii(data.substr(i + 1, e - i - 1));
			std::string name = tag.substr(0, tag.find_first_of(" /\t"));
			if (!name.empty() && name[0] == '/') name = name.substr(1);
			if (name == "br" || name == "p" || name == "div" || name == "li" || name == "tr" || name == "k" || name == "def" || name == "blockquote")
				if (!o.empty() && o.back() != '\n') o += '\n';
			if (tag[0] != '/' && name == "li") o += "• ";
			i = e + 1;
		} else {
			size_t e = data.find('<', i);
			if (e == std::string::npos) e = data.size();
			o += xmlDecode(data.data() + i, data.data() + e);
			i = e;
		}
	}
	// no blank lines in a row
	std::string r;
	for (char ch : o) {
		if (ch == '\n' && r.size() >= 2 && r[r.size() - 1] == '\n' && r[r.size() - 2] == '\n') continue;
		r += ch;
	}
	while (!r.empty() && (r.back() == '\n' || r.back() == ' ')) r.pop_back();
	while (!r.empty() && (r[0] == '\n' || r[0] == ' ')) r.erase(0, 1);
	return r;
}
} // namespace

struct Dictionaries::Dict {
	std::string name, dictPath, types;
	bool off64 = false, dz = false;
	std::vector<uint8_t> idx;
	std::vector<uint32_t> entries; // start of each word in idx
	DictZip zip;
	std::mutex m;

	bool load(const std::string& ifoPath) {
		std::vector<uint8_t> ifo;
		if (!readAll(ifoPath, ifo)) return false;
		std::string text(ifo.begin(), ifo.end());
		std::map<std::string, std::string> kv;
		size_t p = 0;
		while (p < text.size()) {
			size_t e = text.find('\n', p);
			if (e == std::string::npos) e = text.size();
			std::string line = text.substr(p, e - p);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			size_t eq = line.find('=');
			if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
			p = e + 1;
		}
		name = kv.count("bookname") ? kv["bookname"] : baseName(ifoPath);
		types = kv.count("sametypesequence") ? kv["sametypesequence"] : "";
		off64 = kv.count("idxoffsetbits") && kv["idxoffsetbits"] == "64";
		std::string base = ifoPath.substr(0, ifoPath.size() - 4);
		if (pathExists(base + ".idx")) readAll(base + ".idx", idx);
		else if (pathExists(base + ".idx.gz")) gunzipFile(base + ".idx.gz", idx);
		if (idx.empty()) return false;
		if (pathExists(base + ".dict")) dictPath = base + ".dict";
		else if (pathExists(base + ".dict.dz")) {
			dictPath = base + ".dict.dz";
			dz = true;
			if (!zip.open(dictPath)) return false;
		} else
			return false;
		size_t step = off64 ? 12 : 8;
		for (size_t i = 0; i < idx.size();) {
			size_t z = i;
			while (z < idx.size() && idx[z]) z++;
			if (z + 1 + step > idx.size()) break;
			entries.push_back((uint32_t)i);
			i = z + 1 + step;
		}
		return !entries.empty();
	}
	const char* word(size_t e) const { return (const char*)idx.data() + entries[e]; }
	bool article(size_t e, std::string& out) {
		const uint8_t* p = idx.data() + entries[e] + strlen(word(e)) + 1;
		uint64_t off = off64 ? (uint64_t)be32(p) << 32 | be32(p + 4) : be32(p);
		uint32_t len = be32(p + (off64 ? 8 : 4));
		if (len > (8u << 20)) return false;
		std::lock_guard<std::mutex> lk(m);
		std::string raw;
		if (dz) {
			if (!zip.read(off, len, raw)) return false;
		} else {
			std::vector<uint8_t> v;
			if (!readRange(dictPath, off, len, v)) return false;
			raw.assign(v.begin(), v.end());
		}
		// with sametypesequence the fields follow one another, the last one without its end mark
		std::string res;
		auto add = [&](char type, const std::string& d) {
			if (type == 'r' || type == 'W' || type == 'P') return; // resources, sounds, pictures
			std::string t = cleanArticle(d, type);
			if (!t.empty()) res += (res.empty() ? "" : "\n") + t;
		};
		size_t pos = 0;
		if (!types.empty()) {
			for (size_t k = 0; k < types.size() && pos <= raw.size(); k++) {
				char type = types[k];
				bool lastField = k + 1 == types.size();
				if (islower((unsigned char)type)) {
					size_t e2 = lastField ? raw.size() : raw.find('\0', pos);
					if (e2 == std::string::npos) e2 = raw.size();
					add(type, raw.substr(pos, e2 - pos));
					pos = e2 + 1;
				} else {
					uint32_t n = lastField ? (uint32_t)(raw.size() - pos) : (pos + 4 <= raw.size() ? be32((const uint8_t*)raw.data() + pos) : 0);
					pos += (lastField ? 0 : 4) + n;
				}
			}
		} else {
			while (pos < raw.size()) {
				char type = raw[pos++];
				if (islower((unsigned char)type)) {
					size_t e2 = raw.find('\0', pos);
					if (e2 == std::string::npos) e2 = raw.size();
					add(type, raw.substr(pos, e2 - pos));
					pos = e2 + 1;
				} else {
					if (pos + 4 > raw.size()) break;
					pos += 4 + be32((const uint8_t*)raw.data() + pos);
				}
			}
		}
		out = res;
		return !out.empty();
	}
	/** Entries equal to w ignoring ASCII case; exact matches first. */
	std::vector<size_t> find(const std::string& w) {
		size_t lo = 0, hi = entries.size();
		while (lo < hi) {
			size_t mid = (lo + hi) / 2;
			if (asciiCaseCmp(word(mid), w.c_str()) < 0) lo = mid + 1;
			else hi = mid;
		}
		std::vector<size_t> out;
		for (size_t i = lo; i < entries.size() && asciiCaseCmp(word(i), w.c_str()) == 0 && out.size() < 4; i++) out.push_back(i);
		std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) { return (strcmp(word(a), w.c_str()) == 0) > (strcmp(word(b), w.c_str()) == 0); });
		return out;
	}
	/** The entry sharing the longest beginning with w (for word forms the dictionary does not list). */
	long nearest(const std::string& w, size_t& common) {
		size_t lo = 0, hi = entries.size();
		while (lo < hi) {
			size_t mid = (lo + hi) / 2;
			if (asciiCaseCmp(word(mid), w.c_str()) < 0) lo = mid + 1;
			else hi = mid;
		}
		long best = -1;
		common = 0;
		std::string lw = lowerUtf8(w);
		for (long i = (long)lo - 3; i <= (long)lo + 3; i++) {
			if (i < 0 || i >= (long)entries.size()) continue;
			std::string e = lowerUtf8(word(i));
			size_t c = 0;
			while (c < e.size() && c < lw.size() && e[c] == lw[c]) c++;
			// a dictionary word that is the beginning of ours, or ours that differs only by its ending
			if (c > common && (c == e.size() || e.size() <= c + 3)) {
				common = c;
				best = i;
			}
		}
		return best;
	}
};

void Dictionaries::load() {
	dicts.clear();
	loaded = true;
	std::vector<std::string> ifos;
	std::vector<std::pair<std::string, int>> stack = {{DIR, 0}};
	while (!stack.empty()) {
		auto [d, depth] = stack.back();
		stack.pop_back();
		for (auto& n : listNames(d)) {
			if (n.empty() || n[0] == '.') continue;
			std::string p = d + "/" + n;
			std::string l = lowerAscii(n);
			if (l.size() > 4 && l.compare(l.size() - 4, 4, ".ifo") == 0) ifos.push_back(p);
			else if (depth < 2 && n.find('.') == std::string::npos) stack.push_back({p, depth + 1});
		}
	}
	for (auto& f : ifos) {
		auto d = std::make_shared<Dict>();
		if (d->load(f)) dicts.push_back(d);
		else logLine("dictionary not loaded: " + f);
	}
	logLine("dictionaries: " + std::to_string(dicts.size()));
}

int Dictionaries::count() {
	std::lock_guard<std::mutex> lk(m);
	if (!loaded) load();
	return (int)dicts.size();
}

std::vector<std::string> Dictionaries::names() {
	std::lock_guard<std::mutex> lk(m);
	if (!loaded) load();
	std::vector<std::string> out;
	for (auto& d : dicts) out.push_back(d->name);
	return out;
}

void Dictionaries::changed() {
	std::lock_guard<std::mutex> lk(m);
	loaded = false;
	avail = -1;
}

bool Dictionaries::available() {
	std::lock_guard<std::mutex> lk(m);
	if (avail < 0) {
		avail = 0;
		std::vector<std::pair<std::string, int>> stack = {{DIR, 0}};
		while (!stack.empty() && !avail) {
			auto [d, depth] = stack.back();
			stack.pop_back();
			for (auto& n : listNames(d)) {
				std::string l = lowerAscii(n);
				if (l.size() > 4 && l.compare(l.size() - 4, 4, ".ifo") == 0) avail = 1;
				else if (depth < 2 && n.find('.') == std::string::npos && !n.empty()) stack.push_back({d + "/" + n, depth + 1});
			}
		}
	}
	return avail == 1;
}

static std::vector<std::string> forms(const std::string& w) {
	std::vector<std::string> out;
	auto add = [&](const std::string& s) {
		if (s.size() >= 2 && std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
	};
	std::string l = lowerUtf8(w);
	add(w);
	add(l);
	// English endings
	auto ends = [&](const char* e) {
		size_t n = strlen(e);
		return l.size() > n + 2 && l.compare(l.size() - n, n, e) == 0;
	};
	auto cut = [&](size_t n) { return l.substr(0, l.size() - n); };
	if (ends("'s")) add(cut(2));
	if (ends("ies")) add(cut(3) + "y");
	if (ends("es")) add(cut(2));
	if (ends("s") && !ends("ss")) add(cut(1));
	if (ends("ied")) add(cut(3) + "y");
	if (ends("ed")) {
		add(cut(2));
		add(cut(1));
		if (l.size() > 4 && l[l.size() - 3] == l[l.size() - 4]) add(cut(3)); // stopped -> stop
	}
	if (ends("ing")) {
		add(cut(3));
		add(cut(3) + "e");
		if (l.size() > 5 && l[l.size() - 4] == l[l.size() - 5]) add(cut(4)); // running -> run
	}
	if (ends("ly")) add(cut(2));
	if (ends("er")) add(cut(2));
	if (ends("est")) add(cut(3));
	return out;
}

std::vector<DictHit> Dictionaries::lookup(const std::string& word) {
	std::vector<std::shared_ptr<Dict>> ds;
	{
		std::lock_guard<std::mutex> lk(m);
		if (!loaded) load();
		ds = dicts;
	}
	std::vector<DictHit> out;
	auto fs = forms(word);
	for (auto& d : ds) {
		bool found = false;
		for (auto& f : fs) {
			for (size_t e : d->find(f)) {
				std::string text;
				if (d->article(e, text)) {
					out.push_back({d->name, d->word(e), text});
					found = true;
				}
			}
			if (found) break;
		}
		if (!found) {
			// Russian and other word forms: the closest word with the same beginning
			size_t common = 0;
			long e = d->nearest(lowerUtf8(word), common);
			std::string lw = lowerUtf8(word);
			if (e >= 0 && common >= 3 && common * 3 >= lw.size() * 2) {
				std::string text;
				if (d->article((size_t)e, text)) out.push_back({d->name, d->word((size_t)e), text});
			}
		}
	}
	return out;
}
