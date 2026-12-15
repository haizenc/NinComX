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
