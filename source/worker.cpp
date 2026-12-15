#include "worker.h"
#include "platform.h"
#include <exception>

Worker W;

void Worker::start() { th = std::thread([this] { loop(); }); }

void Worker::stop() {
	{
		std::lock_guard<std::mutex> l(m);
		quit = true;
		hi.clear();
		lo.clear();
	}
	cv.notify_all();
	if (th.joinable()) th.join();
}

void Worker::post(std::function<void()> job, bool high) {
	{
		std::lock_guard<std::mutex> l(m);
		(high ? hi : lo).push_back(std::move(job));
	}
	cv.notify_one();
}

void Worker::toMain(std::function<void()> fn) {
	std::lock_guard<std::mutex> l(mm);
	mainQ.push_back(std::move(fn));
}

bool Worker::runMain() {
	std::deque<std::function<void()>> q;
	{
		std::lock_guard<std::mutex> l(mm);
		q.swap(mainQ);
	}
	for (auto& f : q) f();
	return !q.empty();
}

bool Worker::busy() {
	std::lock_guard<std::mutex> l(m);
	return running || !hi.empty() || !lo.empty();
}

void Worker::loop() {
	for (;;) {
		std::function<void()> job;
		{
			std::unique_lock<std::mutex> l(m);
			cv.wait(l, [this] { return quit || !hi.empty() || !lo.empty(); });
			if (quit) return;
			auto& q = hi.empty() ? lo : hi;
			job = std::move(q.front());
			q.pop_front();
			running++;
		}
		try {
			job();
		} catch (const std::exception& e) {
			logLine(std::string("worker error: ") + e.what());
		} catch (...) {
			logLine("worker error");
		}
		std::lock_guard<std::mutex> l(m);
		running--;
	}
}
