#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/** A tiny HTTP server for uploading comics from a browser in the same Wi-Fi network. */
class UploadServer {
public:
	struct Item {
		std::string name;
		long long size = 0, got = 0;
		enum { Loading, Done, Error } state = Loading;
		std::string error;
	};
	~UploadServer() { stop(); }
	/** names: display names from the state (path -> name), used in the series list of the page. */
	bool start(int port, std::map<std::string, std::string> names, std::string& err);
	void stop();
	std::vector<Item> items();
	/** Grows every time something visible changes. */
	unsigned version() const { return ver.load(); }

private:
	std::thread th;
	std::atomic<bool> quit{false};
	std::atomic<unsigned> ver{0};
	int fd = -1;
	std::mutex m;
	std::vector<Item> list;
	std::map<std::string, std::string> names;
	void loop();
	void handle(int c);
	bool upload(int c, const std::map<std::string, std::string>& q, long long len, std::string& body, std::string& resp);
	std::string tree();
	std::string library();
	void sendFile(int c, const std::string& path, bool inlineImage = false);
};
