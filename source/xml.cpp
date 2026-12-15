#include "xml.h"
#include "util.h"
#include <cstring>
#include <unordered_map>

const std::string* XmlToken::attr(const char* name) const {
	for (auto& a : attrs) {
		size_t c = a.first.find(':');
		const char* local = c == std::string::npos ? a.first.c_str() : a.first.c_str() + c + 1;
		if (strcmp(local, name) == 0 || a.first == name) return &a.second;
	}
	return nullptr;
}

static const std::unordered_map<std::string, uint32_t>& entities() {
	static const std::unordered_map<std::string, uint32_t> m = {
	    {"amp", '&'},     {"lt", '<'},      {"gt", '>'},      {"quot", '"'},    {"apos", '\''},   {"nbsp", 0xA0},   {"shy", 0xAD},
	    {"mdash", 0x2014}, {"ndash", 0x2013}, {"laquo", 0xAB},  {"raquo", 0xBB},  {"hellip", 0x2026}, {"copy", 0xA9},  {"reg", 0xAE},
	    {"trade", 0x2122}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bdquo", 0x201E}, {"sbquo", 0x201A},
	    {"bull", 0x2022}, {"middot", 0xB7},  {"deg", 0xB0},    {"times", 0xD7},  {"minus", 0x2212}, {"sect", 0xA7},   {"para", 0xB6},
	    {"thinsp", 0x2009}, {"ensp", 0x2002}, {"emsp", 0x2003}, {"zwnj", 0x200C}, {"zwj", 0x200D},   {"euro", 0x20AC}, {"pound", 0xA3},
	    {"iexcl", 0xA1},  {"iquest", 0xBF}, {"frac12", 0xBD}, {"frac14", 0xBC}, {"frac34", 0xBE},  {"sup1", 0xB9},   {"sup2", 0xB2},
	    {"sup3", 0xB3},   {"prime", 0x2032}, {"Prime", 0x2033}, {"larr", 0x2190}, {"rarr", 0x2192},  {"dagger", 0x2020}, {"Dagger", 0x2021},
	    {"eacute", 0xE9}, {"egrave", 0xE8}, {"agrave", 0xE0}, {"ouml", 0xF6},   {"uuml", 0xFC},    {"auml", 0xE4},   {"szlig", 0xDF},
	    {"ccedil", 0xE7}, {"ecirc", 0xEA},  {"acirc", 0xE2},  {"ocirc", 0xF4},  {"iuml", 0xEF},    {"oelig", 0x153}, {"alpha", 0x3B1},
	};
	return m;
}

std::string xmlDecode(const char* b, const char* e) {
	std::string out;
	out.reserve(e - b);
	while (b < e) {
		if (*b != '&') {
			out += *b++;
			continue;
		}
		const char* semi = (const char*)memchr(b, ';', std::min<size_t>(e - b, 12));
		if (!semi) {
			out += *b++;
			continue;
		}
		std::string name(b + 1, semi);
		uint32_t cp = 0;
		if (!name.empty() && name[0] == '#') cp = (uint32_t)(name.size() > 1 && (name[1] == 'x' || name[1] == 'X') ? strtoul(name.c_str() + 2, nullptr, 16) : strtoul(name.c_str() + 1, nullptr, 10));
		else {
			auto it = entities().find(name);
			if (it != entities().end()) cp = it->second;
		}
		if (cp) {
			appendUtf8(out, cp);
			b = semi + 1;
		} else out += *b++;
	}
	return out;
}

static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

bool XmlReader::next(XmlToken& t) {
	t.attrs.clear();
	t.text.clear();
	t.name.clear();
	t.selfClose = false;
	size_t n = s.size();
	while (p < n) {
		if (s[p] != '<') {
			size_t q = s.find('<', p);
			if (q == std::string::npos) q = n;
			t.type = XmlToken::Text;
			t.text = xmlDecode(s.data() + p, s.data() + q);
			p = q;
			return true;
		}
		// markup
		if (s.compare(p, 4, "<!--") == 0) {
			size_t q = s.find("-->", p + 4);
			p = q == std::string::npos ? n : q + 3;
			continue;
		}
		if (s.compare(p, 9, "<![CDATA[") == 0) {
			size_t q = s.find("]]>", p + 9);
			if (q == std::string::npos) q = n;
			t.type = XmlToken::Text;
			t.text = s.substr(p + 9, q - p - 9);
			p = q == n ? n : q + 3;
			return true;
		}
		if (p + 1 < n && (s[p + 1] == '?' || s[p + 1] == '!')) {
			size_t q = s.find('>', p);
			p = q == std::string::npos ? n : q + 1;
			continue;
		}
		bool close = p + 1 < n && s[p + 1] == '/';
		size_t q = p + (close ? 2 : 1);
		size_t ns = q;
		while (q < n && !isSpace(s[q]) && s[q] != '>' && s[q] != '/') q++;
		std::string name = s.substr(ns, q - ns);
		size_t colon = name.find(':');
		if (colon != std::string::npos) name = name.substr(colon + 1);
		t.name = lowerAscii(name);
		// attributes
		while (q < n && s[q] != '>') {
			while (q < n && isSpace(s[q])) q++;
			if (q >= n || s[q] == '>') break;
			if (s[q] == '/') {
				t.selfClose = true;
				q++;
				continue;
			}
			size_t as = q;
			while (q < n && !isSpace(s[q]) && s[q] != '=' && s[q] != '>' && s[q] != '/') q++;
			std::string an = lowerAscii(s.substr(as, q - as));
			while (q < n && isSpace(s[q])) q++;
			std::string av;
			if (q < n && s[q] == '=') {
				q++;
				while (q < n && isSpace(s[q])) q++;
				if (q < n && (s[q] == '"' || s[q] == '\'')) {
					char quote = s[q++];
					size_t vs = q;
					while (q < n && s[q] != quote) q++;
					av = xmlDecode(s.data() + vs, s.data() + q);
					if (q < n) q++;
				} else {
					size_t vs = q;
					while (q < n && !isSpace(s[q]) && s[q] != '>') q++;
					av = xmlDecode(s.data() + vs, s.data() + q);
				}
			}
			if (!an.empty()) t.attrs.push_back({an, av});
		}
		p = q < n ? q + 1 : n;
		t.type = close ? XmlToken::Close : XmlToken::Open;
		if (t.name.empty()) continue;
		return true;
	}
	t.type = XmlToken::End;
	return false;
}

std::string xmlEncoding(const std::string& d) {
	size_t e = d.find("?>");
	if (d.compare(0, 5, "<?xml") != 0 || e == std::string::npos) {
		if (d.size() > 2 && ((uint8_t)d[0] == 0xFF && (uint8_t)d[1] == 0xFE)) return "utf-16le";
		if (d.size() > 2 && ((uint8_t)d[0] == 0xFE && (uint8_t)d[1] == 0xFF)) return "utf-16be";
		return "";
	}
	std::string decl = lowerAscii(d.substr(0, e));
	size_t k = decl.find("encoding");
	if (k == std::string::npos) return "";
	k = decl.find_first_of("\"'", k);
	if (k == std::string::npos) return "";
	size_t k2 = decl.find_first_of("\"'", k + 1);
	return decl.substr(k + 1, k2 - k - 1);
}

static const uint16_t CP1251[128] = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457};

static const uint16_t KOI8R[128] = {
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524, 0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
    0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248, 0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
    0x2550, 0x2551, 0x2552, 0x0451, 0x2553, 0x2554, 0x2555, 0x2556, 0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x255C, 0x255D, 0x255E,
    0x255F, 0x2560, 0x2561, 0x0401, 0x2562, 0x2563, 0x2564, 0x2565, 0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x256B, 0x256C, 0x00A9,
    0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433, 0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
    0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432, 0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
    0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413, 0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
    0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412, 0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A};

std::string toUtf8(const std::string& d, const std::string& enc) {
	std::string out;
	if (enc == "windows-1251" || enc == "cp1251" || enc == "win-1251") {
		out.reserve(d.size() * 2);
		for (unsigned char c : d) {
			if (c < 0x80) out += (char)c;
			else if (c >= 0xC0) appendUtf8(out, 0x410 + (c - 0xC0));
			else appendUtf8(out, CP1251[c - 0x80]);
		}
		return out;
	}
	if (enc == "koi8-r" || enc == "koi8r") {
		for (unsigned char c : d) {
			if (c < 0x80) out += (char)c;
			else appendUtf8(out, KOI8R[c - 0x80]);
		}
		return out;
	}
	if (enc.rfind("utf-16", 0) == 0) {
		bool be = enc == "utf-16be";
		size_t i = 0;
		if (d.size() >= 2 && (uint8_t)d[0] == 0xFF && (uint8_t)d[1] == 0xFE) be = false, i = 2;
		else if (d.size() >= 2 && (uint8_t)d[0] == 0xFE && (uint8_t)d[1] == 0xFF) be = true, i = 2;
		for (; i + 1 < d.size(); i += 2) {
			uint32_t u = be ? ((uint8_t)d[i] << 8 | (uint8_t)d[i + 1]) : ((uint8_t)d[i + 1] << 8 | (uint8_t)d[i]);
			if (u >= 0xD800 && u < 0xDC00 && i + 3 < d.size()) {
				uint32_t lo = be ? ((uint8_t)d[i + 2] << 8 | (uint8_t)d[i + 3]) : ((uint8_t)d[i + 3] << 8 | (uint8_t)d[i + 2]);
				u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
				i += 2;
			}
			appendUtf8(out, u);
		}
		// the declaration inside still says utf-16; drop it so nobody converts twice
		return out;
	}
	if (!enc.empty() || validUtf8(d.data(), d.size())) return d;
	// no declaration and not valid UTF-8: most likely windows-1251
	return toUtf8(d, "windows-1251");
}
