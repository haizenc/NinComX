#pragma once
#include <string>
#include <vector>

/**
 * Hyphenation by Liang's algorithm with the TeX patterns for Russian and English.
 * Returns the positions (in code points) before which the word may be broken.
 */
std::vector<int> hyphenPoints(const std::u32string& word);
