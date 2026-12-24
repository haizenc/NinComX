#include "covers.h"
#include "views.h"
#include <cstdio>
#include "app.h"
#include "image.h"
#include "platform.h"
#include "util.h"
#include "worker.h"
#include "bookdoc.h"
#include <map>

namespace {
constexpr int TW = 240, TH = 336;

struct Entry {
	enum State { Loading, Ready, Failed } state = Loading;
	std::shared_ptr<Img> img;
	CoverTextures tex;
};
std::map<std::string, Entry> covers;

std::string cacheFile(const std::string& seriesPath) { return std::string(DATA) + "/thumbs/" + jsHash(seriesPath) + ".jpg"; }
} // namespace

SDL_Texture* CoverTextures::get(const Img& img, int w, int h, bool pixels) {
	auto key = std::make_tuple(w, h, pixels);
	auto it = t.find(key);
	if (it != t.end()) return it->second;
	if (t.size() >= 6) clear();
	constexpr int DOT = 3; // screen pixels per dot of the pixel art
	Img fitted;
	coverFit(img, pixels ? std::max(1, w / DOT) : w, pixels ? std::max(1, h / DOT) : h, fitted);
	SDL_Texture* tex = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, fitted.w, fitted.h);
	if (tex) {
		if (pixels) {
			// fewer shades, like an old console
			for (size_t i = 0; i < fitted.px.size(); i++)
				if (i % 4 != 3) fitted.px[i] = (uint8_t)std::min(255, (fitted.px[i] + 12) / 24 * 24);
		}
		SDL_UpdateTexture(tex, nullptr, fitted.px.data(), fitted.w * 4);
		SDL_SetTextureScaleMode(tex, pixels ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
	}
	t[key] = tex;
	return tex;
}

void CoverTextures::clear() {
	for (auto& [k, tex] : t)
		if (tex) SDL_DestroyTexture(tex);
	t.clear();
}

void storeTone(const std::string& path, uint32_t rgb) {
	if (!S["tones"].is_object()) S["tones"] = json::object();
	if (S["tones"].contains(path)) return;
	S["tones"][path] = rgb;
	saveState();
}

bool seriesTone(Series& s, Color& out) {
	if (S.contains("tones") && S["tones"].is_object() && S["tones"].contains(s.path) && S["tones"][s.path].is_number()) {
		uint32_t c = S["tones"][s.path].get<uint32_t>();
		out = rgba(c >> 16, (c >> 8) & 255, c & 255);
		return true;
	}
	coverTexture(s, 44, 62);
	return false;
}

// ---------- wide pictures ----------

namespace {
struct Hero {
	bool ready = false;
	SDL_Texture* tex = nullptr;
	int w = 0, h = 0;
};
std::map<std::string, Hero> heroes;
} // namespace

SDL_Texture* heroTexture(const std::string& path, bool book, bool single, int& w, int& h) {
	auto it = heroes.find(path);
	if (it == heroes.end()) {
		if (heroes.size() >= 6) {
			for (auto& [k, e] : heroes)
				if (e.tex) SDL_DestroyTexture(e.tex);
			heroes.clear();
		}
		heroes[path] = Hero();
		W.post([path, book, single] {
			auto img = std::make_shared<Img>();
			std::vector<uint8_t> bytes;
			std::string err, file = std::string(DATA) + "/thumbs/w" + jsHash(path) + ".jpg";
			bool ok = readAll(file, bytes) && !bytes.empty() && decodeImage(bytes.data(), bytes.size(), *img, err);
			if (!ok) {
				Img full;
				if (book) {
					BookMeta m;
					ok = loadBookMeta(path, m, true) && !m.cover.empty() && decodeImage(m.cover.data(), m.cover.size(), full, err);
				} else {
					Probe probe = probeSeries(path, single);
					OpenBook ob;
					ob.book = {"", probe.firstBook, probe.firstZip};
					ok = !probe.firstBook.empty() && ob.open(err) && !ob.pages.empty() && ob.read(0, bytes, err) && decodeImage(bytes.data(), bytes.size(), full, err);
				}
				if (ok) {
					// a strip a little above the middle, where faces usually are; the title at the top stays out
					constexpr int TW = 900, TH = 470;
					int cw = full.w, ch = std::min(full.h, (int)((long long)full.w * TH / TW));
					if (ch == full.h) cw = std::min(full.w, (int)((long long)full.h * TW / TH));
					IRect rc{(full.w - cw) / 2, std::min((int)(full.h * 0.22), full.h - ch), cw, ch};
					int tw = std::min(TW, cw), th = std::max(1, (int)((long long)ch * tw / cw));
					resampleArea(full, rc, tw, th, *img);
					std::vector<uint8_t> jpg;
					if (encodeJpeg(*img, 88, jpg)) writeAll(file, jpg.data(), jpg.size());
				}
			}
			if (!ok) img.reset();
			W.toMain([path, img] {
				auto it = heroes.find(path);
				if (it == heroes.end()) return;
				it->second.ready = true;
				if (img && !img->empty()) {
					SDL_Texture* t = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, img->w, img->h);
					if (t) {
						SDL_UpdateTexture(t, nullptr, img->px.data(), img->w * 4);
						SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
					}
					it->second.tex = t;
					it->second.w = img->w;
					it->second.h = img->h;
				}
				app::invalidate();
			});
		}, true);
		return nullptr;
	}
	w = it->second.w;
	h = it->second.h;
	return it->second.tex;
}

void dropCover(const std::string& seriesPath) {
	auto it = covers.find(seriesPath);
	if (it != covers.end()) {
		it->second.tex.clear();
		covers.erase(it);
	}
	remove(sdPath(cacheFile(seriesPath)).c_str());
	auto h = heroes.find(seriesPath);
	if (h != heroes.end()) {
		if (h->second.tex) SDL_DestroyTexture(h->second.tex);
		heroes.erase(h);
	}
	remove(sdPath(std::string(DATA) + "/thumbs/w" + jsHash(seriesPath) + ".jpg").c_str());
	if (S.contains("tones") && S["tones"].is_object()) S["tones"].erase(seriesPath);
}

SDL_Texture* coverTexture(Series& s, int w, int h, bool pixels) {
	auto it = covers.find(s.path);
	if (it == covers.end()) {
		covers[s.path] = Entry();
		std::string path = s.path;
		bool single = s.single;
		W.post([path, single] {
			// runs on the worker: no access to the state or to the Series object here
			Probe probe = probeSeries(path, single);
			auto img = std::make_shared<Img>();
			std::string err;
			std::vector<uint8_t> bytes;
			std::string file = cacheFile(path);
			if (readAll(file, bytes) && !bytes.empty() && decodeImage(bytes.data(), bytes.size(), *img, err)) {
			} else if (!probe.firstBook.empty()) {
				OpenBook ob;
				ob.book = {"", probe.firstBook, probe.firstZip};
				Img full;
				if (ob.open(err) && !ob.pages.empty() && ob.read(0, bytes, err) && decodeImage(bytes.data(), bytes.size(), full, err)) {
					coverFit(full, TW, TH, *img);
					std::vector<uint8_t> jpg;
					if (encodeJpeg(*img, 85, jpg)) writeAll(file, jpg.data(), jpg.size());
				} else img.reset();
			} else img.reset();
			uint32_t tone = img ? toneColor(*img) : 0;
			W.toMain([path, img, probe, tone] {
				auto it = covers.find(path);
				if (it == covers.end()) return;
				it->second.img = img;
				it->second.state = img ? Entry::Ready : Entry::Failed;
				if (img) storeTone(path, tone);
				coverProbed(path, probe);
				app::invalidate();
			});
		});
		return nullptr;
	}
	Entry& e = it->second;
	if (e.state != Entry::Ready) return nullptr;
	return e.tex.get(*e.img, w, h, pixels);
}
