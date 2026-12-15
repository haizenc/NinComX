#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

/** One background thread for decoding and scaling, with two priorities. */
class Worker {
public:
	void start();
	void stop();
	/** Runs job on the background thread. */
	void post(std::function<void()> job, bool high = false);
	/** Runs fn on the main thread at the start of the next frame. */
	void toMain(std::function<void()> fn);
	/** Called by the main loop. Returns true if anything ran. */
	bool runMain();
	bool busy();

private:
	std::thread th;
	std::mutex m, mm;
	std::condition_variable cv;
	std::deque<std::function<void()>> hi, lo, mainQ;
	bool quit = false;
	int running = 0;
	void loop();
};

extern Worker W;
