#include "typeset.h"
#include "bookfont.h"
#include "hyph.h"
#include "util.h"
#include <algorithm>
#include <cmath>

namespace {
struct Seg {
	std::string text;
	uint8_t style = 0;
	int link = -1;
};
struct Word {
	std::vector<Seg> segs;
	bool space = false;   // followed by a space
	bool newline = false; // a forced line break after it
	bool hyphen = false;  // ends with an inserted hyphen
	int offset = 0;       // byte offset of the word in the block
};

struct Ctx {
	const TypeSettings& ts;
	int bodyPx;
	int family;
	int pxFor(uint8_t style, int base) const { return (style & (ST_SUP | ST_SMALL)) ? std::max(8, (int)std::lround(base * 0.68f)) : base; }
	float segW(const Seg& s, int base) const { return BF.width(BookFonts::face(family, s.style), s.text, pxFor(s.style, base)); }
	float wordW(const Word& w, int base) const {
		float x = 0;
		for (auto& s : w.segs) x += segW(s, base);
		return x;
	}
};

std::vector<Word> splitWords(const Block& b) {
	std::vector<Word> words;
	Word cur;
	int off = 0;
	bool started = false;
	auto endWord = [&](bool space, bool nl) {
		if (!cur.segs.empty() || nl) {
			cur.space = space;
			cur.newline = nl;
			words.push_back(cur);
		} else if (space && !words.empty())
			words.back().space = true;
		cur = Word();
		started = false;
	};
	for (auto& r : b.runs) {
		size_t i = 0;
		while (i < r.text.size()) {
			size_t st = i;
			uint32_t cp = nextCodepoint(r.text, i);
			if (cp == '\n') {
				endWord(false, true);
				off += (int)(i - st);
				continue;
			}
			if (cp == ' ' || cp == '\t') {
				endWord(true, false);
				off += (int)(i - st);
				continue;
			}
			if (cp == 0xAD) {
				off += (int)(i - st);
				continue;
			}
			if (!started) {
				cur.offset = off;
				started = true;
			}
			if (cur.segs.empty() || cur.segs.back().style != r.style || cur.segs.back().link != r.link) cur.segs.push_back({"", r.style, r.link});
			cur.segs.back().text.append(r.text, st, i - st);
			off += (int)(i - st);
			// a dash ends a word that may break after it ("кто-то", "слово—слово")
			if ((cp == 0x2014 || cp == 0x2013) && i < r.text.size() && r.text[i] != ' ') endWord(false, false);
		}
	}
	endWord(false, false);
	return words;
}

/** Splits a word so that the first part plus a hyphen is at most maxW wide. */
bool splitWord(const Ctx& c, const Word& w, float maxW, int base, Word& first, Word& rest) {
	std::string all;
	for (auto& s : w.segs) all += s.text;
	std::u32string u;
	std::vector<size_t> bytePos;
	size_t i = 0;
	while (i < all.size()) {
		bytePos.push_back(i);
		u += (char32_t)nextCodepoint(all, i);
	}
	bytePos.push_back(all.size());
	// candidate points: after hyphens inside the word, then the hyphenation patterns on the letters
	std::vector<int> pts;
	for (size_t k = 1; k + 1 < u.size(); k++)
		if (u[k - 1] == '-') pts.push_back((int)k);
	if (c.ts.hyphen) {
		size_t a = 0;
		while (a < u.size()) {
			while (a < u.size() && !((u[a] >= 'a' && u[a] <= 'z') || (u[a] >= 'A' && u[a] <= 'Z') || (u[a] >= 0x400 && u[a] <= 0x4FF))) a++;
			size_t e = a;
			while (e < u.size() && ((u[e] >= 'a' && u[e] <= 'z') || (u[e] >= 'A' && u[e] <= 'Z') || (u[e] >= 0x400 && u[e] <= 0x4FF))) e++;
			if (e > a)
				for (int p : hyphenPoints(u.substr(a, e - a))) pts.push_back((int)a + p);
			a = e + 1;
		}
	}
	std::sort(pts.begin(), pts.end());
	for (int k = (int)pts.size() - 1; k >= 0; k--) {
		size_t cut = bytePos[pts[k]];
		// build the two halves keeping the styles
		first = Word();
		rest = Word();
		size_t pos = 0;
		for (auto& s : w.segs) {
			size_t a = pos, e = pos + s.text.size();
			if (e <= cut) first.segs.push_back(s);
			else if (a >= cut) rest.segs.push_back(s);
			else {
				first.segs.push_back({s.text.substr(0, cut - a), s.style, s.link});
				rest.segs.push_back({s.text.substr(cut - a), s.style, s.link});
			}
			pos = e;
		}
		bool dash = u[pts[k] - 1] == '-';
		if (!dash) first.segs.back().text += "-";
		if (c.wordW(first, base) <= maxW) {
			first.offset = w.offset;
			first.hyphen = !dash;
			rest.offset = w.offset + (int)cut;
			rest.space = w.space;
			rest.newline = w.newline;
			return true;
		}
	}
	return false;
}

struct Line {
	std::vector<Word> words;
	float width = 0; // without justification
	int spaces = 0;
	bool last = false; // last line of the paragraph or before a forced break
	int offset = 0;
	float indent = 0;
};

std::vector<Line> breakLines(const Ctx& c, const Block& b, int base, float lineW, float indent) {
	std::vector<Word> words = splitWords(b);
	std::vector<Line> lines;
	Line cur;
	cur.indent = indent;
	float spaceW = BF.advance(BookFonts::face(c.family, 0), ' ', base);
	auto finish = [&](bool last) {
		cur.last = last;
		lines.push_back(cur);
		cur = Line();
	};
	size_t i = 0;
	std::vector<Word> queue(words.rbegin(), words.rend());
	while (!queue.empty()) {
		Word w = queue.back();
		queue.pop_back();
		float ww = c.wordW(w, base);
		float avail = lineW - cur.indent;
		// pieces glued without a space ("слово—" + "слово") need no gap
		float gap = (cur.words.empty() || !cur.words.back().space) ? 0 : spaceW;
		if (cur.words.empty()) cur.offset = w.offset;
		if (cur.width + gap + ww <= avail) {
			if (gap > 0) cur.spaces++;
			cur.width += gap + ww;
			cur.words.push_back(w);
			if (w.newline) finish(true);
			continue;
		}
		float room = avail - cur.width - (cur.words.empty() ? 0 : (cur.words.back().space ? spaceW : 0));
		Word a, r;
		if (room > spaceW * 2 && splitWord(c, w, room, base, a, r)) {
			if (!cur.words.empty() && cur.words.back().space) cur.spaces++;
			cur.width += (cur.words.empty() ? 0 : (cur.words.back().space ? spaceW : 0)) + c.wordW(a, base);
			cur.words.push_back(a);
			queue.push_back(r);
			finish(false);
			continue;
		}
		if (cur.words.empty()) {
			// a single word wider than the line: cut it by characters
			Word part;
			part.offset = w.offset;
			Word left = w;
			left.segs.clear();
			float x = 0;
			bool cut = false;
			for (auto& s : w.segs) {
				if (cut) {
					left.segs.push_back(s);
					continue;
				}
				size_t k = 0;
				std::string take;
				while (k < s.text.size()) {
					size_t st = k;
					uint32_t cp = nextCodepoint(s.text, k);
					float a2 = BF.advance(BookFonts::face(c.family, s.style), cp, c.pxFor(s.style, base));
					if (x + a2 > avail && x > 0) {
						left.segs.push_back({s.text.substr(st), s.style, s.link});
						cut = true;
						break;
					}
					x += a2;
					take.append(s.text, st, k - st);
				}
				if (!take.empty()) part.segs.push_back({take, s.style, s.link});
			}
			cur.words.push_back(part);
			cur.width = x;
			if (!left.segs.empty()) queue.push_back(left);
			finish(left.segs.empty() && w.newline);
			continue;
		}
		finish(false);
		queue.push_back(w);
	}
	(void)i;
	if (!cur.words.empty()) finish(true);
	if (!lines.empty()) lines.back().last = true;
	return lines;
}
} // namespace

std::vector<Page> paginate(const BookDoc& doc, int chapter, const TypeSettings& ts) {
	std::vector<Page> pages;
	pages.push_back(Page());
	if (chapter < 0 || chapter >= (int)doc.chapters.size()) return pages;
	const Chapter& ch = doc.chapters[chapter];
	Ctx c{ts, ts.px, ts.family};
	float contentW = (float)(ts.W - ts.mx * 2);
	float top = (float)ts.my, bottom = (float)(ts.H - ts.my);
	float y = top;
	int bodyLine = (int)std::lround(ts.px * ts.line);
	auto newPage = [&](int block, int offset) {
		if (pages.back().frags.empty()) {
			pages.back().block = block;
			pages.back().offset = offset;
			y = top;
			return;
		}
		Page p;
		p.block = block;
		p.offset = offset;
		pages.push_back(p);
		y = top;
	};
	for (int bi = 0; bi < (int)ch.blocks.size(); bi++) {
		const Block& b = ch.blocks[bi];
		bool atTop = pages.back().frags.empty();
		if (b.kind == Block::Gap) {
			if (!atTop) {
				y += bodyLine;
				if (y > bottom) newPage(bi + 1, 0);
			}
			continue;
		}
		if (b.kind == Block::Rule) {
			if (y + bodyLine > bottom) newPage(bi, 0);
			Frag f;
			f.kind = Frag::Rule;
			f.x = ts.W / 2.f - contentW * 0.15f;
			f.w = contentW * 0.3f;
			f.y = y + bodyLine / 2.f;
			f.h = 1.5f;
			f.block = bi;
			pages.back().frags.push_back(f);
			y += bodyLine;
			continue;
		}
		if (b.kind == Block::Image) {
			float maxH = bottom - top;
			float sc = std::min({contentW / b.iw, maxH / b.ih, 2.0f});
			float w = b.iw * sc, h = b.ih * sc;
			if (y + h > bottom && !atTop) newPage(bi, 0);
			Frag f;
			f.kind = Frag::Image;
			f.x = ts.W / 2.f - w / 2;
			f.y = y;
			f.w = w;
			f.h = h;
			f.block = bi;
			pages.back().frags.push_back(f);
			y += h + bodyLine * 0.5f;
			continue;
		}
		// text
		int base = (int)std::lround(ts.px * b.size);
		int lineH = (int)std::lround(base * ts.line);
		float margin = b.margin * ts.px;
		float lineW = contentW - margin * 2;
		bool heading = b.kind == Block::Heading;
		float indent = (!heading && b.indent && ts.indent && (b.align == 0 || b.align == 1)) ? ts.px * 1.5f : 0;
		Ctx bc = c;
		std::vector<Line> lines = breakLines(bc, b, base, lineW, indent);
		if (lines.empty()) continue;
		float before = atTop ? 0 : b.before * bodyLine;
		if (heading) {
			// keep a heading together with at least two lines of what follows
			float need = before + lines.size() * lineH + bodyLine * 2;
			if (y + need > bottom && !atTop) {
				newPage(bi, 0);
				before = 0;
			}
		}
		y += before;
		float asc, desc;
		BF.vmetrics(BookFonts::face(ts.family, 0), base, asc, desc);
		for (size_t li = 0; li < lines.size(); li++) {
			Line& L = lines[li];
			if (y + lineH > bottom + 0.5f) newPage(bi, L.offset);
			float baseY = y + (lineH - (asc - desc)) / 2 + asc;
			float avail = lineW - L.indent;
			float x0 = ts.mx + margin + L.indent;
			float extra = 0;
			uint8_t align = b.align;
			if (!ts.justify && align == 0) align = 1;
			if (align == 2) x0 += (avail - L.width) / 2;
			else if (align == 3) x0 += avail - L.width;
			else if (align == 0 && !L.last && L.spaces > 0) extra = (avail - L.width) / L.spaces;
			float spaceW = BF.advance(BookFonts::face(ts.family, 0), ' ', base);
			float x = x0;
			for (size_t wi = 0; wi < L.words.size(); wi++) {
				const Word& w = L.words[wi];
				int segOff = w.offset;
				for (auto& s : w.segs) {
					Frag f;
					f.kind = Frag::Text;
					f.text = s.text;
					f.face = (uint8_t)BookFonts::face(ts.family, s.style);
					f.px = (uint8_t)bc.pxFor(s.style, base);
					f.x = x;
					f.y = baseY - ((s.style & ST_SUP) ? base * 0.33f : 0);
					f.w = BF.width(f.face, s.text, f.px);
					f.h = (float)lineH;
					f.link = s.link;
					f.dim = s.link >= 0;
					f.block = bi;
					f.off = segOff;
					segOff += (int)s.text.size();
					// merge with the previous piece when nothing differs (fewer draw calls)
					Frag* prev = pages.back().frags.empty() ? nullptr : &pages.back().frags.back();
					if (prev && prev->kind == Frag::Text && prev->face == f.face && prev->px == f.px && prev->link == f.link && std::fabs(prev->y - f.y) < 0.1f &&
					    std::fabs(prev->x + prev->w - f.x) < 0.01f) {
						prev->text += f.text;
						prev->w += f.w;
					} else pages.back().frags.push_back(f);
					x += f.w;
				}
				if (w.space && wi + 1 < L.words.size()) {
					float sw = spaceW + extra;
					Frag* prev = &pages.back().frags.back();
					if (extra < 0.01f && prev->kind == Frag::Text) {
						prev->text += " ";
						prev->w += sw;
					}
					x += sw;
				}
			}
			y += lineH;
		}
		if (!heading) y += ts.paraGap * bodyLine;
		else y += bodyLine * 0.4f;
	}
	return pages;
}

int pageAt(const std::vector<Page>& pages, int block, int offset) {
	int best = 0;
	for (int i = 0; i < (int)pages.size(); i++) {
		const Page& p = pages[i];
		if (p.block < block || (p.block == block && p.offset <= offset)) best = i;
		else break;
	}
	return best;
}
