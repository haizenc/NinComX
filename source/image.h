#pragma once
#include <cstdint>
#include <string>
#include <vector>

/** A decoded picture, RGBA, 8 bits per channel. */
struct Img {
	int w = 0, h = 0;
	std::vector<uint8_t> px;
	bool empty() const { return w == 0 || h == 0; }
};

struct IRect {
	int x = 0, y = 0, w = 0, h = 0;
	bool operator==(const IRect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
	bool operator!=(const IRect& o) const { return !(*this == o); }
};

bool decodeImage(const uint8_t* data, size_t n, Img& out, std::string& err);
/**
 * Scales the part r of src to exactly tw×th by area averaging: every output pixel is the
 * exact mean of the source pixels it covers. Fine dot patterns (screentones) turn into
 * even grey instead of moire. Meant for shrinking; when tw/th is larger than r it copies.
 */
void resampleArea(const Img& src, IRect r, int tw, int th, Img& out);
/** Content box of a page without uniform white or black margins; false if nothing to trim. */
bool findContent(const Img& src, IRect& out);
/** Crops to the aspect ratio of tw×th (centred) and scales down. */
void coverFit(const Img& src, int tw, int th, Img& out);
bool encodeJpeg(const Img& img, int quality, std::vector<uint8_t>& out);

/** Picture settings applied after scaling (brightness and contrast -1..1, sharpen 0 / 1 / 2). */
struct ImgFx {
	float bright = 0, contrast = 0;
	int sharpen = 0;
	bool none() const { return bright == 0 && contrast == 0 && sharpen == 0; }
};
void applyFx(Img& im, const ImgFx& fx);
/** The colour that stands out in a picture (0xRRGGBB), for spines and lines. */
uint32_t toneColor(const Img& im);
/** Average colour of the left and right edges of a picture (for the background around it). */
uint32_t edgeColor(const Img& im);

/** Panels of a comic page in reading order (full-picture coordinates); empty when the page is not cut into panels. */
std::vector<IRect> findPanels(const Img& im, bool rtl);
