#include "platform.h"
#include "util.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>

static const char* LOG_FILE = "sdmc:/switch/nincomx/log.txt";

void logLine(const std::string& s) {
	mkdirs("sdmc:/switch/nincomx");
	if (FILE* f = fopen(sdPath(LOG_FILE).c_str(), "a")) {
		fprintf(f, "%s\n", s.c_str());
		fclose(f);
	}
#ifndef __SWITCH__
	printf("[log] %s\n", s.c_str());
#endif
}

#ifdef __SWITCH__
#include <switch.h>

static PadState pad;
static bool plOk = false, psmOk = false;

static bool romfsOn = true;

void platformInit() {
	padConfigureInput(1, HidNpadStyleSet_NpadStandard);
	padInitializeDefault(&pad);
	hidInitializeTouchScreen();
	plOk = R_SUCCEEDED(plInitialize(PlServiceType_User));
	psmOk = R_SUCCEEDED(psmInitialize());
	romfsInit();
	// keep the screen on while the app runs
	appletSetMediaPlaybackState(true);
}

void platformExit() {
	romfsRelease();
	appletSetMediaPlaybackState(false);
	if (psmOk) psmExit();
	if (plOk) plExit();
}

void platformInput(RawInput& in) {
	padUpdate(&pad);
	u64 b = padGetButtons(&pad);
	in.held = 0;
	const std::pair<u64, uint64_t> map[] = {
	    {HidNpadButton_A, BTN_A},         {HidNpadButton_B, BTN_B},         {HidNpadButton_X, BTN_X},
	    {HidNpadButton_Y, BTN_Y},         {HidNpadButton_L, BTN_L},         {HidNpadButton_R, BTN_R},
	    {HidNpadButton_ZL, BTN_ZL},       {HidNpadButton_ZR, BTN_ZR},       {HidNpadButton_Minus, BTN_MINUS},
	    {HidNpadButton_Plus, BTN_PLUS},   {HidNpadButton_Up, BTN_UP},       {HidNpadButton_Down, BTN_DOWN},
	    {HidNpadButton_Left, BTN_LEFT},   {HidNpadButton_Right, BTN_RIGHT}, {HidNpadButton_StickR, BTN_RSTICK},
	};
	for (auto& m : map)
		if (b & m.first) in.held |= m.second;
	HidAnalogStickState l = padGetStickPos(&pad, 0), r = padGetStickPos(&pad, 1);
	in.lx = l.x / 32767.f;
	in.ly = -l.y / 32767.f;
	in.rx = r.x / 32767.f;
	in.ry = -r.y / 32767.f;
	in.touches.clear();
	HidTouchScreenState ts = {};
	if (hidGetTouchScreenStates(&ts, 1))
		for (int i = 0; i < ts.count && i < 16; i++) in.touches.push_back({(float)ts.touches[i].x, (float)ts.touches[i].y});
}

std::string sdPath(const std::string& p) { return p; }

std::string romfsPath(const std::string& rel) { return "romfs:/" + rel; }
void romfsRelease() {
	if (romfsOn) romfsExit();
	romfsOn = false;
}
void romfsReacquire() {
	if (!romfsOn) romfsOn = R_SUCCEEDED(romfsInit());
}

std::vector<std::pair<const uint8_t*, size_t>> systemFonts() {
	std::vector<std::pair<const uint8_t*, size_t>> out;
	if (!plOk) return out;
	const PlSharedFontType types[] = {PlSharedFontType_Standard, PlSharedFontType_ChineseSimplified, PlSharedFontType_ExtChineseSimplified,
	                                  PlSharedFontType_ChineseTraditional, PlSharedFontType_KO};
	for (auto t : types) {
		PlFontData fd;
		if (R_SUCCEEDED(plGetSharedFontByType(&fd, t)) && fd.address && fd.size) out.push_back({(const uint8_t*)fd.address, fd.size});
	}
	return out;
}

std::string clockText() {
	u64 ts = 0;
	TimeCalendarTime ct = {};
	char buf[16] = "";
	if (R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &ts)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(ts, &ct, nullptr)))
		snprintf(buf, sizeof buf, "%02d:%02d", ct.hour, ct.minute);
	return buf;
}

int batteryPercent() {
	u32 v = 0;
	if (psmOk && R_SUCCEEDED(psmGetBatteryChargePercentage(&v))) return (int)v;
	return -1;
}

bool keyboardInput(const std::string& initial, const std::string& okText, const std::string& guide, int maxLen, std::string& out) {
	SwkbdConfig kbd;
	if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
	swkbdConfigMakePresetDefault(&kbd);
	swkbdConfigSetOkButtonText(&kbd, okText.c_str());
	if (!guide.empty()) swkbdConfigSetGuideText(&kbd, guide.c_str());
	swkbdConfigSetInitialText(&kbd, initial.c_str());
	swkbdConfigSetStringLenMax(&kbd, maxLen);
	char buf[512] = "";
	Result rc = swkbdShow(&kbd, buf, sizeof buf);
	swkbdClose(&kbd);
	if (R_FAILED(rc)) return false;
	out = buf;
	return true;
}

static bool sockOk = false, nifmOk = false;

bool netInit() {
	if (!sockOk) {
		// bigger receive buffers than the default: uploads are one large stream
		SocketInitConfig cfg = *socketGetDefaultInitConfig();
		cfg.tcp_rx_buf_size = 0x40000;
		cfg.tcp_rx_buf_max_size = 0x100000;
		sockOk = R_SUCCEEDED(socketInitialize(&cfg));
		if (!sockOk) sockOk = R_SUCCEEDED(socketInitializeDefault());
	}
	if (!nifmOk) nifmOk = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
	return sockOk;
}

void netExit() {
	if (nifmOk) nifmExit();
	if (sockOk) socketExit();
	nifmOk = sockOk = false;
}

std::string localIp() {
	u32 ip = 0;
	if (!nifmOk || R_FAILED(nifmGetCurrentIpAddress(&ip)) || !ip) return "";
	char buf[32];
	snprintf(buf, sizeof buf, "%u.%u.%u.%u", ip & 0xff, (ip >> 8) & 0xff, (ip >> 16) & 0xff, ip >> 24);
	return buf;
}

#else // PC build used for testing

void platformInit() {}

std::string romfsPath(const std::string& rel) {
	const char* r = getenv("NCX_ROMFS");
	return std::string(r ? r : "./romfs") + "/" + rel;
}
void romfsRelease() {}
void romfsReacquire() {}
void platformExit() {}
void platformInput(RawInput&) {}

std::string sdPath(const std::string& p) {
	if (p.rfind("sdmc:/", 0) == 0) {
		const char* root = getenv("NCX_SD");
		return std::string(root ? root : "./sd") + "/" + p.substr(6);
	}
	return p;
}

std::vector<std::pair<const uint8_t*, size_t>> systemFonts() {
	static std::vector<uint8_t> data;
	if (data.empty()) {
		const char* f = getenv("NCX_FONT");
		readAll(f ? f : "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", data);
	}
	if (data.empty()) return {};
	return {{data.data(), data.size()}};
}

int batteryPercent() { return 87; }

std::string clockText() {
	time_t t = time(nullptr);
	struct tm lt;
	localtime_r(&t, &lt);
	char buf[16];
	snprintf(buf, sizeof buf, "%02d:%02d", lt.tm_hour, lt.tm_min);
	return buf;
}


static bool kbSet = false, kbCancel = false;
static std::string kbText;

void pcSetKeyboard(const char* t) {
	kbSet = true;
	kbCancel = !t;
	kbText = t ? t : "";
}

bool keyboardInput(const std::string& initial, const std::string&, const std::string&, int, std::string& out) {
	if (!kbSet || kbCancel) return false;
	out = kbText;
	(void)initial;
	return true;
}

bool netInit() { return true; }
void netExit() {}
std::string localIp() {
	const char* ip = getenv("NCX_IP");
	return ip ? ip : "127.0.0.1";
}

#endif
