#include "bookdoc.h"
#include "i18n.h"
#include "util.h"
#include "xml.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <set>

// ---------- small helpers ----------

bool isBookFile(const std::string& name) {
	std::string n = lowerAscii(name);
	auto ends = [&](const char* e) { size_t l = strlen(e); return n.size() > l && n.compare(n.size() - l, l, e) == 0; };
	return ends(".epub") || ends(".fb2") || ends(".fb2.zip") || ends(".txt");
}

static std::string urlDecode(const std::string& s) {
	std::string o;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
			o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
			i += 2;
		} else o += s[i];
	}
	return o;
}

/** Joins a relative href to the directory of a file inside the archive and removes "." and "..". */
static std::string resolve(const std::string& baseFile, const std::string& href) {
	std::string h = urlDecode(href);
	std::string path = h[0] == '/' ? h.substr(1) : baseFile.substr(0, baseFile.rfind('/') + 1) + h;
	std::vector<std::string> parts;
	size_t i = 0;
	while (i <= path.size()) {
		size_t j = path.find('/', i);
		if (j == std::string::npos) j = path.size();
		std::string p = path.substr(i, j - i);
		if (p == "..") {
			if (!parts.empty()) parts.pop_back();
		} else if (!p.empty() && p != ".") parts.push_back(p);
		i = j + 1;
	}
	std::string out;
	for (auto& p : parts) out += (out.empty() ? "" : "/") + p;
	return out;
}

static std::string base64(const std::string& in, size_t maxOut = std::string::npos) {
	static int8_t T[256];
	static bool init = false;
	if (!init) {
		memset(T, -1, sizeof T);
		const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		for (int i = 0; i < 64; i++) T[(uint8_t)a[i]] = (int8_t)i;
		init = true;
	}
	std::string out;
	uint32_t acc = 0;
	int bits = 0;
	for (unsigned char c : in) {
		if (T[c] < 0) continue;
		acc = acc << 6 | (uint32_t)T[c];
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out += (char)((acc >> bits) & 0xFF);
			if (out.size() >= maxOut) break;
		}
	}
	return out;
}

bool imageSize(const uint8_t* d, size_t n, int& w, int& h) {
	if (n > 24 && memcmp(d, "\x89PNG", 4) == 0) {
		w = d[16] << 24 | d[17] << 16 | d[18] << 8 | d[19];
		h = d[20] << 24 | d[21] << 16 | d[22] << 8 | d[23];
		return w > 0 && h > 0;
	}
	if (n > 10 && memcmp(d, "GIF", 3) == 0) {
		w = d[6] | d[7] << 8;
		h = d[8] | d[9] << 8;
		return w > 0 && h > 0;
	}
	if (n > 30 && memcmp(d, "RIFF", 4) == 0 && memcmp(d + 8, "WEBP", 4) == 0) {
		if (memcmp(d + 12, "VP8 ", 4) == 0) {
			w = (d[26] | d[27] << 8) & 0x3FFF;
			h = (d[28] | d[29] << 8) & 0x3FFF;
		} else if (memcmp(d + 12, "VP8L", 4) == 0) {
			uint32_t b = d[21] | d[22] << 8 | d[23] << 16 | (uint32_t)d[24] << 24;
			w = (b & 0x3FFF) + 1;
			h = ((b >> 14) & 0x3FFF) + 1;
		} else if (memcmp(d + 12, "VP8X", 4) == 0) {
			w = 1 + (d[24] | d[25] << 8 | d[26] << 16);
			h = 1 + (d[27] | d[28] << 8 | d[29] << 16);
		}
		return w > 0 && h > 0;
	}
	if (n > 4 && d[0] == 0xFF && d[1] == 0xD8) {
		size_t i = 2;
		while (i + 9 < n) {
			if (d[i] != 0xFF) {
				i++;
				continue;
			}
			uint8_t m = d[i + 1];
			if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
				i += 2;
				continue;
			}
			size_t len = d[i + 2] << 8 | d[i + 3];
			if ((m >= 0xC0 && m <= 0xC3) || (m >= 0xC5 && m <= 0xC7) || (m >= 0xC9 && m <= 0xCB) || (m >= 0xCD && m <= 0xCF)) {
				h = d[i + 5] << 8 | d[i + 6];
				w = d[i + 7] << 8 | d[i + 8];
				return w > 0 && h > 0;
			}
			i += 2 + len;
		}
	}
	return false;
}

// ---------- building blocks from markup ----------

namespace {
struct Builder {
	BookDoc& doc;
	Chapter* ch = nullptr;
	Block cur;
	bool space = true; // the last character added was a space (or the block is empty)
	std::vector<std::string> ids;
	std::string file;

	explicit Builder(BookDoc& d) : doc(d) {}

	bool hasText() const {
		for (auto& r : cur.runs)
			for (char c : r.text)
				if (c != ' ' && c != '\n') return true;
		return false;
	}
	void anchorHere() {
		if (!ch) return;
		for (auto& id : ids) doc.anchors[file + "#" + id] = {(int)doc.chapters.size() - 1, (int)ch->blocks.size()};
		ids.clear();
	}
	void push(Block&& b) {
		anchorHere();
		ch->blocks.push_back(std::move(b));
	}
	void flush() {
		if (!ch) return;
		if (!hasText()) {
			cur.runs.clear();
			space = true;
			return;
		}
		// trim trailing spaces
		while (!cur.runs.empty()) {
			std::string& t = cur.runs.back().text;
			while (!t.empty() && (t.back() == ' ' || t.back() == '\n')) t.pop_back();
			if (t.empty()) cur.runs.pop_back();
			else break;
		}
		Block b = cur;
		cur.runs.clear();
		space = true;
		push(std::move(b));
	}
	void start(const Block& proto) {
		flush();
		cur = proto;
		cur.runs.clear();
		space = true;
	}
	void text(const std::string& s, uint8_t style, int link) {
		if (!ch) return;
		std::string t;
		if (cur.keep) {
			// keep line breaks, collapse other runs of spaces
			for (char c : s) {
				if (c == '\r') continue;
				if (c == '\t') c = ' ';
				t += c;
			}
			if (!cur.runs.empty() || !t.empty()) {
				// drop the first newline right after the opening tag
				if (cur.runs.empty() && !t.empty() && t[0] == '\n') t.erase(0, 1);
			}
		} else {
			for (char c : s) {
				bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
				if (ws) {
					if (!space) t += ' ';
					space = true;
				} else {
					t += c;
					space = false;
				}
			}
			// a non-breaking space is not collapsed but counts as text
		}
		if (t.empty()) return;
		if (!cur.runs.empty() && cur.runs.back().style == style && cur.runs.back().link == link) cur.runs.back().text += t;
		else cur.runs.push_back({t, style, link});
	}
	void lineBreak(uint8_t style) {
		if (!ch) return;
		if (cur.runs.empty() && !hasText()) return;
		// remove a space right before the break
		if (!cur.runs.empty() && !cur.runs.back().text.empty() && cur.runs.back().text.back() == ' ') cur.runs.back().text.pop_back();
		cur.runs.push_back({"\n", style, -1});
		space = true;
	}
	void image(const std::string& ref, int w, int h) {
		if (!ch) return;
		Block proto = cur;
		flush();
		Block b;
		b.kind = Block::Image;
		b.image = ref;
		b.iw = w;
		b.ih = h;
		b.align = 2;
		push(std::move(b));
		cur = proto;
		cur.runs.clear();
	}
	void simple(Block::Kind k) {
		if (!ch) return;
		Block proto = cur;
		flush();
		if (k == Block::Gap && (ch->blocks.empty() || ch->blocks.back().kind == Block::Gap)) {
			cur = proto;
			return;
		}
		Block b;
		b.kind = k;
		push(std::move(b));
		cur = proto;
		cur.runs.clear();
	}
	void newChapter(const std::string& f) {
		flush();
		if (ch && ch->blocks.empty()) {
			ch->file = f;
			file = f;
			return;
		}
		doc.chapters.push_back(Chapter());
		ch = &doc.chapters.back();
		ch->file = f;
		file = f;
	}
	std::string blockText(const Block& b) const {
		std::string s;
		for (auto& r : b.runs) s += r.text;
		return s;
	}
};

// ---------- a very small CSS reader ----------

struct CssStyle {
	int align = -1, italic = -1, bold = -1, indent = -1, hidden = -1;
	float size = 0, margin = -1;
	void merge(const CssStyle& o) {
		if (o.align >= 0) align = o.align;
		if (o.italic >= 0) italic = o.italic;
		if (o.bold >= 0) bold = o.bold;
		if (o.indent >= 0) indent = o.indent;
		if (o.hidden >= 0) hidden = o.hidden;
		if (o.size > 0) size = o.size;
		if (o.margin >= 0) margin = o.margin;
	}
};

static float cssLength(const std::string& v, float em = 16) {
	float f = (float)atof(v.c_str());
	if (v.find("em") != std::string::npos) return f;
	if (v.find("px") != std::string::npos || v.find("pt") != std::string::npos) return f / em;
	if (v.find('%') != std::string::npos) return f / 100 * 2;
	return f;
}

struct Css {
	std::map<std::string, CssStyle> rules; // "tag", ".cls", "tag.cls"
	void parse(const std::string& css) {
		size_t i = 0;
		while (i < css.size()) {
			size_t ob = css.find('{', i);
			if (ob == std::string::npos) break;
			size_t cb = css.find('}', ob);
			if (cb == std::string::npos) break;
			std::string sel = css.substr(i, ob - i), body = css.substr(ob + 1, cb - ob - 1);
			i = cb + 1;
			// strip comments and @-rules
			size_t cm;
			while ((cm = sel.find("/*")) != std::string::npos) {
				size_t ce = sel.find("*/", cm);
				sel.erase(cm, ce == std::string::npos ? std::string::npos : ce + 2 - cm);
			}
			if (sel.find('@') != std::string::npos) continue;
			CssStyle st;
			size_t k = 0;
			while (k < body.size()) {
				size_t sc = body.find(';', k);
				if (sc == std::string::npos) sc = body.size();
				std::string decl = body.substr(k, sc - k);
				k = sc + 1;
				size_t col = decl.find(':');
				if (col == std::string::npos) continue;
				std::string p = lowerAscii(decl.substr(0, col)), v = lowerAscii(decl.substr(col + 1));
				p.erase(std::remove_if(p.begin(), p.end(), ::isspace), p.end());
				while (!v.empty() && isspace((unsigned char)v[0])) v.erase(0, 1);
				if (p == "text-align") st.align = v.rfind("center", 0) == 0 ? 2 : v.rfind("right", 0) == 0 ? 3 : v.rfind("left", 0) == 0 ? 1 : 0;
				else if (p == "font-style") st.italic = v.rfind("italic", 0) == 0 || v.rfind("oblique", 0) == 0;
				else if (p == "font-weight") st.bold = v.rfind("bold", 0) == 0 || atoi(v.c_str()) >= 600;
				else if (p == "text-indent") st.indent = cssLength(v) > 0.1f;
				else if (p == "display") st.hidden = v.rfind("none", 0) == 0;
				else if (p == "margin-left" || p == "padding-left") st.margin = std::max(0.f, cssLength(v));
				else if (p == "font-size") {
					float f = 0;
					if (v.find("larger") != std::string::npos) f = 1.2f;
					else if (v.find("smaller") != std::string::npos) f = 0.85f;
					else if (v.find("x-large") != std::string::npos) f = 1.5f;
					else if (v.find("large") != std::string::npos) f = 1.2f;
					else if (v.find("small") != std::string::npos) f = 0.85f;
					else if (v.find("em") != std::string::npos || v.find('%') != std::string::npos) f = v.find('%') != std::string::npos ? (float)atof(v.c_str()) / 100 : (float)atof(v.c_str());
					if (f > 0.5f && f < 3) st.size = f;
				}
			}
			// each selector of the list
			size_t a = 0;
			while (a <= sel.size()) {
				size_t b = sel.find(',', a);
				if (b == std::string::npos) b = sel.size();
				std::string one = sel.substr(a, b - a);
				a = b + 1;
				while (!one.empty() && isspace((unsigned char)one.back())) one.pop_back();
				while (!one.empty() && isspace((unsigned char)one[0])) one.erase(0, 1);
				// only the last simple part of a descendant selector
				size_t sp = one.find_last_of(" >+~");
				if (sp != std::string::npos) one = one.substr(sp + 1);
				if (one.empty() || one.find_first_of(":[#*") != std::string::npos) continue;
				rules[lowerAscii(one)].merge(st);
			}
		}
	}
	CssStyle style(const std::string& tag, const std::string* cls) const {
		CssStyle st;
		auto it = rules.find(tag);
		if (it != rules.end()) st.merge(it->second);
		if (cls) {
			size_t i = 0;
			while (i < cls->size()) {
				size_t j = cls->find(' ', i);
				if (j == std::string::npos) j = cls->size();
				std::string c = lowerAscii(cls->substr(i, j - i));
				i = j + 1;
				if (c.empty()) continue;
				auto a = rules.find("." + c);
				if (a != rules.end()) st.merge(a->second);
				auto b = rules.find(tag + "." + c);
				if (b != rules.end()) st.merge(b->second);
			}
		}
		return st;
	}
};

static const std::set<std::string> BLOCK_TAGS = {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "li", "dt", "dd", "blockquote", "section", "article",
                                                 "aside", "header", "footer", "figure", "figcaption", "table", "tr", "td", "th", "pre", "ul", "ol",
                                                 "dl", "body", "center", "nav", "main", "address", "caption", "tbody", "thead", "tfoot"};
static const std::set<std::string> VOID_TAGS = {"img", "br", "hr", "meta", "link", "input", "col", "area", "base", "wbr", "source", "param"};
} // namespace

// ---------- EPUB ----------

struct EpubParser {
	BookDoc& doc;
	Css css;
	explicit EpubParser(BookDoc& d) : doc(d) {}

	struct Frame {
		std::string tag;
		bool block = false, hidden = false;
		Block proto;
		uint8_t style = 0;
		int link = -1;
	};

	void parseHtml(Builder& b, const std::string& file, const std::string& html) {
		XmlReader xr(html);
		XmlToken t;
		std::vector<Frame> st;
		Frame root;
		root.tag = "#root";
		root.block = true;
		st.push_back(root);
		b.start(root.proto);
		while (xr.next(t)) {
			Frame& top = st.back();
			if (t.type == XmlToken::Text) {
				if (!top.hidden) b.text(t.text, top.style, top.link);
				continue;
			}
			if (t.type == XmlToken::Close) {
				int k = (int)st.size() - 1;
				while (k > 0 && st[k].tag != t.name) k--;
				if (k <= 0) continue;
				bool anyBlock = false;
				for (int i = (int)st.size() - 1; i >= k; i--) anyBlock |= st[i].block && !st[i].hidden;
				st.resize(k);
				if (anyBlock) b.start(st.back().proto);
				continue;
			}
			// opening tag
			const std::string& n = t.name;
			bool isVoid = VOID_TAGS.count(n) || t.selfClose;
			if (top.hidden) {
				if (!isVoid) {
					Frame f = top;
					f.tag = n;
					st.push_back(f);
				}
				continue;
			}
			if (const std::string* id = t.attr("id")) b.ids.push_back(*id);
			if (const std::string* nm = t.attr("name"))
				if (n == "a") b.ids.push_back(*nm);
			if (n == "img" || n == "image") {
				const std::string* src = t.attr("src");
				if (!src) src = t.attr("href");
				if (src) addImage(b, file, *src);
				if (!isVoid) {
					Frame f = top;
					f.tag = n;
					st.push_back(f);
				}
				continue;
			}
			if (n == "br") {
				b.lineBreak(top.style);
				continue;
			}
			if (n == "hr") {
				b.simple(Block::Rule);
				continue;
			}
			Frame f = top;
			f.tag = n;
			f.block = false;
			CssStyle cs = css.style(n, t.attr("class"));
			if (n == "head" || n == "style" || n == "script" || n == "title" || cs.hidden == 1) f.hidden = true;
			if (BLOCK_TAGS.count(n)) {
				f.block = true;
				Block& p = f.proto;
				p.kind = Block::Para;
				p.level = 0;
				p.before = 0;
				if (n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6') {
					p.kind = Block::Heading;
					p.level = (uint8_t)(n[1] - '0');
					p.align = 2;
					p.indent = false;
					static const float SZ[] = {1.6f, 1.4f, 1.25f, 1.12f, 1.05f, 1};
					p.size = SZ[p.level - 1];
					p.before = 1;
					f.style |= ST_BOLD;
				} else if (n == "blockquote") {
					p.margin = (uint8_t)std::min(6, p.margin + 2);
				} else if (n == "dd") {
					p.margin = (uint8_t)std::min(6, p.margin + 1);
				} else if (n == "pre") {
					p.keep = true;
					p.align = 1;
					p.indent = false;
					f.style |= ST_MONO;
				} else if (n == "center") {
					p.align = 2;
				} else if (n == "figcaption" || n == "caption") {
					p.align = 2;
					p.indent = false;
					p.size = 0.9f;
				} else if (n == "li") {
					p.indent = false;
				} else if (n == "td" || n == "th") {
					p.indent = false;
					p.align = 1;
				}
				if (cs.align >= 0) p.align = (uint8_t)cs.align;
				// the first line indent follows the reader settings, not the book style
				if (cs.size > 0) p.size = std::clamp(p.size * cs.size, 0.7f, 2.2f);
				if (cs.margin >= 0.9f) p.margin = (uint8_t)std::min(6.f, p.margin + std::round(cs.margin));
				if (p.align == 2 || p.align == 3) p.indent = false;
			} else {
				if (n == "i" || n == "em" || n == "cite" || n == "dfn" || n == "var") f.style |= ST_ITALIC;
				else if (n == "b" || n == "strong") f.style |= ST_BOLD;
				else if (n == "sup") f.style |= ST_SUP;
				else if (n == "sub" || n == "small") f.style |= ST_SMALL;
				else if (n == "code" || n == "tt" || n == "kbd" || n == "samp") f.style |= ST_MONO;
				else if (n == "a") {
					const std::string* href = t.attr("href");
					if (href && !href->empty() && href->find("://") == std::string::npos && href->rfind("mailto:", 0) != 0) {
						Link l;
						l.target = (*href)[0] == '#' ? file + *href : resolve(file, href->substr(0, href->find('#'))) + (href->find('#') != std::string::npos ? href->substr(href->find('#')) : "");
						const std::string* et = t.attr("type");
						l.note = et && (et->find("noteref") != std::string::npos);
						f.link = (int)doc.links.size();
						doc.links.push_back(l);
					}
				}
			}
			if (cs.italic >= 0) f.style = cs.italic ? (f.style | ST_ITALIC) : (f.style & ~ST_ITALIC);
			if (cs.bold >= 0) f.style = cs.bold ? (f.style | ST_BOLD) : (f.style & ~ST_BOLD);
			if (f.block && !f.hidden) {
				b.start(f.proto);
				if (n == "li") b.text(st.back().tag == "ol" ? "" : "• ", f.style, -1);
			}
			if (!isVoid) st.push_back(f);
		}
		b.flush();
		b.anchorHere();
	}

	void addImage(Builder& b, const std::string& file, const std::string& src) {
		std::string ref = resolve(file, src);
		std::vector<uint8_t> bytes;
		int w = 0, h = 0;
		if (doc.image(ref, bytes)) imageSize(bytes.data(), bytes.size(), w, h);
		if (w < 8 || h < 8) {
			if (w > 0) return; // tiny decorations
			w = 600, h = 800;
		}
		b.image(ref, w, h);
	}
};

static bool readEntry(const std::vector<ZipEntry>& zip, const std::map<std::string, size_t>& idx, const std::string& zipPath, const std::string& name,
                      std::string& out) {
	auto it = idx.find(name);
	if (it == idx.end()) return false;
	std::vector<uint8_t> v;
	std::string err;
	if (!readZipEntry(zipPath, zip[it->second], v, err)) return false;
	out.assign(v.begin(), v.end());
	return true;
}

bool BookDoc::loadEpub(std::string& err) {
	std::string container, opfPath, opf;
	if (!readEntry(zip, zipIndex, path, "META-INF/container.xml", container)) {
		err = tr("Это не EPUB: нет META-INF/container.xml");
		return false;
	}
	{
		XmlReader xr(container);
		XmlToken t;
		while (xr.next(t))
			if (t.type == XmlToken::Open && t.name == "rootfile")
				if (const std::string* fp = t.attr("full-path")) {
					opfPath = urlDecode(*fp);
					break;
				}
	}
	if (opfPath.empty() || !readEntry(zip, zipIndex, path, opfPath, opf)) {
		err = tr("Не найдено описание книги (OPF)");
		return false;
	}
	struct Item {
		std::string href, type, props;
	};
	std::map<std::string, Item> manifest;
	std::vector<std::string> spine;
	std::string tocId, coverId, navHref;
	{
		XmlReader xr(opf);
		XmlToken t;
		std::string field;
		while (xr.next(t)) {
			if (t.type == XmlToken::Open) {
				field.clear();
				if (t.name == "title" && title.empty()) field = "title";
				else if (t.name == "creator" && author.empty()) field = "creator";
				else if (t.name == "language" && lang.empty()) field = "language";
				else if (t.name == "meta") {
					const std::string* nm = t.attr("name");
					const std::string* ct = t.attr("content");
					const std::string* prop = t.attr("property");
					if (nm && ct && *nm == "cover") coverId = *ct;
					if (nm && ct && *nm == "calibre:series") series = *ct;
					if (nm && ct && *nm == "calibre:series_index") seriesNo = atof(ct->c_str());
					// EPUB 3: <meta property="belongs-to-collection">Name</meta>, <meta property="group-position">2</meta>
					if (prop && *prop == "belongs-to-collection" && series.empty()) field = "series";
					if (prop && *prop == "group-position" && seriesNo == 0) field = "seriesNo";
				} else if (t.name == "item") {
					const std::string *id = t.attr("id"), *href = t.attr("href"), *mt = t.attr("media-type"), *pr = t.attr("properties");
					if (id && href) manifest[*id] = {resolve(opfPath, *href), mt ? *mt : "", pr ? *pr : ""};
					if (pr && pr->find("nav") != std::string::npos && href) navHref = resolve(opfPath, *href);
					if (pr && pr->find("cover-image") != std::string::npos && id) coverId = *id;
				} else if (t.name == "spine") {
					if (const std::string* tc = t.attr("toc")) tocId = *tc;
				} else if (t.name == "itemref") {
					if (const std::string* ir = t.attr("idref")) spine.push_back(*ir);
				}
			} else if (t.type == XmlToken::Text && !field.empty()) {
				std::string v = t.text;
				while (!v.empty() && isspace((unsigned char)v.back())) v.pop_back();
				while (!v.empty() && isspace((unsigned char)v[0])) v.erase(0, 1);
				if (field == "title") title += v;
				else if (field == "creator") author += v;
				else if (field == "series") series += v;
				else if (field == "seriesNo") seriesNo = atof(v.c_str());
				else lang += v;
			} else if (t.type == XmlToken::Close) field.clear();
		}
	}
	if (!coverId.empty() && manifest.count(coverId)) {
		const Item& it = manifest[coverId];
		if (it.type.rfind("image/", 0) == 0) coverRef = it.href;
	}
	if (coverRef.empty())
		for (auto& [id, it] : manifest)
			if (it.type.rfind("image/", 0) == 0 && lowerAscii(id + it.href).find("cover") != std::string::npos) {
				coverRef = it.href;
				break;
			}
	EpubParser ep(*this);
	for (auto& [id, it] : manifest)
		if (it.type == "text/css") {
			std::string css;
			if (readEntry(zip, zipIndex, path, it.href, css)) ep.css.parse(css);
		}
	Builder b(*this);
	for (auto& id : spine) {
		auto it = manifest.find(id);
		if (it == manifest.end()) continue;
		std::string html;
		if (!readEntry(zip, zipIndex, path, it->second.href, html)) continue;
		b.newChapter(it->second.href);
		ep.parseHtml(b, it->second.href, html);
	}
	b.flush();
	// drop empty chapters but keep their anchors pointing to the next one
	// table of contents
	std::function<void(const std::string&, const std::string&, int)> addToc = [&](const std::string& label, const std::string& target, int level) {
		std::string l = label;
		while (!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
		while (!l.empty() && isspace((unsigned char)l[0])) l.erase(0, 1);
		if (l.empty()) return;
		TocItem ti;
		ti.title = l;
		ti.level = level;
		auto a = anchors.find(target);
		if (a != anchors.end()) {
			ti.chapter = a->second.first;
			ti.block = a->second.second;
		} else {
			std::string f = target.substr(0, target.find('#'));
			ti.chapter = -1;
			for (size_t c = 0; c < chapters.size(); c++)
				if (chapters[c].file == f) {
					ti.chapter = (int)c;
					break;
				}
			if (ti.chapter < 0) return;
		}
		toc.push_back(ti);
	};
	std::string nav;
	if (!navHref.empty() && readEntry(zip, zipIndex, path, navHref, nav)) {
		XmlReader xr(nav);
		XmlToken t;
		bool inToc = false;
		int depth = 0, navDepth = 0, olDepth = 0;
		std::string href, label;
		bool inA = false;
		while (xr.next(t)) {
			if (t.type == XmlToken::Open && !t.selfClose) depth++;
			if (t.type == XmlToken::Open && t.name == "nav") {
				const std::string* ty = t.attr("type");
				if (ty && ty->find("toc") != std::string::npos) inToc = true, navDepth = depth;
			} else if (inToc && t.type == XmlToken::Open && t.name == "ol") olDepth++;
			else if (inToc && t.type == XmlToken::Close && t.name == "ol") olDepth--;
			else if (inToc && t.type == XmlToken::Open && t.name == "a") {
				const std::string* h = t.attr("href");
				href = h ? resolve(navHref, h->substr(0, h->find('#'))) + (h->find('#') != std::string::npos ? h->substr(h->find('#')) : "") : "";
				label.clear();
				inA = true;
			} else if (inA && t.type == XmlToken::Text) label += t.text;
			else if (inA && t.type == XmlToken::Close && t.name == "a") {
				inA = false;
				addToc(label, href, std::max(0, olDepth - 1));
			}
			if (t.type == XmlToken::Close) {
				if (inToc && t.name == "nav" && depth == navDepth) inToc = false;
				depth--;
			}
		}
	}
	if (toc.empty() && !tocId.empty() && manifest.count(tocId)) {
		std::string ncx;
		std::string ncxPath = manifest[tocId].href;
		if (readEntry(zip, zipIndex, path, ncxPath, ncx)) {
			XmlReader xr(ncx);
			XmlToken t;
			int level = 0;
			std::string label;
			bool inText = false;
			while (xr.next(t)) {
				if (t.type == XmlToken::Open && t.name == "navpoint") {
					level++;
					label.clear();
				} else if (t.type == XmlToken::Close && t.name == "navpoint") level--;
				else if (t.type == XmlToken::Open && t.name == "text") inText = true;
				else if (t.type == XmlToken::Close && t.name == "text") inText = false;
				else if (inText && t.type == XmlToken::Text) label += t.text;
				else if (t.type == XmlToken::Open && t.name == "content") {
					const std::string* src = t.attr("src");
					if (src) {
						std::string tg = resolve(ncxPath, src->substr(0, src->find('#'))) + (src->find('#') != std::string::npos ? src->substr(src->find('#')) : "");
						addToc(label, tg, std::max(0, level - 1));
					}
					label.clear();
				}
			}
		}
	}
	return !chapters.empty();
}

// ---------- FB2 ----------

struct Fb2Parser {
	BookDoc& doc;
	explicit Fb2Parser(BookDoc& d) : doc(d) {}

	void parse(const std::string& xml) {
		XmlReader xr(xml);
		XmlToken t;
		Builder b(doc);
		struct Frame {
			std::string tag;
			Block proto;
			uint8_t style = 0;
			int link = -1;
			bool block = false;
		};
		std::vector<Frame> st;
		st.push_back(Frame{"#root", Block(), 0, -1, true});
		bool inDesc = false, inTitleInfo = false, inNotes = false, inBinary = false, inBody = false;
		int sectionDepth = 0, bodyCount = 0;
		std::string field, binId, binData, firstName, middleName, lastName;
		// notes
		std::string noteId, noteText;
		int noteDepth = 0;
		bool noteTitle = false;
		// titles for the table of contents
		bool inTitle = false;
		std::string titleText;
		int titleChapter = 0, titleBlock = 0;
		while (xr.next(t)) {
			const std::string& n = t.name;
			if (t.type == XmlToken::Open) {
				if (n == "description") inDesc = true;
				else if (n == "title-info") inTitleInfo = true;
				else if (n == "binary") {
					inBinary = true;
					const std::string* id = t.attr("id");
					binId = id ? *id : "";
					binData.clear();
					continue;
				} else if (n == "body") {
					bodyCount++;
					const std::string* nm = t.attr("name");
					inNotes = (nm && (*nm == "notes" || *nm == "comments")) || bodyCount > 1;
					inBody = !inNotes;
					if (inBody && !b.ch) b.newChapter("");
					continue;
				}
				if (inDesc) {
					if (inTitleInfo) {
						if (n == "book-title" || n == "first-name" || n == "middle-name" || n == "last-name" || n == "lang") field = n;
						else if (n == "sequence" && doc.series.empty()) {
							if (const std::string* sn = t.attr("name")) doc.series = *sn;
							if (const std::string* no = t.attr("number")) doc.seriesNo = atof(no->c_str());
						}
						else if (n == "image") {
							const std::string* h = t.attr("href");
							if (h && doc.coverRef.empty()) doc.coverRef = h->rfind('#', 0) == 0 ? h->substr(1) : *h;
						}
					}
					continue;
				}
				if (inNotes) {
					if (n == "section") {
						noteDepth++;
						if (const std::string* id = t.attr("id")) {
							noteId = *id;
							noteText.clear();
						}
					} else if (n == "title") {
						noteTitle = true;
					} else if (n == "p" || n == "v") {
						if (!noteText.empty() && noteText.back() != ' ') noteText += ' ';
					}
					continue;
				}
				if (!inBody) continue;
				if (const std::string* id = t.attr("id")) b.ids.push_back(*id);
				Frame f = st.back();
				f.tag = n;
				f.block = false;
				Block& p = f.proto;
				if (n == "section") {
					sectionDepth++;
					if (sectionDepth <= 2 && b.ch && !b.ch->blocks.empty()) b.newChapter("");
					f.block = true;
					p = Block();
				} else if (n == "title") {
					f.block = true;
					p.kind = Block::Heading;
					p.level = (uint8_t)std::clamp(sectionDepth, 1, 6);
					p.align = 2;
					p.indent = false;
					static const float SZ[] = {1.5f, 1.35f, 1.2f, 1.1f, 1.05f, 1};
					p.size = SZ[p.level - 1];
					p.before = 1;
					f.style |= ST_BOLD;
					inTitle = true;
					titleText.clear();
					b.flush();
					titleChapter = (int)doc.chapters.size() - 1;
					titleBlock = (int)b.ch->blocks.size();
				} else if (n == "subtitle") {
					f.block = true;
					p.kind = Block::Heading;
					p.level = 6;
					p.align = 2;
					p.indent = false;
					p.before = 0.5f;
					f.style |= ST_BOLD;
				} else if (n == "epigraph") {
					f.block = true;
					p.margin = (uint8_t)std::min(6, p.margin + 3);
					p.size = 0.92f;
					f.style |= ST_ITALIC;
				} else if (n == "cite") {
					f.block = true;
					p.margin = (uint8_t)std::min(6, p.margin + 2);
				} else if (n == "poem" || n == "stanza") {
					f.block = true;
					if (n == "poem") p.margin = (uint8_t)std::min(6, p.margin + 2);
					p.indent = false;
					p.align = 1;
					if (n == "stanza") b.simple(Block::Gap);
				} else if (n == "v") {
					f.block = true;
					p.indent = false;
					p.align = 1;
				} else if (n == "text-author") {
					f.block = true;
					p.align = 3;
					p.indent = false;
					f.style |= ST_ITALIC;
				} else if (n == "p" || n == "td" || n == "th") {
					f.block = true;
				} else if (n == "empty-line") {
					b.simple(Block::Gap);
					if (t.selfClose) continue;
				} else if (n == "image") {
					const std::string* h = t.attr("href");
					if (h) addImage(b, h->rfind('#', 0) == 0 ? h->substr(1) : *h);
					if (t.selfClose) continue;
				} else if (n == "emphasis") f.style |= ST_ITALIC;
				else if (n == "strong") f.style |= ST_BOLD;
				else if (n == "sup") f.style |= ST_SUP;
				else if (n == "sub") f.style |= ST_SMALL;
				else if (n == "code") f.style |= ST_MONO;
				else if (n == "a") {
					const std::string* h = t.attr("href");
					if (h && !h->empty() && h->find("://") == std::string::npos) {
						Link l;
						l.target = *h;
						const std::string* ty = t.attr("type");
						l.note = (ty && *ty == "note") || h->rfind('#', 0) == 0;
						f.link = (int)doc.links.size();
						doc.links.push_back(l);
					}
				}
				if (f.block && n != "section" && n != "poem" && n != "stanza" && n != "epigraph" && n != "cite") b.start(f.proto);
				else if (f.block) b.start(f.proto);
				if (!t.selfClose) st.push_back(f);
			} else if (t.type == XmlToken::Close) {
				if (n == "description") inDesc = false;
				else if (n == "title-info") inTitleInfo = false;
				else if (n == "binary") {
					if (!binId.empty()) doc.binaries[binId] = binData;
					inBinary = false;
					continue;
				} else if (n == "body") {
					b.flush();
					inBody = false;
					inNotes = false;
					continue;
				}
				if (inDesc) {
					field.clear();
					continue;
				}
				if (inNotes) {
					if (n == "title") noteTitle = false;
					if (n == "section") {
						if (!noteId.empty()) {
							std::string tx = noteText;
							while (!tx.empty() && tx.back() == ' ') tx.pop_back();
							while (!tx.empty() && tx[0] == ' ') tx.erase(0, 1);
							doc.notes["#" + noteId] = tx;
						}
						noteId.clear();
						noteDepth--;
					}
					continue;
				}
				if (!inBody) continue;
				int k = (int)st.size() - 1;
				while (k > 0 && st[k].tag != n) k--;
				if (k <= 0) continue;
				bool anyBlock = false;
				for (int i = (int)st.size() - 1; i >= k; i--) anyBlock |= st[i].block;
				st.resize(k);
				if (n == "section") sectionDepth--;
				if (n == "title" && inTitle) {
					inTitle = false;
					b.flush();
					std::string tt = titleText;
					while (!tt.empty() && tt.back() == ' ') tt.pop_back();
					if (!tt.empty() && titleChapter >= 0) {
						doc.toc.push_back({tt, titleChapter, titleBlock, std::max(0, sectionDepth - 1)});
						if (doc.chapters[titleChapter].title.empty()) doc.chapters[titleChapter].title = tt;
					}
				}
				if (anyBlock) b.start(st.back().proto);
			} else if (t.type == XmlToken::Text) {
				if (inBinary) {
					binData += t.text;
					continue;
				}
				if (inDesc) {
					std::string v = t.text;
					while (!v.empty() && isspace((unsigned char)v.back())) v.pop_back();
					while (!v.empty() && isspace((unsigned char)v[0])) v.erase(0, 1);
					if (field == "book-title") doc.title += v;
					else if (field == "first-name" && firstName.empty()) firstName = v;
					else if (field == "middle-name" && middleName.empty()) middleName = v;
					else if (field == "last-name" && lastName.empty()) lastName = v;
					else if (field == "lang") doc.lang = v;
					continue;
				}
				if (inNotes) {
					if (!noteId.empty() && !noteTitle) {
						for (char c : t.text) {
							bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
							if (ws) {
								if (!noteText.empty() && noteText.back() != ' ') noteText += ' ';
							} else noteText += c;
						}
					}
					continue;
				}
				if (!inBody) continue;
				b.text(t.text, st.back().style, st.back().link);
				if (inTitle) {
					for (char c : t.text) {
						bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
						if (ws) {
							if (!titleText.empty() && titleText.back() != ' ') titleText += ' ';
						} else titleText += c;
					}
				}
			}
			if (t.type == XmlToken::Open && n == "p" && inTitle && !titleText.empty() && titleText.back() != ' ') titleText += ". ";
		}
		b.flush();
		if (doc.author.empty()) {
			doc.author = firstName;
			if (!middleName.empty()) doc.author += (doc.author.empty() ? "" : " ") + middleName;
			if (!lastName.empty()) doc.author += (doc.author.empty() ? "" : " ") + lastName;
		}
	}

	void addImage(Builder& b, const std::string& id) {
		int w = 600, h = 800;
		auto it = doc.binaries.find(id);
		if (it != doc.binaries.end()) {
			std::string head = base64(it->second, 65536);
			int iw = 0, ih = 0;
			if (imageSize((const uint8_t*)head.data(), head.size(), iw, ih)) w = iw, h = ih;
		}
		b.image(id, w, h);
	}
};

/** FB2 keeps the pictures at the end of the file: collect them before the text. */
static void collectBinaries(const std::string& xml, std::map<std::string, std::string>& out) {
	size_t p = 0;
	while ((p = xml.find("<binary", p)) != std::string::npos) {
		size_t te = xml.find('>', p);
		size_t end = xml.find("</binary>", te);
		if (te == std::string::npos || end == std::string::npos) break;
		std::string tag = xml.substr(p, te - p);
		size_t i = tag.find("id=");
		if (i != std::string::npos) {
			char q = tag[i + 3];
			size_t e = tag.find(q, i + 4);
			out[tag.substr(i + 4, e - i - 4)] = xml.substr(te + 1, end - te - 1);
		}
		p = end + 9;
	}
}

bool BookDoc::loadFb2(const std::string& raw, std::string& err) {
	std::string xml = toUtf8(raw, xmlEncoding(raw));
	collectBinaries(xml, binaries);
	Fb2Parser fp(*this);
	fp.parse(xml);
	if (chapters.empty()) {
		err = tr("В книге не найден текст");
		return false;
	}
	return true;
}

// ---------- TXT ----------

bool BookDoc::loadTxt(const std::string& raw) {
	std::string s = toUtf8(raw, raw.size() > 2 && (uint8_t)raw[0] == 0xFF && (uint8_t)raw[1] == 0xFE ? "utf-16le" : "");
	if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
	std::vector<std::string> lines;
	size_t i = 0;
	while (i <= s.size()) {
		size_t j = s.find('\n', i);
		if (j == std::string::npos) j = s.size();
		std::string l = s.substr(i, j - i);
		if (!l.empty() && l.back() == '\r') l.pop_back();
		lines.push_back(l);
		i = j + 1;
	}
	size_t blank = 0;
	for (auto& l : lines)
		if (l.find_first_not_of(" \t") == std::string::npos) blank++;
	bool byBlank = blank * 20 > lines.size(); // paragraphs are separated by empty lines
	Builder b(*this);
	b.newChapter("");
	Block proto;
	b.start(proto);
	int paras = 0;
	std::string para;
	auto put = [&]() {
		if (para.find_first_not_of(" \t") == std::string::npos) return para.clear();
		std::string low = lowerUtf8(para.substr(0, 40));
		bool head = para.size() < 80 && (low.rfind("глава", 0) == 0 || low.rfind("chapter", 0) == 0 || low.rfind("часть", 0) == 0);
		if ((head && paras > 3) || paras > 300) {
			b.newChapter("");
			paras = 0;
		}
		Block p;
		if (head) {
			p.kind = Block::Heading;
			p.level = 2;
			p.align = 2;
			p.indent = false;
			p.size = 1.3f;
			p.before = 1;
		}
		b.start(p);
		b.text(para, head ? ST_BOLD : 0, -1);
		b.flush();
		if (head) {
			toc.push_back({para, (int)chapters.size() - 1, (int)b.ch->blocks.size() - 1, 0});
			if (b.ch->title.empty()) b.ch->title = para;
		}
		paras++;
		para.clear();
	};
	for (auto& l : lines) {
		bool empty = l.find_first_not_of(" \t") == std::string::npos;
		if (byBlank) {
			if (empty) put();
			else para += (para.empty() ? "" : " ") + l;
		} else {
			para = l;
			put();
		}
	}
	put();
	return !chapters.empty();
}

// ---------- common ----------

void BookDoc::finish() {
	// remove empty chapters
	std::vector<int> remap(chapters.size(), -1);
	std::vector<Chapter> kept;
	for (size_t c = 0; c < chapters.size(); c++) {
		if (chapters[c].blocks.empty()) continue;
		remap[c] = (int)kept.size();
		kept.push_back(std::move(chapters[c]));
	}
	auto fix = [&](int c) {
		for (size_t k = c; k < remap.size(); k++)
			if (remap[k] >= 0) return remap[k];
		return std::max(0, (int)kept.size() - 1);
	};
	for (auto& t : toc) t.block = remap[t.chapter] >= 0 ? t.block : 0, t.chapter = fix(t.chapter);
	for (auto& [k, v] : anchors) v.second = remap[v.first] >= 0 ? v.second : 0, v.first = fix(v.first);
	chapters = std::move(kept);
	totalChars = 0;
	for (auto& ch : chapters) {
		ch.chars = 0;
		for (auto& b : ch.blocks) {
			b.chars = 0;
			for (auto& r : b.runs) b.chars += (int)r.text.size();
			ch.chars += std::max(b.chars, b.kind == Block::Image ? 400 : 1);
		}
		totalChars += ch.chars;
	}
	// notes from EPUB links: the text of the block the link points to
	std::set<std::pair<int, int>> anchored;
	for (auto& [k, v] : anchors) anchored.insert(v);
	for (auto& l : links) {
		if (notes.count(l.target)) {
			l.note = true;
			continue;
		}
		auto a = anchors.find(l.target);
		if (a == anchors.end()) continue;
		int c = a->second.first, bi = a->second.second;
		if (c < 0 || c >= (int)chapters.size() || bi >= (int)chapters[c].blocks.size()) continue;
		std::string tx;
		for (int k = bi; k < (int)chapters[c].blocks.size() && k < bi + 6; k++) {
			if (k > bi && anchored.count({c, k})) break;
			for (auto& r : chapters[c].blocks[k].runs) tx += r.text == "\n" ? " " : r.text;
			tx += " ";
			if (tx.size() > 3000) break;
		}
		while (!tx.empty() && tx.back() == ' ') tx.pop_back();
		if (!tx.empty()) notes[l.target] = tx;
	}
	if (toc.empty())
		for (size_t c = 0; c < chapters.size(); c++)
			if (!chapters[c].title.empty()) toc.push_back({chapters[c].title, (int)c, 0, 0});
	// chapter titles from the table of contents
	for (auto& t : toc)
		if (t.chapter >= 0 && t.chapter < (int)chapters.size() && chapters[t.chapter].title.empty()) chapters[t.chapter].title = t.title;
	if (title.empty()) title = stripExt(baseName(path));
}

bool BookDoc::load(const std::string& p, std::string& err) {
	path = p;
	std::string low = lowerAscii(p);
	bool ok = false;
	auto ends = [&](const char* e) { size_t l = strlen(e); return low.size() > l && low.compare(low.size() - l, l, e) == 0; };
	if (ends(".epub") || ends(".fb2.zip") || ends(".zip")) {
		if (!readZipIndex(p, zip, err)) return false;
		for (size_t i = 0; i < zip.size(); i++) zipIndex[zip[i].name] = i;
		if (zipIndex.count("META-INF/container.xml")) {
			epub = true;
			ok = loadEpub(err);
		} else {
			for (auto& e : zip)
				if (lowerAscii(e.name).find(".fb2") != std::string::npos) {
					std::vector<uint8_t> v;
					if (!readZipEntry(p, e, v, err)) return false;
					ok = loadFb2(std::string(v.begin(), v.end()), err);
					break;
				}
			if (!ok && err.empty()) err = tr("В архиве нет книги FB2");
		}
	} else {
		std::vector<uint8_t> v;
		if (!readAll(p, v)) {
			err = tr("Не удалось прочитать файл: ") + baseName(p);
			return false;
		}
		std::string data(v.begin(), v.end());
		if (ends(".fb2")) ok = loadFb2(data, err);
		else ok = loadTxt(data);
	}
	if (!ok) {
		if (err.empty()) err = tr("В книге не найден текст");
		return false;
	}
	finish();
	if (chapters.empty()) {
		err = tr("В книге не найден текст");
		return false;
	}
	return true;
}

bool BookDoc::image(const std::string& ref, std::vector<uint8_t>& out) const {
	if (epub) {
		auto it = zipIndex.find(ref);
		if (it == zipIndex.end()) return false;
		std::string err;
		return readZipEntry(path, zip[it->second], out, err);
	}
	auto it = binaries.find(ref);
	if (it == binaries.end()) return false;
	std::string b = base64(it->second);
	out.assign(b.begin(), b.end());
	return !out.empty();
}

double BookDoc::chapterStart(int c) const {
	if (totalChars <= 0) return 0;
	long s = 0;
	for (int i = 0; i < c && i < (int)chapters.size(); i++) s += chapters[i].chars;
	return (double)s / totalChars;
}

bool loadBookMeta(const std::string& path, BookMeta& out, bool wantCover) {
	// a full load is simple and fast enough for one book at a time on the worker
	BookDoc d;
	std::string low = lowerAscii(path), err;
	if (low.size() > 4 && low.compare(low.size() - 4, 4, ".txt") == 0) {
		out.title = stripExt(baseName(path));
		return true;
	}
	if (!d.load(path, err)) return false;
	out.title = d.title;
	out.author = d.author;
	out.series = d.series;
	out.seriesNo = d.seriesNo;
	if (wantCover && !d.coverRef.empty()) d.image(d.coverRef, out.cover);
	return true;
}

std::string blockText(const Block& b) {
	std::string t;
	for (auto& r : b.runs) t += r.text;
	return t;
}
