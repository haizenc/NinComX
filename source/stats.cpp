#include "i18n.h"
#include "views.h"
#include "library.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>

static std::string dur(double ms) {
	long m = std::lround(ms / 60000);
	if (m < 60) return trf("%d мин", (int)m);
	return trf("%d ч %d мин", (int)(m / 60), (int)(m % 60));
}

static std::string dayKey(time_t t) {
	struct tm lt;
	localtime_r(&t, &lt);
	char buf[40];
	snprintf(buf, sizeof buf, "%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
	return buf;
}

static constexpr float ST_TABS = 56;

static void statsTabs(float W, int tab, float& tx0, float& tw) {
	const Theme& t = T();
	static const char* names[] = {"Комиксы", "Книги"};
	tw = std::min(220.f, (W - 48) / 2);
	tx0 = (W - tw * 2) / 2;
	float ty = HEADER_H + 8;
	G.fillRR(tx0, ty, tw * 2, 40, 20, t.card);
	for (int i = 0; i < 2; i++) {
		if (i == tab) G.fillRR(tx0 + i * tw + 3, ty + 3, tw - 6, 34, 17, t.accent);
		G.text(tr(names[i]), tx0 + i * tw + tw / 2, ty + 20, 16, i == tab ? t.on : t.text, Align::Center);
	}
	G.text("L", tx0 - 22, ty + 20, 15, t.muted, Align::Center);
	G.text("R", tx0 + tw * 2 + 22, ty + 20, 15, t.muted, Align::Center);
}

void StatsView::draw(float W, float H) {
	const Theme& t = T();
	header(W, tr("Статистика чтения"));
	float tx0, tw;
	statsTabs(W, tab, tx0, tw);
	const char* key = tab == 1 ? "bstats" : "stats";
	json st = S.contains(key) && S[key].is_object() ? S[key] : json::object();
	json days = st.contains("days") && st["days"].is_object() ? st["days"] : json::object();
	auto dayVal = [&](const std::string& k, const char* f) {
		return days.contains(k) && days[k].is_object() ? days[k].value(f, 0.0) : 0.0;
	};
	time_t now = time(nullptr);
	std::string today = dayKey(now);
	std::vector<std::pair<std::string, std::string>> cards;
	if (tab == 0) {
		int chapters = 0;
		std::set<std::string> series;
		if (S.contains("progress") && S["progress"].is_object())
			for (auto it = S["progress"].begin(); it != S["progress"].end(); ++it) {
				if (it->is_object() && it->value("d", false)) chapters++;
				std::string k = it.key(), pre = std::string(ROOT) + "/";
				if (k.rfind(pre, 0) == 0) series.insert(k.substr(pre.size(), k.find('/', pre.size()) - pre.size()));
			}
		cards = {
		    {tr("Страниц прочитано"), std::to_string((long)st.value("pages", 0.0))},
		    {tr("Время чтения"), dur(st.value("ms", 0.0))},
		    {tr("Глав закончено"), std::to_string(chapters)},
		    {tr("Серий начато"), std::to_string(series.size())},
		    {tr("Сегодня"), trf("%d стр.", (int)dayVal(today, "p")) + " · " + dur(dayVal(today, "ms"))},
		};
	} else {
		int started = 0, finished = 0;
		if (S.contains("books") && S["books"].is_object())
			for (auto it = S["books"].begin(); it != S["books"].end(); ++it) {
				if (!it->is_object()) continue;
				started++;
				if (it->value("d", false) || it->value("p", 0.0) >= 0.995) finished++;
			}
		int bm = 0;
		if (S.contains("bmarks") && S["bmarks"].is_object())
			for (auto it = S["bmarks"].begin(); it != S["bmarks"].end(); ++it)
				if (it->is_array()) bm += (int)it->size();
		cards = {
		    {tr("Страниц прочитано"), std::to_string((long)st.value("pages", 0.0))},
		    {tr("Время чтения"), dur(st.value("ms", 0.0))},
		    {tr("Книг прочитано"), std::to_string(finished)},
		    {tr("Книг начато"), std::to_string(started)},
		    {tr("Сегодня"), trf("%d стр.", (int)dayVal(today, "p")) + " · " + dur(dayVal(today, "ms"))},
		};
		double pages = st.value("pages", 0.0);
		if (pages >= 10) cards.push_back({tr("Скорость"), trf("%d стр. в час", (int)std::lround(pages / std::max(1.0, st.value("ms", 0.0)) * 3600000.0))});
		if (bm) cards.push_back({tr("Закладок"), std::to_string(bm)});
	}
	// the daily goal and the streak, for comics and books together
	{
		int goal = dailyGoal(), todayP = pagesOnDay(now), run = readingStreak(), best = bestStreak();
		std::vector<std::pair<std::string, std::string>> head;
		if (goal) head.push_back({tr("Цель на сегодня"), trf("%d из %d стр.", std::min(todayP, 99999), goal)});
		head.push_back({tr("Дней подряд"), trf("%d · рекорд %d", run, best)});
		cards.insert(cards.begin(), head.begin(), head.end());
	}
	bool wide = W >= 1000;
	float pad = wide ? 32 : 24, gap = 16;
	int cols = wide ? 4 : 2;
	float ch = 88;
	float cw = (W - pad * 2 - gap * (cols - 1)) / cols, y = HEADER_H + ST_TABS + 16;
	for (size_t i = 0; i < cards.size(); i++) {
		float x = pad + (i % cols) * (cw + gap), cy = y + (i / cols) * (ch + gap);
		G.fillRR(x, cy, cw, ch, 14, t.card);
		G.text(G.fit(cards[i].first, 14, cw - 32), x + 16, cy + 26, 14, t.muted);
		G.text(G.fit(cards[i].second, 24, cw - 32), x + 16, cy + 60, 24, t.text);
		if (i == 0 && dailyGoal()) {
			float f = std::min(1.f, pagesOnDay(now) / (float)dailyGoal());
			G.fillRR(x + 16, cy + ch - 12, cw - 32, 5, 2.5f, t.track);
			if (f > 0) G.fillRR(x + 16, cy + ch - 12, (cw - 32) * f, 5, 2.5f, f >= 1 ? t.ok : t.accent);
		}
	}
	y += std::ceil(cards.size() / (float)cols) * (ch + gap) + 8;
	// pages per day, last 14 days
	std::vector<std::pair<std::string, int>> d14;
	for (int i = 13; i >= 0; i--) {
		time_t tt = now - (time_t)i * 86400;
		struct tm lt;
		localtime_r(&tt, &lt);
		d14.push_back({std::to_string(lt.tm_mday), (int)dayVal(dayKey(tt), "p")});
	}
	int mx = 1;
	for (auto& d : d14) mx = std::max(mx, d.second);
	float chartH = std::min(260.f, H - FOOTER_H - y - 70);
	G.text(tr("Страниц в день, последние две недели"), pad, y + 10, 16, t.text);
	float top = y + 40, bw = (W - pad * 2) / 14;
	if (chartH > 20)
		for (int i = 0; i < 14; i++) {
			float x = pad + i * bw, bh = std::round(d14[i].second / (float)mx * chartH);
			G.fillRR(x + 6, top, bw - 12, chartH, 6, t.card);
			if (bh > 0) G.fillRR(x + 6, top + chartH - bh, bw - 12, bh, std::min(6.f, bh / 2), t.accent);
			if (d14[i].second) G.text(std::to_string(d14[i].second), x + bw / 2, top + chartH - bh - 12, 13, t.muted, Align::Center);
			G.text(d14[i].first, x + bw / 2, top + chartH + 16, 13, i == 13 ? t.text : t.muted, Align::Center);
		}
	footer(W, H, {{"L/R", tr("Комиксы / книги")}, {"B", tr("Назад")}});
}

void StatsView::key(Key k) {
	if (k == Key::L || k == Key::R || k == Key::Left || k == Key::Right) {
		tab = 1 - tab;
		app::invalidate();
	} else if (k == Key::B || k == Key::A)
		app::pop();
}

void StatsView::tap(float x, float y) {
	float W = app::width();
	if (y >= HEADER_H && y < HEADER_H + ST_TABS) {
		float tw = std::min(220.f, (W - 48) / 2), tx0 = (W - tw * 2) / 2;
		int i = (int)std::floor((x - tx0) / tw);
		if (i == 0 || i == 1) tab = i;
		return app::invalidate();
	}
	app::pop();
}
