#include "i18n.h"
#include "image.h"
#include <SDL.h>
#include <SDL_image.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_ASSERT(x)
#include "stb_image_write.h"

bool decodeImage(const uint8_t* data, size_t n, Img& out, std::string& err) {
	SDL_RWops* rw = SDL_RWFromConstMem(data, (int)n);
	SDL_Surface* s = rw ? IMG_Load_RW(rw, 1) : nullptr;
	if (!s) {
		err = std::string(tr("Не удалось открыть картинку: ")) + IMG_GetError();
		return false;
	}
	SDL_Surface* c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
	SDL_FreeSurface(s);
	if (!c) {
		err = tr("Не хватает памяти для картинки");
		return false;
	}
	out.w = c->w;
	out.h = c->h;
	out.px.resize((size_t)c->w * c->h * 4);
	SDL_LockSurface(c);
	for (int y = 0; y < c->h; y++) memcpy(&out.px[(size_t)y * c->w * 4], (uint8_t*)c->pixels + (size_t)y * c->pitch, (size_t)c->w * 4);
	SDL_UnlockSurface(c);
	SDL_FreeSurface(c);
	return true;
}

// Contribution of source pixels to one output pixel (fixed point, weights sum to 65536).
struct Span {
	int first, count, woff;
};

static void buildSpans(int srcLen, int dstLen, std::vector<Span>& spans, std::vector<uint32_t>& weights) {
	spans.resize(dstLen);
	weights.clear();
	double scale = (double)srcLen / dstLen;
	for (int o = 0; o < dstLen; o++) {
		double a = o * scale, b = (o + 1) * scale;
		int i0 = (int)std::floor(a), i1 = std::min(srcLen, (int)std::ceil(b));
		if (i1 <= i0) i1 = std::min(srcLen, i0 + 1);
		Span sp{i0, i1 - i0, (int)weights.size()};
		uint32_t sum = 0, best = 0;
		int bestK = 0;
		for (int i = i0; i < i1; i++) {
			double ov = std::min(b, (double)i + 1) - std::max(a, (double)i);
			uint32_t w = (uint32_t)std::lround(std::max(0.0, ov) / scale * 65536.0);
			weights.push_back(w);
			sum += w;
			if (w > best) best = w, bestK = i - i0;
		}
		weights[sp.woff + bestK] += 65536 - sum; // make the weights sum to exactly 1
		spans[o] = sp;
	}
}

void resampleArea(const Img& src, IRect r, int tw, int th, Img& out) {
	r.x = std::max(0, r.x);
	r.y = std::max(0, r.y);
	r.w = std::min(r.w, src.w - r.x);
	r.h = std::min(r.h, src.h - r.y);
	tw = std::max(1, std::min(tw, r.w));
	th = std::max(1, std::min(th, r.h));
	out.w = tw;
	out.h = th;
	out.px.assign((size_t)tw * th * 4, 0);
	std::vector<Span> hs, vs;
	std::vector<uint32_t> hw, vw;
	buildSpans(r.w, tw, hs, hw);
	buildSpans(r.h, th, vs, vw);
	// horizontal pass: r.h rows of tw pixels
	std::vector<uint8_t> tmp((size_t)tw * r.h * 4);
	for (int y = 0; y < r.h; y++) {
		const uint8_t* row = &src.px[((size_t)(r.y + y) * src.w + r.x) * 4];
		uint8_t* dst = &tmp[(size_t)y * tw * 4];
		for (int o = 0; o < tw; o++) {
			const Span& sp = hs[o];
			uint32_t a0 = 0, a1 = 0, a2 = 0, a3 = 0;
			const uint8_t* p = row + (size_t)sp.first * 4;
			const uint32_t* w = &hw[sp.woff];
			for (int k = 0; k < sp.count; k++, p += 4) {
				a0 += p[0] * w[k];
				a1 += p[1] * w[k];
				a2 += p[2] * w[k];
				a3 += p[3] * w[k];
			}
			dst[o * 4 + 0] = (uint8_t)((a0 + 32768) >> 16);
			dst[o * 4 + 1] = (uint8_t)((a1 + 32768) >> 16);
			dst[o * 4 + 2] = (uint8_t)((a2 + 32768) >> 16);
			dst[o * 4 + 3] = (uint8_t)((a3 + 32768) >> 16);
		}
	}
	// vertical pass
	std::vector<uint32_t> acc((size_t)tw * 4);
	for (int o = 0; o < th; o++) {
		const Span& sp = vs[o];
		std::fill(acc.begin(), acc.end(), 0);
		for (int k = 0; k < sp.count; k++) {
			uint32_t w = vw[sp.woff + k];
			const uint8_t* row = &tmp[(size_t)(sp.first + k) * tw * 4];
			for (size_t i = 0; i < acc.size(); i++) acc[i] += row[i] * w;
		}
		uint8_t* dst = &out.px[(size_t)o * tw * 4];
		for (size_t i = 0; i < acc.size(); i++) dst[i] = (uint8_t)((acc[i] + 32768) >> 16);
	}
}

bool findContent(const Img& src, IRect& out) {
	const int W = 160;
	int H = std::max(8, (int)std::lround((double)src.h / src.w * W));
	if (H > 1200 || src.w < W) return false;
	Img small;
	resampleArea(src, {0, 0, src.w, src.h}, W, H, small);
	H = small.h;
	auto lum = [&](int x, int y) {
		const uint8_t* p = &small.px[((size_t)y * small.w + x) * 4];
		return (p[0] * 3 + p[1] * 6 + p[2]) / 10.0;
	};
	double c[4] = {lum(1, 1), lum(W - 2, 1), lum(1, H - 2), lum(W - 2, H - 2)};
	std::sort(c, c + 4);
	double bg = (c[1] + c[2]) / 2;
	if (bg > 60 && bg < 195) return false; // not a clean margin
	auto isBg = [&](double v) { return std::fabs(v - bg) < 28; };
	auto rowBusy = [&](int y) {
		int n = 0;
		for (int x = 0; x < W; x++) n += !isBg(lum(x, y));
		return n > W * 0.02;
	};
	auto colBusy = [&](int x) {
		int n = 0;
		for (int y = 0; y < H; y++) n += !isBg(lum(x, y));
		return n > H * 0.02;
	};
	int top = 0, bottom = H - 1, left = 0, right = W - 1;
	while (top < bottom && !rowBusy(top)) top++;
	while (bottom > top && !rowBusy(bottom)) bottom--;
	while (left < right && !colBusy(left)) left++;
	while (right > left && !colBusy(right)) right--;
	top = std::max(0, top - 1);
	left = std::max(0, left - 1);
	bottom = std::min(H - 1, bottom + 1);
	right = std::min(W - 1, right + 1);
	double cw = (right - left + 1) / (double)W, ch = (bottom - top + 1) / (double)H;
	if (cw < 0.6 || ch < 0.6) return false;    // suspicious: mostly empty page
	if (cw > 0.985 && ch > 0.985) return false; // nothing to trim
	out.x = (int)std::lround((double)left / W * src.w);
	out.y = (int)std::lround((double)top / H * src.h);
	out.w = std::min(src.w - out.x, (int)std::lround(cw * src.w));
	out.h = std::min(src.h - out.y, (int)std::lround(ch * src.h));
	return true;
}

void coverFit(const Img& src, int tw, int th, Img& out) {
	double sc = std::max((double)tw / src.w, (double)th / src.h);
	int cw = std::min(src.w, (int)std::lround(tw / sc)), ch = std::min(src.h, (int)std::lround(th / sc));
	IRect r{(src.w - cw) / 2, (src.h - ch) / 2, cw, ch};
	if (cw >= tw && ch >= th) resampleArea(src, r, tw, th, out);
	else {
		// tiny source: copy the crop and stretch by repeating pixels
		out.w = tw;
		out.h = th;
		out.px.resize((size_t)tw * th * 4);
		for (int y = 0; y < th; y++)
			for (int x = 0; x < tw; x++) {
				int sx = r.x + x * cw / tw, sy = r.y + y * ch / th;
				memcpy(&out.px[((size_t)y * tw + x) * 4], &src.px[((size_t)sy * src.w + sx) * 4], 4);
			}
	}
}

bool encodeJpeg(const Img& img, int quality, std::vector<uint8_t>& out) {
	out.clear();
	auto sink = [](void* ctx, void* data, int size) {
		auto* v = static_cast<std::vector<uint8_t>*>(ctx);
		v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
	};
	return stbi_write_jpg_to_func(sink, &out, img.w, img.h, 4, img.px.data(), quality) != 0;
}

void applyFx(Img& im, const ImgFx& fx) {
	if (fx.none() || im.empty()) return;
	if (fx.sharpen) {
		// unsharp mask with a 3x3 box blur: out = px + k * (px - blur)
		int k = fx.sharpen == 1 ? 96 : 192; // /256
		int w = im.w, h = im.h;
		std::vector<uint8_t> src = im.px;
		for (int y = 1; y < h - 1; y++) {
			const uint8_t* r0 = &src[(size_t)(y - 1) * w * 4];
			const uint8_t* r1 = &src[(size_t)y * w * 4];
			const uint8_t* r2 = &src[(size_t)(y + 1) * w * 4];
			uint8_t* o = &im.px[(size_t)y * w * 4];
			for (int x = 1; x < w - 1; x++)
				for (int c = 0; c < 3; c++) {
					int i = x * 4 + c;
					int sum = r0[i - 4] + r0[i] + r0[i + 4] + r1[i - 4] + r1[i] + r1[i + 4] + r2[i - 4] + r2[i] + r2[i + 4];
					int v = r1[i] + ((r1[i] * 9 - sum) * k) / (9 * 256);
					o[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
				}
		}
	}
	if (fx.bright != 0 || fx.contrast != 0) {
		uint8_t lut[256];
		float c = fx.contrast >= 0 ? 1 + fx.contrast * 1.5f : 1 + fx.contrast * 0.7f;
		for (int v = 0; v < 256; v++) {
			float f = (v - 128) * c + 128 + fx.bright * 110;
			lut[v] = (uint8_t)(f < 0 ? 0 : f > 255 ? 255 : f + 0.5f);
		}
		for (size_t i = 0; i < im.px.size(); i += 4) {
			im.px[i] = lut[im.px[i]];
			im.px[i + 1] = lut[im.px[i + 1]];
			im.px[i + 2] = lut[im.px[i + 2]];
		}
	}
}

uint32_t edgeColor(const Img& im) {
	if (im.empty()) return 0;
	uint64_t r = 0, g = 0, b = 0, n = 0;
	int cols = std::max(1, std::min(3, im.w / 20));
	for (int y = 0; y < im.h; y += 2)
		for (int side = 0; side < 2; side++)
			for (int k = 0; k < cols; k++) {
				int x = side ? im.w - 1 - k : k;
				const uint8_t* p = &im.px[((size_t)y * im.w + x) * 4];
				r += p[0], g += p[1], b += p[2], n++;
			}
	if (!n) return 0;
	return (uint32_t)(r / n) << 16 | (uint32_t)(g / n) << 8 | (uint32_t)(b / n);
}

// ---------- panels ----------

namespace {
struct PanelFinder {
	int w = 0, h = 0;
	std::vector<uint32_t> sum; // integral image of "ink" pixels, (w+1) x (h+1)
	bool rtl = false;
	int minGapX = 2, minGapY = 2;
	std::vector<IRect> out;

	int ink(int x0, int y0, int x1, int y1) const { // [x0,x1) x [y0,y1)
		auto at = [&](int x, int y) { return sum[(size_t)y * (w + 1) + x]; };
		return (int)(at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0));
	}
	bool emptyRow(const IRect& r, int y) const { return ink(r.x, y, r.x + r.w, y + 1) <= std::max(1, r.w / 120); }
	bool emptyCol(const IRect& r, int x) const { return ink(x, r.y, x + 1, r.y + r.h) <= std::max(1, r.h / 120); }

	IRect trim(IRect r) const {
		while (r.h > 0 && emptyRow(r, r.y)) r.y++, r.h--;
		while (r.h > 0 && emptyRow(r, r.y + r.h - 1)) r.h--;
		while (r.w > 0 && emptyCol(r, r.x)) r.x++, r.w--;
		while (r.w > 0 && emptyCol(r, r.x + r.w - 1)) r.w--;
		return r;
	}

	void cut(IRect r, int depth) {
		r = trim(r);
		if (r.w < 8 || r.h < 8) return;
		if (depth > 8) return out.push_back(r);
		// rows across the whole part with no ink: horizontal gutters
		std::vector<IRect> parts;
		int start = r.y, y = r.y;
		while (y < r.y + r.h) {
			if (emptyRow(r, y)) {
				int g = y;
				while (g < r.y + r.h && emptyRow(r, g)) g++;
				if (g - y >= minGapY) {
					if (y > start) parts.push_back({r.x, start, r.w, y - start});
					start = g;
				}
				y = g;
			} else
				y++;
		}
		if (!parts.empty()) {
			if (r.y + r.h > start) parts.push_back({r.x, start, r.w, r.y + r.h - start});
			for (auto& p : parts) cut(p, depth + 1);
			return;
		}
		int sx = r.x, x = r.x;
		while (x < r.x + r.w) {
			if (emptyCol(r, x)) {
				int g = x;
				while (g < r.x + r.w && emptyCol(r, g)) g++;
				if (g - x >= minGapX) {
					if (x > sx) parts.push_back({sx, r.y, x - sx, r.h});
					sx = g;
				}
				x = g;
			} else
				x++;
		}
		if (!parts.empty()) {
			if (r.x + r.w > sx) parts.push_back({sx, r.y, r.x + r.w - sx, r.h});
			if (rtl) std::reverse(parts.begin(), parts.end());
			for (auto& p : parts) cut(p, depth + 1);
			return;
		}
		out.push_back(r);
	}
};
} // namespace

std::vector<IRect> findPanels(const Img& im, bool rtl) {
	if (im.empty()) return {};
	PanelFinder f;
	f.rtl = rtl;
	float k = std::min(1.f, 700.f / std::max(im.w, im.h));
	f.w = std::max(1, (int)(im.w * k));
	f.h = std::max(1, (int)(im.h * k));
	std::vector<uint8_t> g((size_t)f.w * f.h);
	for (int y = 0; y < f.h; y++)
		for (int x = 0; x < f.w; x++) {
			int sx = std::min(im.w - 1, (int)((x + 0.5f) / k)), sy = std::min(im.h - 1, (int)((y + 0.5f) / k));
			const uint8_t* p = &im.px[((size_t)sy * im.w + sx) * 4];
			g[(size_t)y * f.w + x] = (uint8_t)((p[0] * 3 + p[1] * 6 + p[2]) / 10);
		}
	// the gutter colour: what most of the page border is
	std::vector<int> hist(256, 0);
	for (int x = 0; x < f.w; x++) hist[g[x]]++, hist[g[(size_t)(f.h - 1) * f.w + x]]++;
	for (int y = 0; y < f.h; y++) hist[g[(size_t)y * f.w]]++, hist[g[(size_t)y * f.w + f.w - 1]]++;
	int bg = (int)(std::max_element(hist.begin(), hist.end()) - hist.begin());
	f.sum.assign((size_t)(f.w + 1) * (f.h + 1), 0);
	for (int y = 0; y < f.h; y++) {
		uint32_t row = 0;
		for (int x = 0; x < f.w; x++) {
			row += std::abs((int)g[(size_t)y * f.w + x] - bg) > 40 ? 1 : 0;
			f.sum[(size_t)(y + 1) * (f.w + 1) + x + 1] = f.sum[(size_t)y * (f.w + 1) + x + 1] + row;
		}
	}
	f.minGapX = std::max(2, f.w / 150);
	f.minGapY = std::max(2, f.h / 150);
	f.cut({0, 0, f.w, f.h}, 0);
	// small bits (page numbers, stray marks) are not panels
	std::vector<IRect> res;
	double page = (double)f.w * f.h;
	for (auto& r : f.out)
		if ((double)r.w * r.h >= page * 0.015 && r.w >= f.w * 0.08 && r.h >= f.h * 0.05)
			res.push_back({(int)(r.x / k), (int)(r.y / k), std::min(im.w, (int)std::ceil(r.w / k)), std::min(im.h, (int)std::ceil(r.h / k))});
	if (res.size() < 2) return {};
	return res;
}

uint32_t toneColor(const Img& im) {
	if (im.empty()) return 0x808080;
	// coarse colour cells; vivid ones count more, near white and near black less
	struct Cell {
		double w = 0, r = 0, g = 0, b = 0;
	};
	std::vector<Cell> cells(8 * 8 * 8);
	int step = std::max(1, im.w * im.h / 20000);
	for (size_t i = 0; i + 3 < im.px.size(); i += (size_t)step * 4) {
		int r = im.px[i], g = im.px[i + 1], b = im.px[i + 2];
		int mx = std::max({r, g, b}), mn = std::min({r, g, b});
		double sat = mx ? (mx - mn) / (double)mx : 0, w = 0.15 + sat;
		if (mx < 40) w *= 0.35;
		if (mn > 225) w *= 0.35;
		Cell& c = cells[(size_t)(r >> 5) * 64 + (g >> 5) * 8 + (b >> 5)];
		c.w += w;
		c.r += w * r;
		c.g += w * g;
		c.b += w * b;
	}
	const Cell* best = &cells[0];
	for (auto& c : cells)
		if (c.w > best->w) best = &c;
	if (best->w <= 0) return 0x808080;
	return (uint32_t)(best->r / best->w) << 16 | (uint32_t)(best->g / best->w) << 8 | (uint32_t)(best->b / best->w);
}
