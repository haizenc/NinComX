#include "hyph.h"
#include "util.h"
#include <mutex>
#include <unordered_map>

#include "hyph/patterns.inc"

namespace {
struct Patterns {
	std::unordered_map<std::u32string, std::vector<uint8_t>> map;
	size_t maxLen = 0;
	int left = 2, right = 2;
	void load(const char* text) {
		std::string s(text);
		size_t i = 0;
		while (i < s.size()) {
			while (i < s.size() && s[i] == ' ') i++;
			size_t j = s.find(' ', i);
			if (j == std::string::npos) j = s.size();
			if (j > i) add(s.substr(i, j - i));
			i = j + 1;
		}
	}
	void add(const std::string& p) {
		std::u32string letters;
		std::vector<uint8_t> digits(1, 0);
		size_t i = 0;
		while (i < p.size()) {
			uint32_t cp = nextCodepoint(p, i);
			if (cp >= '0' && cp <= '9') digits.back() = (uint8_t)(cp - '0');
			else {
				letters += (char32_t)cp;
				digits.push_back(0);
			}
		}
		maxLen = std::max(maxLen, letters.size());
		map[letters] = digits;
	}
};

Patterns ru, en;
std::once_flag once;

char32_t lower(char32_t c) {
	if (c >= 'A' && c <= 'Z') return c + 32;
	if (c >= 0x410 && c <= 0x42F) return c + 32;
	if (c == 0x401) return 0x451;
	return c;
}
} // namespace

std::vector<int> hyphenPoints(const std::u32string& w) {
	std::call_once(once, [] {
		ru.load(HYPH_RU);
		en.load(HYPH_EN);
		en.right = 3;
	});
	std::vector<int> out;
	if (w.size() < 5) return out;
	bool cyr = false;
	for (char32_t c : w) {
		bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x4FF);
		if (!letter) return out; // only plain words
		if (c >= 0x400) cyr = true;
	}
	Patterns& P = cyr ? ru : en;
	std::u32string s = U".";
	for (char32_t c : w) s += lower(c);
	s += U".";
	std::vector<uint8_t> v(s.size() + 1, 0);
	for (size_t i = 0; i < s.size(); i++)
		for (size_t l = 1; l <= P.maxLen && i + l <= s.size(); l++) {
			auto it = P.map.find(s.substr(i, l));
			if (it == P.map.end()) continue;
			for (size_t k = 0; k < it->second.size(); k++) v[i + k] = std::max(v[i + k], it->second[k]);
		}
	// v[i+1] is the value before letter i of the word
	for (int i = P.left; i <= (int)w.size() - P.right; i++)
		if (v[i + 1] % 2) out.push_back(i);
	return out;
}
