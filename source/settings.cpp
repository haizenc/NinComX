#include "i18n.h"
#include "views.h"
#include "bookfont.h"
#include "platform.h"
#include <algorithm>
#include <cmath>

namespace {
enum class RowKind { Toggle, Choice, Slider, Theme, Skin, Action };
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


// ---------- book layout presets ----------

const char* PRESET_KEYS[] = {"bk_font", "bk_px", "bk_line", "bk_margin", "bk_justify", "bk_hyphen", "bk_para", "bk_theme", "bk_hue", "bk_lum", "bk_grain", "night", "warmth"};

json& presets() {
	if (!S["bk_presets"].is_array()) {
		// a few to start with; they can be deleted like the user's own
		S["bk_presets"] = json::array({
		    {{"name", "Дневной"}, {"v", {{"bk_font", "ptserif"}, {"bk_px", 26}, {"bk_line", 1.4}, {"bk_margin", 1}, {"bk_theme", "paper"}, {"night", false}}}},
		    {{"name", "Вечерний"}, {"v", {{"bk_font", "ptserif"}, {"bk_px", 26}, {"bk_line", 1.4}, {"bk_margin", 1}, {"bk_theme", "darksepia"}, {"night", false}}}},
		    {{"name", "Ночной"}, {"v", {{"bk_font", "ptsans"}, {"bk_px", 26}, {"bk_line", 1.55}, {"bk_margin", 1}, {"bk_theme", "oled"}, {"night", true}, {"warmth", 0.6}}}},
		    {{"name", "Крупный"}, {"v", {{"bk_font", "ptsans"}, {"bk_px", 36}, {"bk_line", 1.55}, {"bk_margin", 0}, {"bk_theme", "cream"}, {"night", false}}}},
		});
	}
	return S["bk_presets"];
}

/** Index of the preset that matches the current settings, or -1. */
int presetNow() {
	json& p = presets();
	for (size_t i = 0; i < p.size(); i++) {
		if (!p[i].is_object() || !p[i]["v"].is_object()) continue;
		bool same = true;
		for (auto it = p[i]["v"].begin(); it != p[i]["v"].end() && same; ++it) {
			if (!S.contains(it.key())) {
				same = false;
				break;
			}
			const json& a = S[it.key()];
			const json& b = it.value();
			if (a.is_number() && b.is_number()) same = std::fabs(a.get<double>() - b.get<double>()) < 1e-6;
			else same = a == b;
		}
		if (same) return (int)i;
	}
	return -1;
}

void applyPreset(int i) {
	json& p = presets();
	if (i < 0 || i >= (int)p.size() || !p[i]["v"].is_object()) return;
	for (auto it = p[i]["v"].begin(); it != p[i]["v"].end(); ++it) S[it.key()] = it.value();
	app::toast(trf("Пресет «%s»", tr(p[i].value("name", std::string("?")).c_str())));
}

void savePreset() {
	std::string name;
	int cur = presetNow();
	std::string def = cur >= 0 ? presets()[cur].value("name", std::string()) : "";
	if (!keyboardInput(def, tr("Сохранить"), tr("Название пресета"), 40, name) || name.empty()) return;
	json v = json::object();
	for (const char* k : PRESET_KEYS)
		if (S.contains(k)) v[k] = S[k];
	json& p = presets();
	for (auto& e : p)
		if (e.value("name", std::string()) == name) {
			e["v"] = v;
			app::toast(trf("Пресет «%s» обновлён", name.c_str()));
			return;
		}
	p.push_back({{"name", name}, {"v", v}});
	app::toast(trf("Пресет «%s» сохранён", name.c_str()));
}

void deletePreset() {
	int cur = presetNow();
	if (cur < 0) return app::toast(tr("Текущие настройки не совпадают ни с одним пресетом"));
	json& p = presets();
	std::string name = p[cur].value("name", std::string());
	p.erase(p.begin() + cur);
	app::toast(trf("Пресет «%s» удалён", tr(name.c_str())));
}

const int AUTO_SECS[] = {5, 8, 10, 15, 20, 30, 45, 60, 90, 120};
int autoIndex(const char* key, int def) {
	int v = iget(key, def), best = 0;
	for (int i = 0; i < 10; i++)
		if (std::abs(AUTO_SECS[i] - v) < std::abs(AUTO_SECS[best] - v)) best = i;
	return best;
}
Row autoToggle() {
	return {"Автолистание", "Страницы перелистываются сами, пока открыта читалка", RowKind::Toggle, nullptr, [] { return gAutoTurn ? 1.0 : 0.0; },
	        [](int) {
		        gAutoTurn = !gAutoTurn;
		        app::toast(tr(gAutoTurn ? "Автолистание включено" : "Автолистание выключено"));
	        }};
}
Row autoInterval(const char* key, const char* title, const char* desc) {
	return {title, desc, RowKind::Choice, [key] { return trf("%d с", AUTO_SECS[autoIndex(key, 20)]); }, nullptr,
	        [key](int d) { S[key] = AUTO_SECS[std::clamp(autoIndex(key, 20) + d, 0, 9)]; }};
}

struct Cat {
	const char* name;
	std::vector<Row> rows;
};

std::vector<Cat>& cats() {
	static std::vector<Cat> c = {
	    {"Чтение",
	     {
	         {"Цель на день", "Сколько страниц читать в день; видно в статистике", RowKind::Choice,
	          [] {
		          int g = iget("goal", 0);
		          return g ? trf("%d стр.", g) : std::string(tr("нет"));
	          },
	          nullptr,
	          [](int d) {
		          static const int G[] = {0, 10, 20, 30, 50, 75, 100, 150, 200, 300};
		          int g = iget("goal", 0), i = 0;
		          for (int k = 0; k < 10; k++)
			          if (G[k] <= g) i = k;
		          S["goal"] = G[(i + d + 10) % 10];
	          }},
	         {"Вибрация при перелистывании", "Каждый вариант сразу пробуется — выберите тот, что приятнее", RowKind::Choice,
	          [] {
		          int r = iget("rumble", -1);
		          return std::string(tr(r < 0 ? "выключена" : rumblePatternName(r)));
	          },
	          nullptr,
	          [](int d) {
		          int n = rumblePatternCount(), r = iget("rumble", -1) + 1; // 0 = off
		          r = (r + d + n + 1) % (n + 1);
		          S["rumble"] = r - 1;
		          if (r > 0) rumblePlay(r - 1, (float)std::clamp(dget("rumbleStr", 0.6), 0.1, 1.0));
	          }},
	         {"Сила вибрации", "Насколько ощутима вибрация при перелистывании", RowKind::Slider,
	          [] { return std::to_string((int)std::lround(std::clamp(dget("rumbleStr", 0.6), 0.1, 1.0) * 100)) + "%"; },
	          [] { return (std::clamp(dget("rumbleStr", 0.6), 0.1, 1.0) - 0.1) / 0.9; },
	          [](int d) {
		          S["rumbleStr"] = std::clamp(std::round((dget("rumbleStr", 0.6) + d * 0.1) * 10) / 10, 0.1, 1.0);
		          rumblePlay(std::max(0, iget("rumble", 0)), (float)dget("rumbleStr", 0.6));
	          },
	          [](double f) {
		          S["rumbleStr"] = std::clamp(std::round((0.1 + f * 0.9) * 10) / 10, 0.1, 1.0);
		          rumblePlay(std::max(0, iget("rumble", 0)), (float)dget("rumbleStr", 0.6));
	          }},
	         autoInterval("auto_s", "Автолистание: интервал", "Сколько секунд на страницу; в ленте — на один экран"),
	         {"Направление чтения по умолчанию", "В панели читалки можно задать своё для каждой серии", RowKind::Choice,
	          [] { return std::string(tr(bget("rtl", true) ? "справа налево" : "слева направо")); }, nullptr, [](int) { flip("rtl", true); }},
	         {"Масштаб по умолчанию", "Как страница вписывается в экран", RowKind::Choice, [] { return std::string(tr(FIT_NAMES[fitIndex()])); }, nullptr,
	          [](int d) { S["fit"] = FITS[(fitIndex() + d + 3) % 3]; }},
	         {"Две страницы рядом", "В горизонтальном положении показывать разворот из двух страниц", RowKind::Toggle, nullptr,
	          [] { return bget("dual", false) ? 1.0 : 0.0; }, [](int) { flip("dual", false); }},
	         {"Обложка отдельно", "С двумя страницами рядом первая страница показывается одна", RowKind::Toggle, nullptr,
	          [] { return bget("dualCover", true) ? 1.0 : 0.0; }, [](int) { flip("dualCover", true); }},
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
	         {"Оформление", "Как выглядят главная, комиксы и книги. Окна чтения остаются прежними", RowKind::Skin, nullptr, nullptr,
	          [](int d) { setSkin(skinId() + d); }},
	         {"Тема оформления", "Меняет меню и панели. С другим оформлением действует только в окнах чтения", RowKind::Theme, nullptr, nullptr,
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
	         autoInterval("bk_auto_s", "Автолистание: интервал", "Сколько секунд на страницу книги"),
	         {"Пресет", "Сохранённый набор оформления: шрифт, размер, поля, фон", RowKind::Choice,
	          [] {
		          int i = presetNow();
		          return i >= 0 ? std::string(tr(presets()[i].value("name", std::string()).c_str())) : std::string(tr("свои настройки"));
	          },
	          nullptr,
	          [](int d) {
		          int n = (int)presets().size();
		          if (!n) return;
		          int i = presetNow();
		          applyPreset(i < 0 ? (d > 0 ? 0 : n - 1) : (i + d + n) % n);
	          }},
	         {"Сохранить пресет", "Запомнить текущее оформление под своим названием", RowKind::Action, [] { return std::string(tr("Сохранить")); },
	          nullptr, [](int) { savePreset(); }},
	         {"Удалить пресет", "Удаляет пресет, выбранный сейчас", RowKind::Action, [] { return std::string(tr("Удалить")); }, nullptr,
	          [](int) { deletePreset(); }},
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
	          [] { return std::string(tr(bookThemeName(bookThemeIndex()))); }, nullptr,
	          [](int d) { S["bk_theme"] = bookThemeId((bookThemeIndex() + d + bookThemeCount()) % bookThemeCount()); }},
	         {"Свой цвет: оттенок", "Выбирает «свой цвет» фона страницы", RowKind::Slider,
	          [] { return std::to_string((int)std::lround(std::clamp(dget("bk_hue", 0.11), 0.0, 1.0) * 360)) + "°"; },
	          [] { return std::clamp(dget("bk_hue", 0.11), 0.0, 1.0); },
	          [](int d) {
		          S["bk_hue"] = std::fmod(std::clamp(dget("bk_hue", 0.11), 0.0, 1.0) + d * 0.025 + 1.0, 1.0);
		          S["bk_theme"] = "custom";
	          },
	          [](double f) {
		          S["bk_hue"] = std::clamp(f, 0.0, 1.0);
		          S["bk_theme"] = "custom";
	          }},
	         {"Свой цвет: яркость", "Светлый фон с тёмным текстом или тёмный со светлым", RowKind::Slider,
	          [] { return std::to_string((int)std::lround(std::clamp(dget("bk_lum", 0.9), 0.0, 1.0) * 100)) + "%"; },
	          [] { return std::clamp(dget("bk_lum", 0.9), 0.0, 1.0); },
	          [](int d) {
		          S["bk_lum"] = std::clamp(std::round((dget("bk_lum", 0.9) + d * 0.05) * 20) / 20, 0.0, 1.0);
		          S["bk_theme"] = "custom";
	          },
	          [](double f) {
		          S["bk_lum"] = std::clamp(std::round(f * 20) / 20, 0.0, 1.0);
		          S["bk_theme"] = "custom";
	          }},
	         {"Текстура бумаги", "Лёгкое зерно поверх цвета страницы", RowKind::Toggle, nullptr, [] { return bget("bk_grain", false) ? 1.0 : 0.0; },
	          [](int) { flip("bk_grain", false); }},
	     }},
	};
	return c;
}

constexpr float THEME_ROW_H = 208, ROW_H = 68;
constexpr int CAT_IMAGE_IDX = 2, CAT_BOOKS_IDX = 3;
float rowH(const Row& r) { return r.kind == RowKind::Theme || r.kind == RowKind::Skin ? THEME_ROW_H : ROW_H; }

/** A small picture of a look for the settings. */
void skinPreview(int k, float x, float y, float w, float h) {
	auto R = [&](float a, float b, float c, float d, const char* col, float rad = 0) { G.fillRR(x + a * w, y + b * h, c * w, d * h, rad, hex(col)); };
	if (k == SKIN_CLASSIC) {
		const Theme& t = themeById(sget("theme", "dark"));
		G.fillRR(x, y, w, h, 8, t.bg);
		G.fillRR(x + 6, y + 6, w - 12, 10, 3, t.bar);
		G.fillRR(x + 6, y + 22, w - 12, 16, 4, t.card);
		for (int i = 0; i < 5; i++) G.fillRR(x + 6 + i * (w - 10) / 5, y + 46, (w - 10) / 5 - 4, h - 54, 2, i == 0 ? t.accent : t.raised);
	} else if (k == SKIN_SHELF) {
		G.fillRR(x, y, w, h, 8, hex("#12352c"));
		R(0.08f, 0.14f, 0.17f, 0.32f, "#e9583a"), R(0.34f, 0.22f, 0.14f, 0.24f, "#d8dfe6");
		R(0, 0.46f, 1, 0.06f, "#b9783f"), R(0, 0.9f, 1, 0.06f, "#b9783f");
		static const char* c[] = {"#e9583a", "#f0c14d", "#5b4a9a", "#a9c7d6", "#dd7f9b", "#3d6b8c", "#f3f1e8", "#7b2b3a", "#8cc3a4"};
		for (int i = 0; i < 9; i++) R(0.07f + i * 0.095f, 0.62f + (i * 5 % 3) * 0.03f, 0.08f, 0.28f - (i * 5 % 3) * 0.03f, c[i]);
	} else if (k == SKIN_CINEMA) {
		G.fillRR(x, y, w, h, 8, hex("#0c0d12"));
		G.grad(x + w * 0.4f, y + 3, w * 0.6f - 3, h * 0.55f, hex("#0c0d12"), hex("#6a4fa8"), hex("#3a2a66"), hex("#0c0d12"));
		R(0.14f, 0.16f, 0.36f, 0.12f, "#ffffff", 2), R(0.14f, 0.38f, 0.2f, 0.13f, "#6fd6ff", 3);
		static const char* c[] = {"#c94f7c", "#f4c02e", "#1f5674", "#2f7d56"};
		for (int i = 0; i < 4; i++) R(0.14f + i * 0.21f, 0.64f, 0.18f, 0.24f, c[i], 3);
	} else if (k == SKIN_METRO) {
		G.fillRR(x, y, w, h, 8, hex("#ffffff"));
		float cx = x + w * 0.5f, cy = y + h * 0.5f;
		G.path({{cx, cy}, {x + w * 0.32f, y + h * 0.22f}, {x + w * 0.06f, y + h * 0.22f}}, 5, hex("#0b6bb8"));
		G.path({{cx, cy}, {x + w * 0.68f, y + h * 0.22f}, {x + w * 0.94f, y + h * 0.22f}}, 5, hex("#d8232a"));
		G.path({{cx, cy}, {x + w * 0.32f, y + h * 0.78f}, {x + w * 0.06f, y + h * 0.78f}}, 5, hex("#8a4799"));
		G.path({{cx, cy}, {x + w * 0.68f, y + h * 0.78f}, {x + w * 0.94f, y + h * 0.78f}}, 5, hex("#00834f"));
		G.circle(cx, cy, h * 0.2f, hex("#85552f")), G.circle(cx, cy, h * 0.13f, hex("#ffffff"));
		for (float a : {0.14f, 0.82f})
			for (float b : {0.22f, 0.78f}) G.circle(x + w * a, y + h * b, 5, hex("#15171c")), G.circle(x + w * a, y + h * b, 2.5f, hex("#ffffff"));
	} else {
		G.fillRR(x, y, w, h, 8, hex("#140d26"));
		R(0.06f, 0.1f, 0.3f, 0.56f, "#f5efff"), R(0.08f, 0.13f, 0.26f, 0.5f, "#2a1d4e"), R(0.42f, 0.1f, 0.52f, 0.56f, "#f5efff"), R(0.44f, 0.13f, 0.48f, 0.5f, "#2a1d4e");
		R(0.14f, 0.2f, 0.14f, 0.16f, "#ffd2a6"), R(0.12f, 0.38f, 0.18f, 0.14f, "#e2475f");
		for (int i = 0; i < 3; i++) R(0.49f, 0.2f + i * 0.14f, 0.36f - i * 0.08f, 0.07f, i ? "#b9f24a" : "#ffd94f");
		R(0.06f, 0.76f, 0.88f, 0.14f, "#f5efff"), R(0.08f, 0.79f, 0.84f, 0.08f, "#2a1d4e");
	}
}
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
	auto& rows = cs[cat].rows;
	// long sections scroll: keep the chosen row on the screen
	{
		float top = 0, total = 0, viewH = H - FOOTER_H - g.y - 8;
		for (size_t i = 0; i < rows.size(); i++) {
			if ((int)i == sel) top = total;
			total += rowH(rows[i]);
		}
		float selH = sel < (int)rows.size() ? rowH(rows[sel]) : 0;
		if (top < scroll) scroll = top;
		if (top + selH > scroll + viewH) scroll = top + selH - viewH;
		scroll = std::clamp(scroll, 0.f, std::max(0.f, total - viewH));
		maxScroll = std::max(0.f, total - viewH);
	}
	G.clip(0, g.y - 6, W, H - FOOTER_H - g.y + 6);
	float y = g.y - scroll;
	for (size_t i = 0; i < rows.size(); i++) {
		const Row& r = rows[i];
		float h = rowH(r);
		bool on = (int)i == sel;
		if (y + h < g.y - 10 || y > H) {
			y += h;
			continue;
		}
		G.fillRR(g.x, y, g.w, h - 8, 12, on ? t.raised : t.card);
		if (on) G.strokeRR(g.x, y, g.w, h - 8, 12, t.accent, 2);
		std::string choice = r.kind == RowKind::Choice ? "‹ " + r.text() + " ›" : r.kind == RowKind::Action ? r.text() : "";
		float rightW = r.kind == RowKind::Theme || r.kind == RowKind::Skin ? 0 : r.kind == RowKind::Toggle ? 72 : r.kind == RowKind::Slider ? 250 : std::min(g.w * 0.5f, G.textW(choice, 16) + 20);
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
		} else if (r.kind == RowKind::Skin) {
			float gap = g.wide ? 16 : 8, sw = (g.w - 40 - gap * (SKIN_COUNT - 1)) / SKIN_COUNT;
			int cur = skinId();
			G.smooth = true;
			for (int k = 0; k < SKIN_COUNT; k++) {
				float sx = g.x + 20 + k * (sw + gap), sy = y + 66;
				skinPreview(k, sx, sy, sw, 92);
				G.strokeRR(sx, sy, sw, 92, 8, k == cur ? t.accent : t.track, k == cur ? 4 : 1);
				G.text(G.fit(tr(skinName(k)), 14, sw), sx, sy + 110, 14, k == cur ? t.text : t.muted);
			}
			G.smooth = false;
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
	G.unclip();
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
		scroll = 0;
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
		if (y >= HEADER_H + 24 && i >= 0 && i < (int)cs.size()) cat = i, sel = 0, scroll = 0;
		return;
	}
	if (!g.wide && y >= HEADER_H + 12 && y <= HEADER_H + 56) {
		int i = (int)std::floor((x - 24) / ((W - 48) / cs.size()));
		if (i >= 0 && i < (int)cs.size()) cat = i, sel = 0, scroll = 0;
		return;
	}
	float ry = g.y - scroll;
	if (y < g.y - 6) return;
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
			} else if (r.kind == RowKind::Skin) {
				float gap = g.wide ? 16 : 8, sw = (g.w - 40 - gap * (SKIN_COUNT - 1)) / SKIN_COUNT;
				int k = (int)std::floor((x - g.x - 20 + gap / 2) / (sw + gap));
				if (y > ry + 56 && k >= 0 && k < SKIN_COUNT) setSkin(k);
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

// ---------- settings over the page ----------

static Row& quickRow(const std::vector<std::pair<int, int>>& rows, const std::vector<int>& shown, int i) {
	static Row toggle = autoToggle();
	auto rc = rows[shown[i]];
	if (rc.first < 0) return toggle;
	return cats()[rc.first].rows[rc.second];
}
#define rowAt(i) quickRow(rows, shown, i)

bool gAutoTurn = false;

QuickSettingsView::QuickSettingsView(View* b, int k) : below(b), kind(k) {
	// rows of the full settings, so both screens always agree
	if (kind == BOOKS) {
		for (int i = 0; i < (int)cats()[CAT_BOOKS_IDX].rows.size(); i++)
			if (std::string(cats()[CAT_BOOKS_IDX].rows[i].title) != "Автолистание: интервал") rows.push_back({CAT_BOOKS_IDX, i});
	} else {
		for (int i = 0; i < (int)cats()[CAT_IMAGE_IDX].rows.size(); i++) rows.push_back({CAT_IMAGE_IDX, i});
		auto& rd = cats()[0].rows;
		for (int i = 0; i < (int)rd.size(); i++)
			if (std::string(rd[i].title) == "Две страницы рядом" || std::string(rd[i].title) == "Обложка отдельно") rows.push_back({0, i});
	}
	auto& screen = cats()[1].rows;
	for (int i = 0; i < (int)screen.size(); i++)
		if (std::string(screen[i].title) == "Ночной режим" || std::string(screen[i].title) == "Тёплый оттенок") rows.push_back({1, i});
	// auto page turn: the switch (only here, it lasts while the reader is open) and the interval
	rows.push_back({-1, 0});
	auto& rc = cats()[kind == BOOKS ? CAT_BOOKS_IDX : 0].rows;
	for (int i = 0; i < (int)rc.size(); i++)
		if (std::string(rc[i].title) == "Автолистание: интервал") rows.push_back({kind == BOOKS ? CAT_BOOKS_IDX : 0, i});
}

void QuickSettingsView::refresh() {
	// the sliders of the custom colour only matter when it is chosen
	bool custom = sget("bk_theme", "paper") == "custom";
	int keep = sel >= 0 && sel < (int)shown.size() ? shown[sel] : -1; // stay on the same row when others appear or go
	shown.clear();
	for (int i = 0; i < (int)rows.size(); i++) {
		if (rows[i].first < 0) {
			shown.push_back(i);
			continue;
		}
		const Row& r = cats()[rows[i].first].rows[rows[i].second];
		if (!custom && std::string(r.title).rfind("Свой цвет", 0) == 0) continue;
		if (std::string(r.title) == "Удалить пресет" && presetNow() < 0) continue;
		shown.push_back(i);
	}
	if (keep >= 0) {
		int best = -1;
		for (int k = 0; k < (int)shown.size(); k++)
			if (shown[k] <= keep) best = k;
		if (best >= 0) sel = best;
	}
	sel = std::clamp(sel, 0, std::max(0, (int)shown.size() - 1));
}


QuickSettingsView::Geo QuickSettingsView::geo(float W, float H) {
	refresh();
	Geo g;
	g.cols = W >= 1000 ? (shown.size() > 8 ? 3 : 2) : 1;
	g.perCol = ((int)shown.size() + g.cols - 1) / g.cols;
	g.rowH = 48;
	g.colW = (W - 32 - 16 * (g.cols - 1)) / g.cols;
	g.y0 = H - (52 + g.perCol * g.rowH + 40);
	return g;
}

void QuickSettingsView::rowRect(const Geo& g, int i, float& x, float& y) {
	int c = i / g.perCol, r = i % g.perCol;
	x = 16 + c * (g.colW + 16);
	y = g.y0 + 52 + r * g.rowH;
}

void QuickSettingsView::applied() {
	saveState();
	below->enter(); // the reader picks up the new settings: new layout, colours or picture
	app::invalidate();
}

void QuickSettingsView::change(int i, int dir) {
	Row& r = rowAt(i);
	if (r.kind == RowKind::Action && dir < 0) return;
	r.step(r.kind == RowKind::Toggle || r.kind == RowKind::Action ? 1 : dir);
	applied();
}

void QuickSettingsView::draw(float W, float H) {
	below->draw(W, H);
	const Theme& t = RT();
	Geo g = geo(W, H);
	G.fillRR(0, g.y0, W, H - g.y0 + 24, 18, t.bar);
	G.fillRR(W / 2 - 24, g.y0 + 8, 48, 4, 2, t.track);
	G.text(tr(kind == BOOKS ? "Оформление книги" : "Изображение"), 24, g.y0 + 32, 18, t.text);
	G.text(tr("X — все настройки"), W - 24, g.y0 + 32, 14, t.muted, Align::Right);
	for (int i = 0; i < (int)shown.size(); i++) {
		const Row& r = rowAt(i);
		float x, y;
		rowRect(g, i, x, y);
		bool on = i == sel;
		float h = g.rowH - 6, cy = y + h / 2, rx = x + g.colW - 16;
		if (on) {
			G.fillRR(x, y, g.colW, h, 10, t.raised);
			G.strokeRR(x, y, g.colW, h, 10, t.accent, 2);
		}
		float valW = g.colW * 0.5f;
		G.text(G.fit(tr(r.title), 16, g.colW - valW - 24), x + 16, cy, 16, t.text);
		if (r.kind == RowKind::Toggle) {
			bool v = r.value() > 0.5;
			G.fillRR(rx - 48, cy - 13, 48, 26, 13, v ? t.accent : t.track);
			G.fillRR(v ? rx - 24 : rx - 45, cy - 10, 20, 20, 10, v ? t.on : t.muted);
		} else if (r.kind == RowKind::Slider) {
			float f = (float)r.value(), tw = valW - 70;
			G.text(r.text(), rx, cy, 15, t.text, Align::Right);
			G.fillRR(rx - 56 - tw, cy - 3, tw, 6, 3, t.track);
			if (f > 0) G.fillRR(rx - 56 - tw, cy - 3, tw * f, 6, 3, t.accent);
			G.circle(rx - 56 - tw + tw * f, cy, 8, on ? t.accent : t.text);
		} else if (r.kind == RowKind::Action) {
			std::string b = r.text();
			float bw = G.textW(b, 15) + 32;
			G.fillRR(rx - bw, cy - 15, bw, 30, 15, on ? t.accent : t.track);
			G.text(b, rx - bw / 2, cy, 15, on ? t.on : t.text, Align::Center);
		} else {
			// ‹ value ›: the arrows are also buttons for the finger
			G.text("‹", rx - valW + 18, cy - 1, 22, on ? t.accent : t.muted, Align::Center);
			G.text("›", rx - 2, cy - 1, 22, on ? t.accent : t.muted, Align::Center);
			G.text(G.fit(r.text(), 15, valW - 50), rx - valW / 2 + 8, cy, 15, t.text, Align::Center);
		}
	}
	G.text(tr("↑↓ выбор · ←→ изменить · B закрыть"), W / 2, H - 20, 14, t.muted, Align::Center);
}

void QuickSettingsView::key(Key k) {
	Geo g = geo(app::width(), app::height());
	int n = (int)shown.size();
	if (k == Key::B || k == Key::Minus || k == Key::Plus) {
		saveStateNow();
		return app::pop();
	}
	if (k == Key::X) {
		saveStateNow();
		return app::replaceTop(new SettingsView(kind == BOOKS ? SettingsView::CAT_BOOKS : SettingsView::CAT_IMAGE));
	}
	if (k == Key::Up) sel = std::max(0, sel - 1);
	else if (k == Key::Down) sel = std::min(n - 1, sel + 1);
	else if (k == Key::L) sel = std::max(0, sel - g.perCol);
	else if (k == Key::R) sel = std::min(n - 1, sel + g.perCol);
	else if (k == Key::Left) change(sel, -1);
	else if (k == Key::Right || k == Key::A) change(sel, 1);
	app::invalidate();
}

void QuickSettingsView::tap(float x, float y) {
	float W = app::width(), H = app::height();
	Geo g = geo(W, H);
	if (y < g.y0) {
		saveStateNow();
		return app::pop(); // a tap on the page closes the sheet
	}
	for (int i = 0; i < (int)shown.size(); i++) {
		float rx0, ry0;
		rowRect(g, i, rx0, ry0);
		if (x < rx0 || x > rx0 + g.colW || y < ry0 || y > ry0 + g.rowH) continue;
		sel = i;
		Row& r = rowAt(i);
		float valW = g.colW * 0.5f, rx = rx0 + g.colW - 16;
		if (r.kind == RowKind::Slider) {
			float tw = valW - 70, sx = rx - 56 - tw;
			if (x >= sx - 16 && x <= sx + tw + 16 && r.set) {
				r.set(std::clamp((x - sx) / tw, 0.f, 1.f));
				applied();
			}
		} else if (r.kind == RowKind::Toggle || r.kind == RowKind::Action) change(i, 1);
		else if (x > rx - valW) change(i, x < rx - valW / 2 ? -1 : 1);
		else change(i, 1);
		return app::invalidate();
	}
}

void QuickSettingsView::drag(float, float, float x, float y) {
	// dragging along a slider moves it
	float W = app::width(), H = app::height();
	Geo g = geo(W, H);
	if (sel < 0 || sel >= (int)shown.size()) return;
	Row& r = rowAt(sel);
	if (r.kind != RowKind::Slider || !r.set) return;
	float rx0, ry0;
	rowRect(g, sel, rx0, ry0);
	if (y < ry0 - 30 || y > ry0 + g.rowH + 30) return;
	float valW = g.colW * 0.5f, rx = rx0 + g.colW - 16, tw = valW - 70, sx = rx - 56 - tw;
	r.set(std::clamp((x - sx) / tw, 0.f, 1.f));
	applied();
}

void pageRumble() {
	int r = iget("rumble", -1);
	if (r >= 0 && !gAutoTurn) rumblePlay(r, (float)std::clamp(dget("rumbleStr", 0.6), 0.1, 1.0));
}


void SettingsView::drag(float, float dy, float, float) {
	scroll = std::clamp(scroll - dy, 0.f, maxScroll);
	// keep the chosen row among the visible ones, or drawing would scroll back to it
	auto& rows = cats()[cat].rows;
	float viewH = app::height() - FOOTER_H - geo(app::width()).y - 8, top = 0;
	int firstVis = -1, lastVis = -1;
	float selTop = 0, selH = 0;
	for (int i = 0; i < (int)rows.size(); i++) {
		float h = rowH(rows[i]);
		if (top >= scroll - 0.5f && top + h <= scroll + viewH + 0.5f) {
			if (firstVis < 0) firstVis = i;
			lastVis = i;
		}
		if (i == sel) selTop = top, selH = h;
		top += h;
	}
	if (firstVis >= 0 && selTop < scroll) sel = firstVis;
	else if (lastVis >= 0 && selTop + selH > scroll + viewH) sel = lastVis;
	app::invalidate();
}
