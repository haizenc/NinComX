#include "i18n.h"
#include "views.h"
#include "bookfont.h"
#include <algorithm>
#include <cmath>

namespace {
enum class RowKind { Toggle, Choice, Slider, Theme, Action };
struct Row {
	const char* title;
	const char* desc;
	RowKind kind;
	std::function<std::string()> text; // choice
	std::function<double()> value;     // toggle (0/1), slider (0..1)
	std::function<void(int)> step;
	std::function<void(double)> set = nullptr; // slider: tapped at fraction 0..1
};

/** Slider -1..1 stored under key, shown as -100..+100. */
Row signedSlider(const char* title, const char* desc, const char* key) {
	return {title, desc, RowKind::Slider,
	        [key] {
		        long v = std::lround(dget(key, 0.0) * 100);
		        return (v > 0 ? "+" : "") + std::to_string(v);
	        },
	        [key] { return (std::clamp(dget(key, 0.0), -1.0, 1.0) + 1) / 2; },
	        [key](int d) { S[key] = std::clamp(std::round((dget(key, 0.0) + d * 0.1) * 10) / 10, -1.0, 1.0); },
	        [key](double f) { S[key] = std::clamp(std::round((f * 2 - 1) * 10) / 10, -1.0, 1.0); }};
}

const char* SPREADS[] = {"rotate", "split", "off"};
const char* SPREAD_NAMES[] = {"поворачивать экран", "делить на две страницы", "не трогать"};
int spreadIndex() {
	std::string v = sget("spreads", "rotate");
	for (int i = 0; i < 3; i++)
		if (v == SPREADS[i]) return i;
	return 0;
}
const char* SHARP_NAMES[] = {"выключена", "слабая", "сильная"};
const double LINES[] = {1.25, 1.4, 1.55, 1.75};
const char* LINE_NAMES[] = {"плотный", "обычный", "свободный", "очень свободный"};
int lineIndex() {
	double v = dget("bk_line", 1.4);
	int best = 1;
	for (int i = 0; i < 4; i++)
		if (std::fabs(LINES[i] - v) < std::fabs(LINES[best] - v)) best = i;
	return best;
}
const char* MARGIN_NAMES[] = {"узкие", "средние", "широкие"};
const char* BGS[] = {"paper", "sepia", "gray", "night"};
const char* BG_NAMES[] = {"бумага", "сепия", "серый", "ночь"};
int bgIndex() {
	std::string v = sget("bk_theme", "paper");
	for (int i = 0; i < 4; i++)
		if (v == BGS[i]) return i;
	return 0;
}

void flip(const char* k, bool def) {
	S[k] = !bget(k, def);
}

const char* FITS[] = {"page", "width", "strip"};
const char* FIT_NAMES[] = {"страница целиком", "по ширине", "лента (вебтун)"};

int fitIndex() {
	std::string f = sget("fit", "page");
	for (int i = 0; i < 3; i++)
		if (f == FITS[i]) return i;
	return 0;
}

int themeIndex() {
	std::string t = sget("theme", "dark");
	for (int i = 0; i < 4; i++)
		if (t == THEME_IDS[i]) return i;
	return 0;
}

struct Cat {
	const char* name;
	std::vector<Row> rows;
};

std::vector<Cat>& cats() {
	static std::vector<Cat> c = {
	    {"Чтение",
	     {
	         {"Направление чтения по умолчанию", "В панели читалки можно задать своё для каждой серии", RowKind::Choice,
	          [] { return std::string(tr(bget("rtl", true) ? "справа налево" : "слева направо")); }, nullptr, [](int) { flip("rtl", true); }},
	         {"Масштаб по умолчанию", "Как страница вписывается в экран", RowKind::Choice, [] { return std::string(tr(FIT_NAMES[fitIndex()])); }, nullptr,
	          [](int d) { S["fit"] = FITS[(fitIndex() + d + 3) % 3]; }},
	         {"Обрезка полей", "Убирает белые края скана, страница становится крупнее", RowKind::Toggle, nullptr,
	          [] { return bget("crop", true) ? 1.0 : 0.0; }, [](int) { flip("crop", true); }},
	         {"Развороты", "Широкая страница: повернуть экран или показать по половинкам", RowKind::Choice,
	          [] { return std::string(tr(SPREAD_NAMES[spreadIndex()])); }, nullptr, [](int d) { S["spreads"] = SPREADS[(spreadIndex() + d + 3) % 3]; }},
	         {"Управление одной рукой", "Вертикальный хват: листать всеми кнопками нижнего Joy-Con", RowKind::Toggle, nullptr,
	          [] { return bget("oneHand", false) ? 1.0 : 0.0; }, [](int) { flip("oneHand", false); }},
	         {"Переход к следующей главе", "В конце главы открывать следующую без вопроса", RowKind::Toggle, nullptr,
	          [] { return bget("autoNext", true) ? 1.0 : 0.0; }, [](int) { flip("autoNext", true); }},
	     }},
	    {"Экран и тема",
	     {
	         {"Язык / Language", "Язык интерфейса и страницы загрузки", RowKind::Choice,
	          [] {
		          std::string l = sget("lang", "auto");
		          return std::string(l == "en" ? "English" : l == "ru" ? tr("русский") : tr("как в системе"));
	          },
	          nullptr,
	          [](int d) {
		          static const char* L[] = {"auto", "ru", "en"};
		          std::string l = sget("lang", "auto");
		          int i = l == "ru" ? 1 : l == "en" ? 2 : 0;
		          S["lang"] = L[(i + d + 3) % 3];
		          refreshLang();
	          }},
	         {"Тема оформления", "Меняет меню и панели. Страница комикса всегда на чёрном фоне", RowKind::Theme, nullptr, nullptr,
	          [](int d) { S["theme"] = THEME_IDS[(themeIndex() + d + 4) % 4]; }},
	         {"Ночной режим", "Затемнение и тёплый оттенок поверх страницы", RowKind::Toggle, nullptr, [] { return bget("night", false) ? 1.0 : 0.0; },
	          [](int) { flip("night", false); }},
	         {"Тёплый оттенок", "Работает вместе с ночным режимом", RowKind::Slider,
	          [] { return std::to_string((int)std::lround(std::clamp(dget("warmth", 0.5), 0.0, 1.0) * 100)) + "%"; },
	          [] { return std::clamp(dget("warmth", 0.5), 0.0, 1.0); },
	          [](int d) { S["warmth"] = std::clamp(std::round((dget("warmth", 0.5) + d * 0.1) * 10) / 10, 0.0, 1.0); },
	          [](double f) { S["warmth"] = std::clamp(std::round(f * 10) / 10, 0.0, 1.0); }},
	         {"Ориентация экрана", "Кнопка Y поворачивает экран в любой момент", RowKind::Choice,
	          [] {
		          static const char* n[] = {"горизонтально", "вертикально, правый край вверх", "вертикально, левый край вверх"};
		          return std::string(tr(n[std::clamp(iget("rotation", 0), 0, 2)]));
	          },
	          nullptr, [](int) { app::cycleRotation(); }},
	     }},
	    {"Изображение",
	     {
	         signedSlider("Яркость", "Светлее или темнее страницы", "bright"),
	         signedSlider("Контраст", "Бледный скан станет чётче, слишком тёмный — мягче", "contrast"),
	         {"Резкость", "Подчёркивает линии и мелкий текст", RowKind::Choice, [] { return std::string(tr(SHARP_NAMES[std::clamp(iget("sharpen", 0), 0, 2)])); },
	          nullptr, [](int d) { S["sharpen"] = (std::clamp(iget("sharpen", 0), 0, 2) + d + 3) % 3; }},
	         {"Фон под цвет страницы", "Поля вокруг страницы того же цвета, что её края, а не чёрные", RowKind::Toggle, nullptr,
	          [] { return bget("smartBg", true) ? 1.0 : 0.0; }, [](int) { flip("smartBg", true); }},
	         {"Сбросить", "Яркость и контраст по нулям, резкость выключена", RowKind::Action, [] { return std::string(tr("Сбросить")); }, nullptr,
	          [](int) {
		          S["bright"] = 0.0;
		          S["contrast"] = 0.0;
		          S["sharpen"] = 0;
		          app::toast(tr("Изображение сброшено"));
	          }},
	     }},
	    {"Книги",
	     {
	         {"Шрифт", "Свои шрифты .ttf/.otf можно положить в /switch/nincomx/fonts", RowKind::Choice,
	          [] {
		          const FontFamily& f = BF.families()[BF.familyIndex(sget("bk_font", "ptserif"))];
		          return f.user ? f.name + " " + tr("(свой)") : f.name;
	          },
	          nullptr, [](int d) { nextBookFont(d); }},
	         {"Размер шрифта", "Кнопки «Меньше» и «Больше» есть и в панели читалки", RowKind::Slider,
	          [] { return std::to_string(std::clamp(iget("bk_px", 26), 16, 48)); }, [] { return (std::clamp(iget("bk_px", 26), 16, 48) - 16) / 32.0; },
	          [](int d) { S["bk_px"] = std::clamp(iget("bk_px", 26) + d * 2, 16, 48); },
	          [](double f) { S["bk_px"] = 16 + (int)std::lround(f * 16) * 2; }},
	         {"Межстрочный интервал", "Расстояние между строками", RowKind::Choice,
	          [] { return std::string(tr(LINE_NAMES[lineIndex()])); }, nullptr, [](int d) { S["bk_line"] = LINES[(lineIndex() + d + 4) % 4]; }},
	         {"Поля", "Отступы слева и справа от текста", RowKind::Choice,
	          [] { return std::string(tr(MARGIN_NAMES[std::clamp(iget("bk_margin", 1), 0, 2)])); }, nullptr,
	          [](int d) { S["bk_margin"] = (std::clamp(iget("bk_margin", 1), 0, 2) + d + 3) % 3; }},
	         {"Выравнивание по ширине", "Ровный правый край, как в бумажной книге", RowKind::Toggle, nullptr,
	          [] { return bget("bk_justify", true) ? 1.0 : 0.0; }, [](int) { flip("bk_justify", true); }},
	         {"Переносы слов", "Русские и английские переносы по слогам", RowKind::Toggle, nullptr,
	          [] { return bget("bk_hyphen", true) ? 1.0 : 0.0; }, [](int) { flip("bk_hyphen", true); }},
	         {"Абзацы", "Как отделять абзацы друг от друга", RowKind::Choice,
	          [] { return std::string(tr(sget("bk_para", "indent") == "indent" ? "отступ первой строки" : "интервал между абзацами")); }, nullptr,
	          [](int) { S["bk_para"] = sget("bk_para", "indent") == "indent" ? "gap" : "indent"; }},
	         {"Фон страницы", "Цвет бумаги и текста в книгах", RowKind::Choice,
	          [] { return std::string(tr(BG_NAMES[bgIndex()])); }, nullptr, [](int d) { S["bk_theme"] = BGS[(bgIndex() + d + 4) % 4]; }},
	     }},
	};
	return c;
}

constexpr float THEME_ROW_H = 208, ROW_H = 68;
float rowH(const Row& r) { return r.kind == RowKind::Theme ? THEME_ROW_H : ROW_H; }
} // namespace

SettingsView::Geo SettingsView::geo(float W) {
	bool wide = W >= 1000;
	if (wide) return {true, 32 + 240 + 24, HEADER_H + 24, W - 32 - 296};
	return {false, 24, HEADER_H + 12 + 44 + 16, W - 48};
}

void SettingsView::draw(float W, float H) {
	const Theme& t = T();
	Geo g = geo(W);
	header(W, tr("Настройки"), std::string("NinComX ") + appVersion());
	auto& cs = cats();
	for (size_t i = 0; i < cs.size(); i++) {
		bool on = (int)i == cat;
		if (g.wide) {
			float y = HEADER_H + 24 + i * 52;
			if (on) {
				G.fillRR(32, y, 240, 48, 12, t.raised);
				G.fillRR(32, y + 8, 4, 32, 2, t.accent);
			}
			G.text(tr(cs[i].name), 50, y + 24, 16, on ? t.text : t.muted);
		} else {
			float tw = (W - 48 - (cs.size() - 1) * 8) / cs.size(), x = 24 + i * (tw + 8);
			G.fillRR(x, HEADER_H + 12, tw, 44, 22, on ? t.ibg : t.card);
			G.text(tr(cs[i].name), x + tw / 2, HEADER_H + 34, 15, on ? t.itx : t.muted, Align::Center);
		}
	}
	float y = g.y;
	auto& rows = cs[cat].rows;
	for (size_t i = 0; i < rows.size(); i++) {
		const Row& r = rows[i];
		float h = rowH(r);
		bool on = (int)i == sel;
		G.fillRR(g.x, y, g.w, h - 8, 12, on ? t.raised : t.card);
		if (on) G.strokeRR(g.x, y, g.w, h - 8, 12, t.accent, 2);
		std::string choice = r.kind == RowKind::Choice ? "‹ " + r.text() + " ›" : r.kind == RowKind::Action ? r.text() : "";
		float rightW = r.kind == RowKind::Theme ? 0 : r.kind == RowKind::Toggle ? 72 : r.kind == RowKind::Slider ? 250 : std::min(g.w * 0.5f, G.textW(choice, 16) + 20);
		G.text(G.fit(tr(r.title), 17, g.w - 40 - rightW), g.x + 20, y + 22, 17, t.text);
		G.text(G.fit(tr(r.desc), 14, g.w - 40 - rightW), g.x + 20, y + 44, 14, t.muted);
		float cy = y + 30, rx = g.x + g.w - 20;
		if (r.kind == RowKind::Toggle) {
			bool v = r.value() > 0.5;
			G.fillRR(rx - 52, cy - 15, 52, 30, 15, v ? t.accent : t.track);
			G.fillRR(v ? rx - 27 : rx - 49, cy - 12, 24, 24, 12, v ? t.on : t.muted);
		} else if (r.kind == RowKind::Choice) {
			G.text(G.fit(choice, 16, g.w * 0.5f), rx, cy, 16, t.text, Align::Right);
		} else if (r.kind == RowKind::Action) {
			float bw = G.textW(choice, 15) + 32;
			G.fillRR(rx - bw, cy - 17, bw, 34, 17, on ? t.accent : t.track);
			G.text(choice, rx - bw / 2, cy, 15, on ? t.on : t.text, Align::Center);
		} else if (r.kind == RowKind::Slider) {
			float f = (float)r.value();
			G.text(r.text(), rx, cy, 15, t.text, Align::Right);
			G.fillRR(rx - 60 - 160, cy - 3, 160, 6, 3, t.track);
			if (f > 0) G.fillRR(rx - 60 - 160, cy - 3, 160 * f, 6, 3, t.accent);
		} else {
			float gap = g.wide ? 20 : 10, sw = (g.w - 40 - gap * 3) / 4;
			int cur = themeIndex();
			for (int k = 0; k < 4; k++) {
				const Theme& th = themeById(THEME_IDS[k]);
				float sx = g.x + 20 + k * (sw + gap), sy = y + 66;
				G.fillRR(sx, sy, sw, 92, 10, th.bg);
				G.strokeRR(sx, sy, sw, 92, 10, k == cur ? t.accent : t.track, k == cur ? 3 : 1);
				G.fillRR(sx + 8, sy + 8, sw - 16, 14, 4, th.bar);
				G.fillRR(sx + 8, sy + 28, sw - 16, 18, 5, th.card);
				G.strokeRR(sx + 8, sy + 28, sw - 16, 18, 5, th.accent, 2);
				G.fillRR(sx + 8, sy + 72, std::min(60.f, sw * 0.45f), 6, 3, th.text);
				G.fillRR(sx + sw - 8 - 30, sy + 68, 30, 12, 6, th.accent);
				G.text(G.fit(tr(THEME_NAMES[k]), 14, sw), sx, sy + 110, 14, k == cur ? t.text : t.muted);
			}
		}
		y += h;
	}
	footer(W, H, {{"A", tr("Изменить")}, {"L / R", tr("Раздел")}, {"B", tr("Назад")}});
}

void SettingsView::change(int dir) {
	Row& r = cats()[cat].rows[sel];
	if (r.kind == RowKind::Action && dir < 0) return;
	r.step(r.kind == RowKind::Toggle || r.kind == RowKind::Action ? 1 : dir);
	saveState();
}

void SettingsView::key(Key k) {
	auto& cs = cats();
	int n = (int)cs[cat].rows.size();
	if (k == Key::B) {
		saveStateNow();
		return app::pop();
	}
	if (k == Key::L || k == Key::R) {
		cat = (cat + (k == Key::R ? 1 : (int)cs.size() - 1)) % (int)cs.size();
		sel = 0;
	} else if (k == Key::Up) sel = std::max(0, sel - 1);
	else if (k == Key::Down) sel = std::min(n - 1, sel + 1);
	else if (k == Key::A || k == Key::Right) change(1);
	else if (k == Key::Left) change(-1);
}

void SettingsView::tap(float x, float y) {
	float W = app::width(), H = app::height();
	Geo g = geo(W);
	auto& cs = cats();
	if (y > H - FOOTER_H || y < HEADER_H) return;
	if (g.wide && x < 32 + 240) {
		int i = (int)std::floor((y - HEADER_H - 24) / 52);
		if (y >= HEADER_H + 24 && i >= 0 && i < (int)cs.size()) cat = i, sel = 0;
		return;
	}
	if (!g.wide && y >= HEADER_H + 12 && y <= HEADER_H + 56) {
		int i = (int)std::floor((x - 24) / ((W - 48) / cs.size()));
		if (i >= 0 && i < (int)cs.size()) cat = i, sel = 0;
		return;
	}
	float ry = g.y;
	auto& rows = cs[cat].rows;
	for (size_t i = 0; i < rows.size(); i++) {
		float h = rowH(rows[i]);
		if (y >= ry && y < ry + h && x >= g.x && x <= g.x + g.w) {
			sel = (int)i;
			const Row& r = rows[i];
			if (r.kind == RowKind::Theme) {
				float gap = g.wide ? 20 : 10, sw = (g.w - 40 - gap * 3) / 4;
				int k = (int)std::floor((x - g.x - 20 + gap / 2) / (sw + gap));
				if (y > ry + 56 && k >= 0 && k < 4) {
					S["theme"] = THEME_IDS[k];
					saveState();
				}
			} else if (r.kind == RowKind::Slider) {
				float sx = g.x + g.w - 20 - 60 - 160;
				if (x >= sx - 20 && r.set) {
					r.set(std::clamp((x - sx) / 160, 0.f, 1.f));
					saveState();
				}
			} else change(1);
			return;
		}
		ry += h;
	}
}
