#include "i18n.h"
#include "platform.h"
#include "server.h"
#include "views.h"
#include <cmath>

static constexpr int PORT = 8080;

UploadView::UploadView() {
	std::map<std::string, std::string> names;
	if (S.contains("names") && S["names"].is_object())
		for (auto it = S["names"].begin(); it != S["names"].end(); ++it)
			if (it->is_string()) names[it.key()] = it->get<std::string>();
	server = new UploadServer();
	if (!server->start(PORT, std::move(names), error)) {
		delete server;
		server = nullptr;
		logLine("upload server error: " + error);
		return;
	}
	ip = localIp();
}

UploadView::~UploadView() { close(); }

void UploadView::close() {
	if (server) {
		server->stop();
		delete server;
		server = nullptr;
	}
}

void UploadView::update() {
	if (server && server->version() != seen) {
		seen = server->version();
		app::invalidate();
	}
}

void UploadView::draw(float W, float H) {
	const Theme& t = T();
	header(W, tr("Загрузка по Wi-Fi"));
	float pad = W >= 1000 ? 32 : 24, y = HEADER_H + 28;
	if (!server || ip.empty() || ip == "0.0.0.0") {
		G.text(tr("Не удалось запустить загрузку"), pad, y + 10, 24, t.text);
		G.text(G.fit(!error.empty() ? error : tr("Консоль не подключена к Wi-Fi"), 18, W - pad * 2), pad, y + 50, 18, t.muted);
	} else {
		G.text(tr("Откройте в браузере на компьютере или телефоне:"), pad, y + 6, 18, t.muted);
		std::string addr = "http://" + ip + ":" + std::to_string(PORT);
		G.fillRR(pad, y + 28, W - pad * 2, 72, 14, t.card);
		G.text(addr, pad + 24, y + 64, 32, t.accent);
		G.text(G.fit(tr("Та же сеть Wi-Fi. Файлы сохраняются на карту в папку comics, серию и том выбираете на странице."), 15, W - pad * 2), pad, y + 124, 15, t.muted);
		y += 160;
		auto items = server->items();
		if (items.empty()) G.text(tr("Файлов пока нет"), pad, y + 10, 18, t.muted);
		int rows = (int)((H - FOOTER_H - y) / 56);
		for (int i = 0; i < (int)items.size() && i < rows; i++) {
			auto& it = items[i];
			float ry = y + i * 56;
			std::string status = it.state == UploadServer::Item::Done    ? tr("готово")
			                     : it.state == UploadServer::Item::Error ? tr("ошибка")
			                     : it.size                              ? std::to_string((int)(it.got * 100 / it.size)) + "%"
			                                                            : std::to_string(it.got / 1048576) + tr(" МБ");
			Color c = it.state == UploadServer::Item::Done ? t.ok : it.state == UploadServer::Item::Error ? hex("#ff8a80") : t.accent;
			std::string label = it.name + (it.state == UploadServer::Item::Error && !it.error.empty() ? " — " + it.error : "");
			G.text(G.fit(label, 17, W - pad * 2 - 110), pad, ry + 14, 17, t.text);
			G.text(status, W - pad, ry + 14, 15, c, Align::Right);
			bar(pad, ry + 34, W - pad * 2, 5, it.state == UploadServer::Item::Done ? 1.f : it.size ? (float)it.got / it.size : 0.f, t);
		}
	}
	footer(W, H, {{"B", tr("Закрыть и остановить")}});
}

void UploadView::key(Key k) {
	if (k != Key::B) return;
	close();
	app::pop();
}
