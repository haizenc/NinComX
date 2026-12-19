#include "i18n.h"
#include "library.h"
#include "platform.h"
#include "util.h"
#include "views.h"
#include "worker.h"
#include <algorithm>
#include <cmath>

static constexpr int MAX_TEX = 4096;

static ImgFx currentFx() {
	ImgFx fx;
	fx.bright = (float)std::clamp(dget("bright", 0.0), -1.0, 1.0);
	fx.contrast = (float)std::clamp(dget("contrast", 0.0), -1.0, 1.0);
	fx.sharpen = std::clamp(iget("sharpen", 0), 0, 2);
	return fx;
}

static int fxKey(const ImgFx& fx) { return (int)std::lround((fx.bright + 1) * 100) * 1000 + (int)std::lround((fx.contrast + 1) * 100) * 10 + fx.sharpen; }

static bool isWide(const Img& im) { return im.w > im.h * 1.15; }

/** One half of a spread: the first one read is the right half in manga. */
static IRect halfOf(const IRect& r, int half, bool rtl) {
	int w2 = r.w / 2;
	bool right = (half == 0) == rtl;
	return right ? IRect{r.x + r.w - w2, r.y, w2, r.h} : IRect{r.x, r.y, w2, r.h};
}

static SDL_Texture* makeTexture(const Img& img) {
	SDL_Texture* t = SDL_CreateTexture(G.r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, img.w, img.h);
	if (!t) return nullptr;
	SDL_UpdateTexture(t, nullptr, img.px.data(), img.w * 4);
	SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
	return t;
}

/** Texture size for showing src at w×h: never larger than the source or the GPU limit. */
static void texSize(const IRect& src, float w, float h, int& tw, int& th) {
	tw = std::min(src.w, (int)std::lround(w));
	th = std::min(src.h, (int)std::lround(h));
	float k = std::min(1.f, std::min((float)MAX_TEX / tw, (float)MAX_TEX / th));
	tw = std::max(1, (int)(tw * k));
	th = std::max(1, (int)(th * k));
}

ReaderView::ReaderView(SeriesPtr sp, Loc l) : s(std::move(sp)), loc(l) {
	alive = std::make_shared<bool>(true);
	panelMode = bget("panelView", false);
	if (panelMode) wantPanel = 0;
	if (const Book* b = bookAt(*s, loc)) book = *b;
	ob = std::make_shared<OpenBook>();
	ob->book = book;
	lastTurn = nowMs();
	auto o = ob;
	auto al = alive;
	double t0 = app::now();
	W.post(
	    [this, o, al, t0] {
		    std::string err;
		    bool ok = o->open(err);
		    if (ok && o->pages.empty()) {
			    ok = false;
			    err = tr("В этой главе нет картинок: ") + o->book.title;
		    }
		    W.toMain([this, al, ok, err, t0] {
			    if (!*al) return;
			    if (!ok) {
				    app::showError(err);
				    dispose();
				    app::pop();
				    return;
			    }
			    Progress pr;
			    index = getProgress(book.path, pr) && !pr.d ? std::clamp(pr.p, 0, pages() - 1) : 0;
			    ready = true;
			    int savedHalf = -1;
			    if (S.contains("view") && S["view"].is_object() && S["view"].contains(book.path)) {
				    json& v = S["view"][book.path];
				    if (v.is_object() && v.value("p", -1) == index) {
					    viewZ = (float)v.value("z", 1.0);
					    viewX = (float)v.value("x", 0.5);
					    viewY = (float)v.value("y", 0.0);
					    savedHalf = v.value("h", 0);
				    }
			    }
			    double ms = app::now() - t0;
			    if (ms > 800) logLine("slow chapter index " + std::to_string((int)ms) + "ms: " + book.path);
			    show(index, false);
			    if (savedHalf >= 0) {
				    half = savedHalf;
				    pendingView = true;
				    restoreView();
			    }
		    });
	    },
	    true);
}

ReaderView::~ReaderView() { dispose(); }

void ReaderView::dispose() {
	if (closed) return;
	saveView();
	addStats(0, std::min(nowMs() - lastTurn, 120000.0));
	closed = true;
	*alive = false;
	for (auto& [i, sl] : slots)
		if (sl.tex) SDL_DestroyTexture(sl.tex);
	slots.clear();
	for (auto& [i, t] : thumbs)
		if (t) SDL_DestroyTexture(t);
	thumbs.clear();
	app::setRotOverride(-1);
}

// ---------- pages ----------

IRect ReaderView::srcOf(const Slot& sl, int i) const {
	IRect r = opt().crop && sl.hasCrop && !strip() ? sl.crop : IRect{0, 0, sl.full ? sl.full->w : 0, sl.full ? sl.full->h : 0};
	if (sl.full && splitOn() && isWide(*sl.full)) r = halfOf(r, halfFor(i), opt().rtl);
	return r;
}

bool ReaderView::splitOn() const { return !strip() && sget("spreads", "rotate") == "split"; }

bool ReaderView::wide(int i) const {
	auto it = slots.find(i);
	return it != slots.end() && it->second.full && isWide(*it->second.full);
}

bool ReaderView::splitStep(int dir) const { return splitOn() && wide(index) && ((dir > 0 && half == 0) || (dir < 0 && half == 1)); }

/** Remembers zoom and position on the page (as fractions, so a different screen orientation still works). */
void ReaderView::saveView() {
	if (!ready || !pages()) return;
	if (!S["view"].is_object()) S["view"] = json::object();
	json v = {{"p", index}, {"h", half}};
	if (strip()) {
		float ph = pageH(index);
		v["z"] = 1;
		v["x"] = 0.5;
		v["y"] = ph > 0 ? sy / ph : 0;
	} else {
		float w, h;
		IRect src;
		if (!geom(index, w, h, src)) return;
		float W = app::width(), H = app::height();
		v["z"] = zoom;
		v["x"] = (W / 2 - px) / w;
		v["y"] = (H / 2 - py) / h;
	}
	S["view"][book.path] = v;
	saveState();
}

void ReaderView::restoreView() {
	if (!pendingView) return;
	auto it = slots.find(index);
	if (it == slots.end() || !it->second.full) return;
	pendingView = false;
	if (strip()) {
		sy = std::max(0.f, viewY * pageH(index));
		return;
	}
	zoom = std::clamp(viewZ, 1.f, 5.f);
	float w, h;
	IRect src;
	if (!geom(index, w, h, src)) return;
	float W = app::width(), H = app::height();
	px = W / 2 - viewX * w;
	py = H / 2 - viewY * h;
	clampPan();
}

void ReaderView::load(int i, bool high) {
	if (i < 0 || i >= pages() || slots.count(i)) return;
	Slot& sl = slots[i];
	sl.loading = true;
	auto o = ob;
	auto al = alive;
	float vw = app::width(), vh = app::height();
	std::string fit = opt().fit;
	bool crop = opt().crop && fit != "strip";
	bool split = splitOn(), rtl = opt().rtl;
	int hf = halfFor(i);
	ImgFx fx = currentFx();
	int fk = fxKey(fx);
	double t0 = app::now();
	W.post(
	    [this, o, al, i, vw, vh, fit, crop, split, rtl, hf, fx, fk, t0] {
		    std::vector<uint8_t> bytes;
		    std::string err;
		    auto full = std::make_shared<Img>();
		    auto scaled = std::make_shared<Img>();
		    IRect cr;
		    bool hasCrop = false;
		    bool ok = o->read(i, bytes, err) && decodeImage(bytes.data(), bytes.size(), *full, err);
		    bytes.clear();
		    bytes.shrink_to_fit();
		    IRect src;
		    if (ok) {
			    hasCrop = findContent(*full, cr);
			    src = crop && hasCrop ? cr : IRect{0, 0, full->w, full->h};
			    if (split && isWide(*full)) src = halfOf(src, hf, rtl);
			    float base = fit == "page" ? std::min(vw / src.w, vh / src.h) : vw / src.w;
			    int tw, th;
			    texSize(src, src.w * base, src.h * base, tw, th);
			    resampleArea(*full, src, tw, th, *scaled);
			    applyFx(*scaled, fx);
		    }
		    uint32_t bg = ok ? edgeColor(*scaled) : 0;
		    W.toMain([this, al, i, ok, err, full, scaled, cr, hasCrop, src, t0, fk, bg] {
			    if (!*al) return;
			    auto it = slots.find(i);
			    if (it == slots.end()) return;
			    Slot& sl = it->second;
			    sl.loading = false;
			    if (!ok) {
				    sl.error = err;
				    app::invalidate();
				    return;
			    }
			    sl.full = full;
			    sl.crop = cr;
			    sl.hasCrop = hasCrop;
			    if (sl.tex) SDL_DestroyTexture(sl.tex);
			    sl.tex = makeTexture(*scaled);
			    sl.tw = scaled->w;
			    sl.th = scaled->h;
			    sl.texSrc = src;
			    sl.fxv = fk;
			    sl.bg = bg;
			    if (panelMode) ensurePanels(i);
			    if (i == index) {
				    double ms = app::now() - t0;
				    if (ms > 1200) logLine("slow page " + std::to_string((int)ms) + "ms: " + book.path + " #" + std::to_string(i) + " " + std::to_string(full->w) + "x" + std::to_string(full->h));
				    preload();
				    applySpread();
				    resetPan();
				    restoreView();
			    }
			    app::invalidate();
		    });
	    },
	    high);
}

void ReaderView::preload() {
	load(index + 1, false);
	load(index - 1, false);
	load(index + 2, false);
	if (strip() || dualOn()) load(index + 3, false);
	if (dualOn()) load(index - 2, false);
}

void ReaderView::show(int i, bool bottom) {
	lastW = app::width();
	index = i;
	half = bottom ? 1 : 0;
	pendingView = false;
	atBottom = bottom;
	zoom = 1;
	sy = 0;
	swipeX = 0;
	animOn = false;
	pan.on = false;
	if (strip() && bottom) sy = std::max(0.f, pageH(i) - app::height());
	note();
	applySpread();
	resetPan();
}

/** Bookkeeping after the current page changed: cache window, progress, statistics. */
void ReaderView::note() {
	int keep = strip() || dualOn() ? 3 : 2;
	for (auto it = slots.begin(); it != slots.end();) {
		if (std::abs(it->first - index) > keep && !it->second.loading) {
			if (it->second.tex) SDL_DestroyTexture(it->second.tex);
			it = slots.erase(it);
		} else ++it;
	}
	load(index, true);
	if (slots[index].full) preload();
	int n = pages();
	Progress old;
	bool had = getProgress(book.path, old);
	setProgress(book.path, {index, n, (had && old.d) || index == n - 1, nowMs()});
	S["last"] = {{"s", s->path}, {"b", book.path}};
	double now = nowMs();
	addStats(index > maxSeen ? 1 : 0, std::min(now - lastTurn, 120000.0));
	lastTurn = now;
	maxSeen = std::max(maxSeen, index);
	labelUntil = app::now() + 1200;
	app::animate(1250);
	app::invalidate();
}

/** A wide page (spread) is shown in landscape even when reading in portrait. */
void ReaderView::applySpread() {
	if (strip()) return app::setRotOverride(-1);
	auto it = slots.find(index);
	bool have = it != slots.end() && it->second.full;
	bool spread = have && it->second.full->w > it->second.full->h * 1.15;
	if (spread && iget("rotation", 0) != 0 && sget("spreads", "rotate") == "rotate") {
		app::setRotOverride(0);
		if (spreadShown != index) {
			spreadShown = index;
			app::toast(tr("Разворот — поверните консоль"), 1800);
		}
	} else if (have || iget("rotation", 0) == 0) {
		app::setRotOverride(-1);
	}
}

bool ReaderView::dualOn() const {
	return bget("dual", false) && !panelMode && opt().fit == "page" && app::width() > app::height() && zoom == 1;
}

// ---------- saving a picture ----------

/** Saves the page, or the panel shown in panel mode, as a JPEG in switch/nincomx/saved. */
void ReaderView::savePicture() {
	auto it = slots.find(index);
	if (it == slots.end() || !it->second.full) return app::toast(tr("Страница ещё не загружена"));
	auto full = it->second.full;
	IRect r = srcOf(it->second, index);
	const std::vector<IRect>* ps = panelMode ? panelsNow() : nullptr;
	bool isPanel = ps && panel >= 0 && panel < (int)ps->size();
	if (isPanel) r = (*ps)[panel];
	std::string name = asciiName(cleanName(s->title));
	if (name.size() > 40) name.resize(40);
	name += "_" + asciiName(cleanName(stripExt(baseName(book.path)))) + "_p" + std::to_string(index + 1);
	if (isPanel) name += "_k" + std::to_string(panel + 1);
	std::string dir = std::string(DATA) + "/saved", path = dir + "/" + name + ".jpg";
	W.post([full, r, dir, path] {
		Img out;
		resampleArea(*full, r, r.w, r.h, out);
		std::vector<uint8_t> jpg;
		bool ok = mkdirs(dir), done = ok && encodeJpeg(out, 92, jpg) && writeAll(path, jpg.data(), jpg.size());
		W.toMain([done, path] {
			app::toast(done ? trf("Сохранено: %s", path.substr(path.find("saved/")).c_str()) : std::string(tr("Не удалось сохранить картинку")));
		});
	});
}

// ---------- panel by panel ----------

const std::vector<IRect>* ReaderView::panelsNow() const {
	auto it = slots.find(index);
	if (it == slots.end() || !it->second.panelsDone || it->second.panels.empty()) return nullptr;
	return &it->second.panels;
}

void ReaderView::ensurePanels(int i) {
	auto it = slots.find(i);
	if (!panelMode || strip() || it == slots.end() || !it->second.full || it->second.panelsDone || it->second.panelsBusy) return;
	it->second.panelsBusy = true;
	auto full = it->second.full;
	auto al = alive;
	bool rtl = opt().rtl;
	W.post([this, al, i, full, rtl] {
		auto pr = std::make_shared<std::vector<IRect>>(findPanels(*full, rtl));
		W.toMain([this, al, i, pr] {
			if (!*al) return;
			auto it = slots.find(i);
			if (it == slots.end()) return;
			it->second.panels = *pr;
			it->second.panelsDone = true;
			it->second.panelsBusy = false;
			if (i == index && wantPanel != -1) {
				int n = (int)pr->size();
				int k = wantPanel == -2 ? n - 1 : wantPanel;
				wantPanel = -1;
				if (n) goPanel(k);
			}
			app::invalidate();
		});
	});
}

/** Zooms onto panel k of the current page (smoothly). */
bool ReaderView::goPanel(int k) {
	const std::vector<IRect>* ps = panelsNow();
	if (!ps || k < 0 || k >= (int)ps->size()) return false;
	auto it = slots.find(index);
	IRect src = srcOf(it->second, index);
	float W = app::width(), H = app::height();
	float base = opt().fit == "page" ? std::min(W / src.w, H / src.h) : W / src.w;
	IRect p = (*ps)[k];
	// a little room around the panel
	float m = std::max(p.w, p.h) * 0.03f;
	float lx = p.x - src.x - m, ly = p.y - src.y - m, pw = p.w + 2 * m, ph = p.h + 2 * m;
	float z = std::clamp(std::min(W / (pw * base), H / (ph * base)), 1.f, 5.f);
	float z0 = zoom, x0 = px, y0 = py;
	zoom = z;
	px = W / 2 - (lx + pw / 2) * base * z;
	py = H / 2 - (ly + ph / 2) * base * z;
	clampPan();
	pan = {true, z0, x0, y0, zoom, px, py, app::now()};
	zoom = z0, px = x0, py = y0;
	panel = k;
	pageRumble();
	moving = app::now() + 400;
	labelUntil = app::now() + 1200;
	app::animate(400);
	app::invalidate();
	return true;
}

bool ReaderView::pairAt(int k) const {
	if (!dualOn() || k < 0 || k + 1 >= pages()) return false;
	if (k == 0 && bget("dualCover", true)) return false; // the cover on its own
	auto a = slots.find(k), b = slots.find(k + 1);
	if (a == slots.end() || b == slots.end() || !a->second.full || !b->second.full) return false;
	return !isWide(*a->second.full) && !isWide(*b->second.full);
}

int ReaderView::stepFrom(int dir) const {
	if (dir > 0) return index + (pairAt(index) ? 2 : 1);
	// back: the pair before, if those two pages go together
	if (index - 2 >= 0 && pairAt(index - 2)) return index - 2;
	return index - 1;
}

bool ReaderView::geom(int i, float& w, float& h, IRect& src) {
	auto it = slots.find(i);
	if (it == slots.end() || !it->second.full) return false;
	float W = app::width(), H = app::height();
	src = srcOf(it->second, i);
	// half the screen for each page of a pair
	if ((i == index || i == index + 1) && pairAt(index)) W /= 2;
	float base = opt().fit == "page" ? std::min(W / src.w, H / src.h) : W / src.w;
	float z = i == index ? zoom : 1;
	w = src.w * base * z;
	h = src.h * base * z;
	return true;
}

ReaderView::Rest ReaderView::restRect(int i) {
	float w, h;
	IRect src;
	if (!geom(i, w, h, src)) return {0, 0, 0, 0};
	if (i == index && zoom != 1) {
		w /= zoom;
		h /= zoom;
	}
	float W = app::width(), H = app::height();
	return {w <= W ? (W - w) / 2 : (opt().rtl ? W - w : 0), h <= H ? (H - h) / 2 : 0, w, h};
}

void ReaderView::clampPan() {
	float w, h;
	IRect src;
	if (!geom(index, w, h, src)) return;
	float W = app::width(), H = app::height();
	px = w <= W ? (W - w) / 2 : std::clamp(px, W - w, 0.f);
	py = h <= H ? (H - h) / 2 : std::clamp(py, H - h, 0.f);
}

void ReaderView::resetPan() {
	float w, h;
	IRect src;
	if (!geom(index, w, h, src)) return;
	float W = app::width(), H = app::height();
	px = opt().rtl ? W - w : 0;
	py = atBottom ? H - h : 0;
	clampPan();
}

void ReaderView::go(int i) {
	if (!ready || !pages()) return;
	show(std::clamp(i, 0, pages() - 1), false);
}

void ReaderView::turn(int dir) {
	if (!ready) return;
	if (panelMode && !strip()) {
		if (pan.on) {
			pan.on = false;
			zoom = pan.z1, px = pan.x1, py = pan.y1;
		}
		const std::vector<IRect>* ps = panelsNow();
		if (ps && goPanel(panel + dir)) return;
		// past the last panel: the next page, starting at its first (or, going back, its last) panel
		int i = stepFrom(dir);
		if (i >= 0 && i < pages()) {
			show(i, false);
			wantPanel = dir > 0 ? 0 : -2;
			panel = -1;
			ensurePanels(i);
			auto it = slots.find(i);
			if (it != slots.end() && it->second.panelsDone) {
				int n = (int)it->second.panels.size();
				if (n) goPanel(dir > 0 ? 0 : n - 1);
				wantPanel = -1;
			}
			return;
		}
		return changeChapter(dir);
	}
	float W = app::width(), H = app::height();
	(void)W;
	if (strip()) {
		if (!scrollStrip(dir * H * 0.85f)) changeChapter(dir);
		return;
	}
	float w, h;
	IRect src;
	if (geom(index, w, h, src) && h > H + 2) {
		// scroll inside a tall page first
		if (dir > 0 && py > H - h + 2) {
			py -= H * 0.85f;
			return clampPan();
		}
		if (dir < 0 && py < -2) {
			py += H * 0.85f;
			return clampPan();
		}
	}
	if (splitStep(dir)) {
		half = dir > 0 ? 1 : 0;
		zoom = 1;
		atBottom = dir < 0;
		resetPan();
		labelUntil = app::now() + 1200;
		app::animate(1250);
		app::invalidate();
		return;
	}
	int i = stepFrom(dir);
	if (i >= 0 && i < pages()) {
		pageRumble();
		return show(i, dir < 0);
	}
	changeChapter(dir);
}

void ReaderView::changeChapter(int dir) {
	Loc nl = neighbor(*s, loc, dir);
	if (!nl.ok()) return app::toast(dir > 0 ? tr("Конец. Дальше глав нет") : tr("Это первая страница"));
	if (dir > 0 && !bget("autoNext", true) && app::now() - endAsked > 3000) {
		endAsked = app::now();
		return app::toast(tr("Конец главы. Ещё раз — следующая"), 2200);
	}
	const Book* next = bookAt(*s, nl);
	if (!next) return;
	Progress pr;
	if (getProgress(next->path, pr)) {
		if (dir < 0) {
			pr.d = false;
			pr.p = std::max(0, pr.n - 1);
			setProgress(next->path, pr);
		} else if (pr.d) delProgress(next->path);
	}
	std::string title = next->title;
	dispose();
	app::replaceTop(new ReaderView(s, nl));
	app::toast(title);
}

int ReaderView::swipeDir(float dx) const { return (dx < 0 ? !opt().rtl : opt().rtl) ? 1 : -1; }

float ReaderView::slideDist() {
	float W = app::width();
	Rest cur = restRect(index);
	Rest nb = restRect(index + swipeDir(swipeX ? swipeX : 1));
	float w = std::min(W, std::max(cur.w ? cur.w : W, nb.w));
	return W / 2 + w / 2 + 20;
}

void ReaderView::finishAnim() {
	if (!animOn) return;
	animOn = false;
	swipeX = 0;
	if (anim.commit) {
		pageRumble();
		int i = stepFrom(anim.commit);
		if (i >= 0 && i < pages()) show(i, anim.commit < 0);
		else changeChapter(anim.commit);
	}
}

void ReaderView::cycleFit() {
	std::string f = opt().fit;
	std::string next = f == "page" ? "width" : f == "width" ? "strip" : "page";
	setSeriesOpt(*s, "fit", next);
	zoom = 1;
	sy = 0;
	applySpread();
	resetPan();
	note();
	app::toast(next == "page" ? tr("Страница целиком") : next == "width" ? tr("По ширине экрана") : tr("Лента: страницы сплошной полосой"));
}

void ReaderView::scrollBy(float frac) {
	float H = app::height();
	if (strip()) {
		scrollStrip(-frac * H);
		return;
	}
	py += H * frac;
	clampPan();
}

// ---------- strip mode ----------

float ReaderView::pageH(int i) {
	float W = app::width();
	auto it = slots.find(i);
	if (it != slots.end() && it->second.full) {
		IRect r = srcOf(it->second, i);
		return r.h * (W / r.w);
	}
	return W * 1.4f;
}

bool ReaderView::scrollStrip(float dy) {
	int n = pages();
	float H = app::height();
	int i0 = index;
	float s0 = sy;
	sy += dy;
	while (index < n - 1 && sy >= pageH(index)) {
		sy -= pageH(index);
		index++;
	}
	while (sy < 0 && index > 0) {
		index--;
		sy += pageH(index);
	}
	if (sy < 0) sy = 0;
	if (index == n - 1) sy = std::min(sy, std::max(0.f, pageH(index) - H));
	if (index != i0) note();
	moving = app::now() + 150;
	app::animate(200);
	app::invalidate();
	return index != i0 || std::fabs(sy - s0) > 0.5f;
}

// ---------- textures follow the zoom ----------

void ReaderView::wantTexture(int i, int tw, int th, const IRect& src) {
	Slot& sl = slots[i];
	if (sl.scaling || !sl.full) return;
	ImgFx fx = currentFx();
	int fk = fxKey(fx);
	if (sl.tex && std::abs(sl.tw - tw) <= 1 && std::abs(sl.th - th) <= 1 && sl.texSrc == src && sl.fxv == fk) return;
	sl.scaling = true;
	auto full = sl.full;
	auto al = alive;
	W.post(
	    [this, al, i, full, src, tw, th, fx, fk] {
		    auto img = std::make_shared<Img>();
		    resampleArea(*full, src, tw, th, *img);
		    applyFx(*img, fx);
		    uint32_t bg = edgeColor(*img);
		    W.toMain([this, al, i, full, img, src, fk, bg] {
			    if (!*al) return;
			    auto it = slots.find(i);
			    if (it == slots.end()) return;
			    Slot& sl = it->second;
			    sl.scaling = false;
			    if (sl.full != full) return;
			    if (sl.tex) SDL_DestroyTexture(sl.tex);
			    sl.tex = makeTexture(*img);
			    sl.tw = img->w;
			    sl.th = img->h;
			    sl.texSrc = src;
			    sl.fxv = fk;
			    sl.bg = bg;
			    app::invalidate();
		    });
	    },
	    i == index);
}

void ReaderView::autoStep() {
	double now = app::now();
	double dt = autoLast > 0 ? std::min(100.0, now - autoLast) : 0;
	autoLast = now;
	if (!gAutoTurn || !ready || hud || app::top() != this || animOn) return;
	double every = std::clamp(iget("auto_s", 20), 3, 600) * 1000.0;
	if (autoT0 <= 0) autoT0 = now;
	if (strip()) {
		// a steady scroll: one screen per interval
		if (now - autoT0 < 600) return; // a short pause after a touch or a key
		float H = app::height();
		if (!scrollStrip((float)(H * dt / every))) {
			autoT0 = now;
			turn(1);
		}
		app::invalidate();
		return;
	}
	if (now - autoT0 >= every) {
		autoT0 = now;
		turn(1);
	}
	if (now - autoDrawn > 250) {
		autoDrawn = now;
		app::invalidate();
	}
}

void ReaderView::update() {
	autoStep();
	if (!ready || app::now() < moving + 120 || animOn) return;
	for (auto& [i, sl] : slots) {
		if (!sl.full || sl.scaling) continue;
		float w, h;
		IRect src;
		if (strip()) {
			src = srcOf(sl, i);
			w = app::width();
			h = pageH(i);
		} else if (!geom(i, w, h, src)) continue;
		int tw, th;
		texSize(src, w, h, tw, th);
		wantTexture(i, tw, th, src);
	}
}

// ---------- input ----------

void ReaderView::key(Key k) {
	autoT0 = app::now();
	bool rtl = opt().rtl;
	if (bget("oneHand", false) && app::rot() != 0 && !hud) {
		if (k == Key::Down) return turn(1);
		if (k == Key::Up) return turn(-1);
		if (app::rot() == 2) {
			if (k == Key::A) return turn(1);
			if (k == Key::Y) return turn(-1);
			if (k == Key::X) return openHud();
		}
	}
	if (k == Key::Y) {
		app::cycleRotation();
		applySpread();
		return resetPan();
	}
	if (hud) {
		auto q = quick();
		if (k == Key::B) closeHud();
		else if (k == Key::A) {
			if (focus >= 0) q[focus].run();
			else closeHud();
		} else if (k == Key::Down) focus = focus < 0 ? 0 : focus;
		else if (k == Key::Up) focus = -1;
		else if (k == Key::Left || k == Key::Right) {
			if (focus >= 0) focus = std::clamp(focus + (k == Key::Right ? 1 : -1), 0, (int)q.size() - 1);
			else go(index + ((k == Key::Left) == rtl ? 1 : -1));
		} else if (k == Key::R) go(index + 10);
		else if (k == Key::L) go(index - 10);
		else if (k == Key::X) cycleFit();
		else if (k == Key::Minus) {
			closeHud();
			app::push(new QuickSettingsView(this, QuickSettingsView::COMICS));
		}
		return;
	}
	if (k == Key::B) {
		gAutoTurn = false;
		dispose();
		return app::pop();
	}
	if (k == Key::A) openHud();
	else if (k == Key::R) turn(1);
	else if (k == Key::L) turn(-1);
	else if (k == Key::Left) turn(rtl ? 1 : -1);
	else if (k == Key::Right) turn(rtl ? -1 : 1);
	else if (k == Key::Down) scrollBy(-0.5f);
	else if (k == Key::Up) scrollBy(0.5f);
	else if (k == Key::X) cycleFit();
	else if (k == Key::Minus) {
		setSeriesOpt(*s, "rtl", !rtl);
		app::toast(!rtl ? tr("Манга: справа налево") : tr("Комикс: слева направо"));
	} else if (k == Key::StickR) {
		zoom = 1;
		resetPan();
	}
}

void ReaderView::analog(float lx, float ly, float rx, float ry, float dt) {
	if (hud || !ready) return;
	if (strip()) {
		if (ly || ry) scrollStrip((ly + ry) * 1500 * dt);
		return;
	}
	float W = app::width(), H = app::height();
	if (ry) {
		float z = std::clamp(zoom * (1 - ry * 1.6f * dt), 1.f, 5.f);
		float k = z / zoom;
		px = W / 2 - (W / 2 - px) * k;
		py = H / 2 - (H / 2 - py) * k;
		zoom = z;
	}
	px -= (lx + rx) * 1100 * dt;
	py -= ly * 1100 * dt;
	clampPan();
	moving = app::now() + 150;
	app::animate(200);
	app::invalidate();
}

void ReaderView::pinch(float k, float x, float y) {
	if (hud || strip() || !ready) return;
	finishAnim();
	swipeX = 0;
	swipeMode = Pan;
	float z = std::clamp(zoom * k, 1.f, 5.f);
	float f = z / zoom;
	px = x - (x - px) * f;
	py = y - (y - py) * f;
	zoom = z;
	clampPan();
	moving = app::now() + 150;
	app::animate(200);
}

static constexpr float QUICK_H = 64;
static constexpr int THUMB_W = 116, THUMB_H = 164;

ReaderView::Hud ReaderView::hudGeo(float W, float H) {
	Hud h;
	h.thumbW = 58;
	h.thumbH = 82;
	h.thumbStep = h.thumbW + 12;
	int n = (int)std::floor((W - 40 + 12) / h.thumbStep);
	if (n % 2 == 0) n--;
	h.thumbN = std::min(n, 15);
	float panelH = 18 + h.thumbH + 26 + 14 + 22 + 12 + 34 + 12 + QUICK_H + 16;
	h.topH = 76;
	h.y = H - panelH;
	h.thumbY = h.y + 18;
	h.sliderY = h.thumbY + h.thumbH + 26 + 14 + 11;
	h.numY = h.sliderY + 11 + 12 + 17;
	h.quickY = h.numY + 17 + 12;
	h.thumbX0 = (W - (h.thumbN * h.thumbStep - 12)) / 2;
	h.sliderX = 62;
	h.sliderW = W - 124;
	h.quickW = (W - 40 - 7 * 8) / 8;
	return h;
}

int ReaderView::sliderPage(float x, const Hud& h) {
	float f = std::clamp((x - h.sliderX) / h.sliderW, 0.f, 1.f);
	if (opt().rtl) f = 1 - f;
	return (int)std::lround(f * (pages() - 1));
}

void ReaderView::openHud() {
	hud = true;
	focus = -1;
	app::invalidate();
}

void ReaderView::closeHud() {
	hud = false;
	focus = -1;
	app::invalidate();
}

int ReaderView::minutesLeft() {
	json st = S.contains("stats") && S["stats"].is_object() ? S["stats"] : json::object();
	double p = st.value("pages", 0.0), ms = st.value("ms", 0.0);
	if (p < 20) return 0;
	double per = std::clamp(ms / p, 3000.0, 120000.0);
	int left = pages() - index - 1;
	return left > 0 ? std::max(1, (int)std::lround(left * per / 60000)) : 0;
}

enum { IC_CROP, IC_MOON, IC_LEFT, IC_RIGHT, IC_PAGE, IC_WIDTH, IC_STRIP, IC_MARK, IC_ROTATE, IC_PANELS, IC_SAVE };

static std::vector<int> marksOf(const std::string& path) {
	std::vector<int> out;
	if (S.contains("marks") && S["marks"].is_object() && S["marks"].contains(path) && S["marks"][path].is_array())
		for (auto& v : S["marks"][path])
			if (v.is_number()) out.push_back(v.get<int>());
	return out;
}

std::vector<ReaderView::Quick> ReaderView::quick() {
	SeriesOpt o = opt();
	auto marks = marksOf(book.path);
	bool marked = std::find(marks.begin(), marks.end(), index) != marks.end();
	std::vector<Quick> q;
	q.push_back({IC_CROP, tr("Поля"), o.crop, [this, o] {
		             setSeriesOpt(*s, "crop", !o.crop);
		             resetPan();
		             app::toast(!o.crop ? tr("Белые поля обрезаются") : tr("Страница без обрезки"));
	             }});
	q.push_back({IC_MOON, tr("Ночь"), bget("night", false), [] {
		             S["night"] = !bget("night", false);
		             saveState();
	             }});
	q.push_back({o.rtl ? IC_LEFT : IC_RIGHT, o.rtl ? tr("Манга") : tr("Комикс"), o.rtl, [this, o] {
		             setSeriesOpt(*s, "rtl", !o.rtl);
		             app::toast(!o.rtl ? tr("Манга: справа налево") : tr("Комикс: слева направо"));
	             }});
	q.push_back({o.fit == "strip" ? IC_STRIP : o.fit == "width" ? IC_WIDTH : IC_PAGE, o.fit == "strip" ? tr("Лента") : o.fit == "width" ? tr("Ширина") : tr("Целиком"),
	             o.fit != "page", [this] { cycleFit(); }});
	q.push_back({IC_MARK, tr("Закладка"), marked, [this, marks, marked] {
		             std::vector<int> next;
		             for (int m : marks)
			             if (m != index) next.push_back(m);
		             if (!marked) next.push_back(index);
		             std::sort(next.begin(), next.end());
		             if (!S["marks"].is_object()) S["marks"] = json::object();
		             if (next.empty()) S["marks"].erase(book.path);
		             else S["marks"][book.path] = next;
		             saveState();
		             app::toast(marked ? std::string(tr("Закладка убрана")) : trf("Закладка на странице %d", index + 1));
	             }});
	q.push_back({IC_PANELS, tr("Кадры"), panelMode, [this] {
		             panelMode = !panelMode;
		             S["panelView"] = panelMode;
		             saveState();
		             if (panelMode) {
			             if (strip()) return app::toast(tr("По кадрам — только в режиме страниц"));
			             closeHud();
			             wantPanel = 0;
			             ensurePanels(index);
			             if (panelsNow()) {
				             wantPanel = -1;
				             goPanel(0);
			             }
			             app::toast(tr("По кадрам: листайте как обычно"));
		             } else {
			             panel = -1;
			             zoom = 1;
			             resetPan();
			             app::toast(tr("Страница целиком"));
		             }
	             }});
	q.push_back({IC_SAVE, tr("Снимок"), false, [this] { savePicture(); }});
	q.push_back({IC_ROTATE, tr("Поворот"), false, [this] {
		             app::cycleRotation();
		             applySpread();
		             resetPan();
	             }});
	return q;
}

static void poly(std::initializer_list<float> pts, float cx, float cy, Color c, bool close = false) {
	std::vector<float> p(pts);
	size_t n = p.size() / 2;
	for (size_t i = 0; i + 1 < n; i++) G.line(cx + p[i * 2], cy + p[i * 2 + 1], cx + p[i * 2 + 2], cy + p[i * 2 + 3], 2, c);
	if (close && n > 2) G.line(cx + p[n * 2 - 2], cy + p[n * 2 - 1], cx + p[0], cy + p[1], 2, c);
	for (size_t i = 0; i < n; i++) G.circle(cx + p[i * 2], cy + p[i * 2 + 1], 1, c);
}

static void arc(float cx, float cy, float r, float a0, float a1, Color c) {
	int n = 18;
	float px = cx + r * std::cos(a0), py = cy + r * std::sin(a0);
	for (int i = 1; i <= n; i++) {
		float a = a0 + (a1 - a0) * i / n;
		float x = cx + r * std::cos(a), y = cy + r * std::sin(a);
		G.line(px, py, x, y, 2, c);
		G.circle(x, y, 1, c);
		px = x, py = y;
	}
}

/** Small line icons for the quick buttons, drawn in a 22px box around (cx, cy). */
static void drawIcon(int ic, float cx, float cy, Color c) {
	const float PI = 3.14159265f;
	switch (ic) {
	case IC_CROP:
		poly({-6, -11, -6, 6, 11, 6}, cx, cy, c);
		poly({-11, -6, 6, -6, 6, 11}, cx, cy, c);
		break;
	case IC_MOON:
		arc(cx, cy, 10, -PI / 3, -PI * 5 / 3, c);
		arc(cx + 9, cy, 9.54f, -PI * 0.638f, -PI * 1.362f, c);
		break;
	case IC_LEFT:
	case IC_RIGHT: {
		float d = ic == IC_LEFT ? -1 : 1;
		poly({-9 * d, 0, 9 * d, 0}, cx, cy, c);
		poly({3 * d, -6, 9 * d, 0, 3 * d, 6}, cx, cy, c);
		break;
	}
	case IC_PAGE: poly({-7, -10, 7, -10, 7, 10, -7, 10}, cx, cy, c, true); break;
	case IC_WIDTH:
		poly({-10, -6, 10, -6, 10, 6, -10, 6}, cx, cy, c, true);
		poly({-5, 0, 5, 0}, cx, cy, c);
		break;
	case IC_STRIP:
		poly({-6, -11, 6, -11, 6, -2, -6, -2}, cx, cy, c, true);
		poly({-6, 2, 6, 2, 6, 11, -6, 11}, cx, cy, c, true);
		break;
	case IC_MARK: poly({-6, -10, 6, -10, 6, 10, 0, 5, -6, 10}, cx, cy, c, true); break;
	case IC_SAVE:
		// a camera
		poly({-11, -5, -5, -5, -3, -9, 3, -9, 5, -5, 11, -5, 11, 9, -11, 9}, cx, cy, c, true);
		arc(cx, cy + 2, 4.5f, 0, PI * 2, c);
		break;
	case IC_PANELS:
		poly({-10, -9, 10, -9, 10, 9, -10, 9}, cx, cy, c, true);
		G.line(cx - 10, cy - 1, cx + 10, cy - 1, 2, c);
		G.line(cx + 1, cy - 9, cx + 1, cy - 1, 2, c);
		G.line(cx - 3, cy - 1, cx - 3, cy + 9, 2, c);
		break;
	default:
		arc(cx, cy, 9, -PI * 0.25f, -PI * 0.25f - PI * 1.6f, c);
		poly({9, -11, 7, -5, 1, -6}, cx, cy, c);
		break;
	}
}

void ReaderView::pumpThumbs() {
	if (thumbBusy || !hud || closed || !ready) return;
	int n = pages(), want = -1;
	for (int d = 0; d <= 7 && want < 0; d++)
		for (int i : {index + d, index - d})
			if (i >= 0 && i < n && !thumbs.count(i)) {
				want = i;
				break;
			}
	if (want < 0) return;
	thumbBusy = true;
	int i = want;
	std::shared_ptr<Img> have;
	auto it = slots.find(i);
	if (it != slots.end()) have = it->second.full;
	auto o = ob;
	auto al = alive;
	W.post([this, o, al, i, have] {
		auto small = std::make_shared<Img>();
		bool ok = true;
		if (have) coverFit(*have, THUMB_W, THUMB_H, *small);
		else {
			std::vector<uint8_t> bytes;
			std::string err;
			Img full;
			ok = o->read(i, bytes, err) && decodeImage(bytes.data(), bytes.size(), full, err);
			if (ok) coverFit(full, THUMB_W, THUMB_H, *small);
		}
		W.toMain([this, al, i, ok, small] {
			if (!*al) return;
			thumbBusy = false;
			SDL_Texture* t = ok ? makeTexture(*small) : nullptr;
			thumbs[i] = t;
			// keep memory bounded
			while (thumbs.size() > 48) {
				auto far = thumbs.begin();
				for (auto c = thumbs.begin(); c != thumbs.end(); ++c)
					if (std::abs(c->first - index) > std::abs(far->first - index)) far = c;
				if (far->second) SDL_DestroyTexture(far->second);
				thumbs.erase(far);
			}
			app::invalidate();
		});
	});
}

void ReaderView::tap(float x, float y) {
	autoT0 = app::now();
	float W = app::width(), H = app::height();
	double now = app::now();
	bool rtl = opt().rtl;
	if (hud) {
		Hud h = hudGeo(W, H);
		if (y < h.topH) {
			if (x < 76) {
				gAutoTurn = false;
				dispose();
				app::pop();
			} else if (x > W - 290 && x < W - 110) {
				closeHud();
				app::push(new QuickSettingsView(this, QuickSettingsView::COMICS));
			}
			return;
		}
		if (y < h.y) return closeHud();
		if (y >= h.thumbY && y <= h.thumbY + h.thumbH + 24) {
			int j = (int)std::floor((x - h.thumbX0 + 6) / h.thumbStep);
			if (j >= 0 && j < h.thumbN) {
				int k = j - (h.thumbN >> 1);
				int page = rtl ? index - k : index + k;
				if (page >= 0 && page < pages()) go(page);
			}
			return;
		}
		if (y >= h.sliderY - 20 && y <= h.sliderY + 20) return go(sliderPage(x, h));
		if (y >= h.quickY && y <= h.quickY + QUICK_H) {
			int i = (int)std::floor((x - 20) / (h.quickW + 8));
			auto q = quick();
			if (i >= 0 && i < (int)q.size()) {
				focus = i;
				q[i].run();
			}
		}
		return;
	}
	if (now - lastTap < 320 && !strip()) {
		// double tap: toggle zoom at the tapped point
		lastTap = 0;
		float z = zoom > 1.01f ? 1.f : 2.f;
		float k = z / zoom;
		px = x - (x - px) * k;
		py = y - (y - py) * k;
		zoom = z;
		return clampPan();
	}
	lastTap = now;
	if (x < W * 0.3f) turn(rtl ? 1 : -1);
	else if (x > W * 0.7f) turn(rtl ? -1 : 1);
	else openHud();
}

void ReaderView::drag(float dx, float dy, float x, float y) {
	float W = app::width(), H = app::height();
	if (hud) {
		Hud hg = hudGeo(W, H);
		if (!dragging) scrubbing = y - dy >= hg.sliderY - 28 && y - dy <= hg.sliderY + 28;
		dragging = true;
		if (scrubbing) {
			int p = sliderPage(x, hg);
			if (p != index) go(p);
		}
		return;
	}
	dragging = true;
	if (strip()) {
		scrollStrip(-dy);
		return;
	}
	float w, h;
	IRect src;
	if (!geom(index, w, h, src)) return;
	if (animOn) finishAnim();
	if (swipeMode == None) {
		swipeMode = w <= W + 2 && std::fabs(dx) >= std::fabs(dy) ? Swipe : Pan;
		swipeT0 = app::now();
	}
	moving = app::now() + 150;
	app::animate(200);
	if (swipeMode == Swipe) {
		swipeX += dx;
		int dir = swipeDir(swipeX);
		int i = index + dir;
		bool edge = (i < 0 || i >= pages()) && !neighbor(*s, loc, dir).ok() && !splitStep(dir);
		float lim = edge ? W * 0.12f : slideDist();
		swipeX = std::clamp(swipeX, -lim, lim);
		return;
	}
	px += dx;
	py += dy;
	clampPan();
}

void ReaderView::dragEnd(float, float) {
	dragging = false;
	if (hud) {
		scrubbing = false;
		return;
	}
	auto mode = swipeMode;
	swipeMode = None;
	if (strip() || mode != Swipe) return;
	float D = slideDist();
	float x = swipeX;
	bool quick = app::now() - swipeT0 < 300 && std::fabs(x) > 40;
	bool doGo = std::fabs(x) > D * 0.22f || quick;
	int dir = swipeDir(x);
	int i = index + dir;
	if (doGo && splitStep(dir)) {
		swipeX = 0;
		turn(dir);
		return;
	}
	if (doGo && (i < 0 || i >= pages())) {
		swipeX = 0;
		changeChapter(dir);
		return;
	}
	anim = {x, doGo ? (x > 0 ? D : -D) : 0.f, app::now(), doGo ? 180.0 : 140.0, doGo ? dir : 0};
	animOn = true;
	app::animate(400);
}

void ReaderView::enter() {
	autoT0 = app::now();
	applySpread();
	// back from the settings: keep the place; after the screen was turned: start from the corner
	if (app::width() != lastW) resetPan();
	else clampPan();
	lastW = app::width();
}

// ---------- drawing ----------

void ReaderView::drawSlot(int i, float x, float y, float w, float h) {
	auto it = slots.find(i);
	if (it == slots.end() || !it->second.tex) return;
	G.image(it->second.tex, x, y, w, h);
}

void ReaderView::nightOverlay(float W, float H) {
	if (!bget("night", false)) return;
	float w = std::clamp((float)dget("warmth", 0.5), 0.f, 1.f);
	SDL_SetRenderDrawBlendMode(G.r, SDL_BLENDMODE_MOD);
	SDL_SetRenderDrawColor(G.r, 255, (Uint8)(255 - 70 * w), (Uint8)(255 - 150 * w), 255);
	SDL_FRect rc{0, 0, W, H};
	SDL_RenderFillRectF(G.r, &rc);
	G.fillRect(0, 0, W, H, rgba(0, 0, 0, 51));
}

void ReaderView::drawStrip(float W, float H) {
	int n = pages();
	float y = -sy;
	for (int i = index; i < n && y < H; i++) {
		float h = pageH(i);
		auto it = slots.find(i);
		if (it != slots.end() && it->second.tex) G.image(it->second.tex, 0, y, W, h);
		else {
			if (it == slots.end()) load(i, false);
			G.fillRect(0, y, W, h, hex("#111111"));
			bool err = it != slots.end() && !it->second.error.empty();
			G.text(err ? tr("Не удалось открыть страницу") : tr("Загрузка…"), W / 2, y + std::min(h, H) / 2, 22, hex("#a9adb8"), Align::Center);
		}
		y += h;
	}
}

void ReaderView::draw(float W, float H) {
	const Theme& t = RT();
	if (pan.on) {
		double tt = std::clamp((app::now() - pan.t0) / 260.0, 0.0, 1.0);
		float e = (float)(1 - (1 - tt) * (1 - tt) * (1 - tt));
		zoom = pan.z0 + (pan.z1 - pan.z0) * e;
		px = pan.x0 + (pan.x1 - pan.x0) * e;
		py = pan.y0 + (pan.y1 - pan.y0) * e;
		if (tt >= 1) pan.on = false;
		else app::animate(60);
	}
	Color back = rgba(0, 0, 0);
	if (bget("smartBg", true)) {
		auto cur = slots.find(index);
		if (cur != slots.end() && cur->second.tex) {
			uint32_t c = cur->second.bg;
			back = rgba(c >> 16 & 255, c >> 8 & 255, c & 255);
		}
	}
	G.fillRect(0, 0, W, H, back);
	if (!ready) {
		G.text(tr("Загрузка…"), W / 2, H / 2, 24, t.muted, Align::Center);
		return;
	}
	auto it = slots.find(index);
	float w, h;
	IRect src;
	if (strip()) {
		drawStrip(W, H);
		nightOverlay(W, H);
	} else if (it != slots.end() && it->second.tex && geom(index, w, h, src)) {
		if (animOn) {
			double tt = std::clamp((app::now() - anim.start) / anim.dur, 0.0, 1.0);
			double e = 1 - (1 - tt) * (1 - tt);
			swipeX = (float)(anim.from + (anim.to - anim.from) * e);
			if (tt >= 1) {
				finishAnim();
				return draw(W, H);
			}
			moving = app::now() + 100;
			app::animate(60);
		}
		if (!pan.on) clampPan();
		if (swipeX && !splitStep(swipeDir(swipeX))) {
			int ni = stepFrom(swipeDir(swipeX));
			Rest nb = restRect(ni);
			float D = slideDist();
			float off = swipeX > 0 ? swipeX - D : swipeX + D;
			if (nb.w) drawSlot(ni, nb.x + off, nb.y, nb.w, nb.h);
		}
		if (pairAt(index)) {
			// two pages meeting in the middle; in manga the first one is on the right
			float w2, h2;
			IRect src2;
			geom(index + 1, w2, h2, src2);
			bool rtl = opt().rtl;
			float x1 = rtl ? W / 2 : W / 2 - w, x2 = rtl ? W / 2 - w2 : W / 2;
			drawSlot(index, x1 + swipeX, (H - h) / 2, w, h);
			drawSlot(index + 1, x2 + swipeX, (H - h2) / 2, w2, h2);
		} else
			drawSlot(index, px + swipeX, py, w, h);
		// panel by panel: everything around the current panel is dimmed
		const std::vector<IRect>* ps = panelMode ? panelsNow() : nullptr;
		if (ps && panel >= 0 && panel < (int)ps->size() && swipeX == 0) {
			IRect p = (*ps)[panel];
			float k = w / src.w;
			float x0 = px + (p.x - src.x) * k, y0 = py + (p.y - src.y) * k, x1 = x0 + p.w * k, y1 = y0 + p.h * k;
			Color dim = rgba(0, 0, 0, 205);
			G.fillRect(0, 0, W, std::max(0.f, y0), dim);
			G.fillRect(0, y1, W, std::max(0.f, H - y1), dim);
			G.fillRect(0, y0, std::max(0.f, x0), y1 - y0, dim);
			G.fillRect(x1, y0, std::max(0.f, W - x1), y1 - y0, dim);
		}
		nightOverlay(W, H);
	} else if (it != slots.end() && !it->second.error.empty()) {
		G.text(tr("Не удалось открыть страницу"), W / 2, H / 2 - 20, 24, hex("#ff8a80"), Align::Center);
		G.text(G.fit(it->second.error, 18, W - 60), W / 2, H / 2 + 20, 18, t.muted, Align::Center);
	} else {
		G.text(tr("Загрузка…"), W / 2, H / 2, 24, t.muted, Align::Center);
	}
	int n = pages();
	if (gAutoTurn && !hud && !strip()) {
		float f = (float)std::clamp((app::now() - autoT0) / (std::clamp(iget("auto_s", 20), 3, 600) * 1000.0), 0.0, 1.0);
		G.fillRect(0, H - 3, W * f, 3, rgba(t.accent.r, t.accent.g, t.accent.b, 170));
	}
	if (hud && n) drawHud(W, H);
	else if (app::now() < labelUntil && n) {
		std::string sl = (pairAt(index) ? std::to_string(index + 1) + "–" + std::to_string(index + 2) : std::to_string(index + 1)) + " / " + std::to_string(n);
		if (panelMode && panelsNow() && panel >= 0) sl += " · " + trf("кадр %d из %d", panel + 1, (int)panelsNow()->size());
		float tw = G.textW(sl, 18) + 24;
		G.fillRR(W - tw - 10, H - 42, tw, 32, 16, rgba(0, 0, 0, 150));
		G.text(sl, W - 10 - tw / 2, H - 26, 18, rgba(255, 255, 255), Align::Center);
	}
}

void ReaderView::drawHud(float W, float H) {
	const Theme& t = RT();
	int n = pages();
	bool rtl = opt().rtl;
	// top bar
	G.fillRect(0, 0, W, 76, rgba(11, 12, 15, 235));
	G.circle(42, 38, 22, t.raised);
	G.line(47, 28, 37, 38, 2.5f, t.text);
	G.line(37, 38, 47, 48, 2.5f, t.text);
	std::string clock = clockText();
	int bat = batteryPercent();
	if (bat >= 0) clock += " · " + std::to_string(bat) + "%";
	float cw = G.textW(clock, 15) + 20;
	G.text(clock, W - 20, 38, 15, t.muted, Align::Right);
	{
		// button for the picture settings
		const char* lbl = tr("Изображение");
		float bw = G.textW(lbl, 14) + 8 + 22 + 10 + 16;
		float bx = W - 20 - cw - bw;
		G.fillRR(bx, 20, bw, 36, 18, t.raised);
		keyCap("−", bx + 8, 38, t, 22);
		G.text(lbl, bx + 8 + 22 + 10, 38, 14, t.text);
		cw += bw + 12;
	}
	G.text(G.fit(s->title, 18, W - 98 - cw), 78, 28, 18, t.text);
	std::string gname = loc.gi >= 0 && loc.gi < (int)s->groups.size() ? s->groups[loc.gi].name : "";
	std::string sub = book.path == s->path ? "" : (!gname.empty() && gname != book.title ? gname + " · " : "") + book.title;
	if (!sub.empty()) G.text(G.fit(sub, 14, W - 98 - cw), 78, 52, 14, t.muted);
	// bottom panel
	pumpThumbs();
	Hud h = hudGeo(W, H);
	G.fillRect(0, h.y, W, H - h.y, rgba(11, 12, 15, 240));
	int mid = h.thumbN >> 1;
	for (int j = 0; j < h.thumbN; j++) {
		int k = j - mid, page = rtl ? index - k : index + k;
		if (page < 0 || page >= n) continue;
		float x = h.thumbX0 + j * h.thumbStep;
		auto it = thumbs.find(page);
		if (it != thumbs.end() && it->second) G.image(it->second, x, h.thumbY, h.thumbW, h.thumbH);
		else G.fillRR(x, h.thumbY, h.thumbW, h.thumbH, 4, t.raised);
		if (page == index) G.strokeRR(x - 3, h.thumbY - 3, h.thumbW + 6, h.thumbH + 6, 6, t.accent, 3);
		G.text(std::to_string(page + 1), x + h.thumbW / 2, h.thumbY + h.thumbH + 15, 13, page == index ? t.text : t.muted, Align::Center);
	}
	// slider
	float frac = n > 1 ? (float)index / (n - 1) : 1;
	G.text(rtl ? std::to_string(n) : "1", 20, h.sliderY, 14, t.muted);
	G.text(rtl ? "1" : std::to_string(n), W - 20, h.sliderY, 14, t.muted, Align::Right);
	G.fillRR(h.sliderX, h.sliderY - 4, h.sliderW, 8, 4, t.track);
	float fw = h.sliderW * frac;
	if (fw > 1) G.fillRR(rtl ? h.sliderX + h.sliderW - fw : h.sliderX, h.sliderY - 4, fw, 8, 4, t.accent);
	for (int m : marksOf(book.path)) {
		float mf = n > 1 ? (float)m / (n - 1) : 0;
		float mx = h.sliderX + h.sliderW * (rtl ? 1 - mf : mf);
		G.fillRR(mx - 2, h.sliderY - 10, 4, 20, 2, t.text);
	}
	float kx = h.sliderX + h.sliderW * (rtl ? 1 - frac : frac);
	G.circle(kx, h.sliderY, 11, hex("#f2f0ea"));
	// page number
	std::string num = std::to_string(index + 1);
	int mins = minutesLeft();
	std::string rest = trf(" из %d", n) + (mins ? " · " + trf("осталось около %d мин", mins) : "");
	float nw = G.textW(num, 26), rw = G.textW(rest, 16);
	G.text(num, (W - nw - rw) / 2, h.numY, 26, t.text);
	G.text(rest, (W - nw - rw) / 2 + nw, h.numY + 3, 16, t.muted);
	// quick buttons
	auto q = quick();
	for (size_t i = 0; i < q.size(); i++) {
		float x = 20 + i * (h.quickW + 8);
		G.fillRR(x, h.quickY, h.quickW, QUICK_H, 12, q[i].on ? t.accent : t.raised);
		if ((int)i == focus) G.strokeRR(x - 3, h.quickY - 3, h.quickW + 6, QUICK_H + 6, 14, t.text, 3);
		Color col = q[i].on ? t.on : t.text;
		drawIcon(q[i].icon, x + h.quickW / 2, h.quickY + 22, col);
		G.text(G.fit(q[i].label, 13, h.quickW - 6), x + h.quickW / 2, h.quickY + 48, 13, col, Align::Center);
	}
}
