#include "covers.h"
#include "views.h"
#include <cstdio>
#include "app.h"
#include "image.h"
#include "platform.h"
#include "util.h"
#include "worker.h"
#include <map>

namespace {
constexpr int TW = 240, TH = 336;

struct Entry {
	enum State { Loading, Ready, Failed } state = Loading;
	std::shared_ptr<Img> img;
	SDL_Texture* tex = nullptr;
	int tw = 0, th = 0;
};
std::map<std::string, Entry> covers;

std::string cacheFile(const std::string& seriesPath) { return std::string(DATA) + "/thumbs/" + jsHash(seriesPath) + ".jpg"; }
} // namespace

void dropCover(const std::string& seriesPath) {
	auto it = covers.find(seriesPath);
	if (it != covers.end()) {
		if (it->second.tex) SDL_DestroyTexture(it->second.tex);
		covers.erase(it);
	}
	remove(sdPath(cacheFile(seriesPath)).c_str());
}

SDL_Texture* coverTexture(Series& s, int w, int h) {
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
			W.toMain([path, img, probe] {
				auto it = covers.find(path);
				if (it == covers.end()) return;
				it->second.img = img;
				it->second.state = img ? Entry::Ready : Entry::Failed;
				coverProbed(path, probe);
				app::invalidate();
			});
		});
		return nullptr;
	}
	Entry& e = it->second;
	if (e.state != Entry::Ready) return nullptr;
	if (!e.tex || e.tw != w || e.th != h) {
		if (e.tex) SDL_DestroyTexture(e.tex);
		Img fitted;
		coverFit(*e.img, w, h, fitted);
		e.tex = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, fitted.w, fitted.h);
		if (e.tex) SDL_UpdateTexture(e.tex, nullptr, fitted.px.data(), fitted.w * 4);
		e.tw = w;
		e.th = h;
	}
	return e.tex;
}
