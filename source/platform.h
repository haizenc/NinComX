#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct TouchPt {
	float x, y;
};

/** Raw controller and touch state, in physical (landscape 1280×720) coordinates. */
struct RawInput {
	uint64_t held = 0;
	float lx = 0, ly = 0, rx = 0, ry = 0; // sticks, y grows downwards
	std::vector<TouchPt> touches;
};

enum : uint64_t {
	BTN_A = 1u << 0,
	BTN_B = 1u << 1,
	BTN_X = 1u << 2,
	BTN_Y = 1u << 3,
	BTN_L = 1u << 4,
	BTN_R = 1u << 5,
	BTN_ZL = 1u << 6,
	BTN_ZR = 1u << 7,
	BTN_MINUS = 1u << 8,
	BTN_PLUS = 1u << 9,
	BTN_UP = 1u << 10,
	BTN_DOWN = 1u << 11,
	BTN_LEFT = 1u << 12,
	BTN_RIGHT = 1u << 13,
	BTN_RSTICK = 1u << 14,
};

void platformInit();
void platformExit();
/** Reads the controller (Switch only; the PC build feeds input itself). */
void platformInput(RawInput& in);
/** Maps "sdmc:/..." to a real path (identity on the console). */
std::string sdPath(const std::string& p);
/** Path of a file bundled with the app (romfs on the console). */
std::string romfsPath(const std::string& rel);
/** Unmounts / mounts again the bundled files: the console keeps the NRO open (locked) while they are mounted. */
void romfsRelease();
void romfsReacquire();
void logLine(const std::string& s);
/** TrueType fonts to use, in fallback order. */
std::vector<std::pair<const uint8_t*, size_t>> systemFonts();
/** Battery charge 0..100, or -1 if unknown. */
int batteryPercent();
/** Local time as "HH:MM". */
std::string clockText();
/**
 * Shows the system on-screen keyboard (blocks until it is closed).
 * Returns false if the user cancelled.
 */
bool keyboardInput(const std::string& initial, const std::string& okText, const std::string& guide, int maxLen, std::string& out);
/** Starts the network services for the upload server. */
bool netInit();
void netExit();
/** The console's address in the Wi-Fi network, or "" when not connected. */
std::string localIp();
#ifndef __SWITCH__
/** PC tests: the text the next keyboard call returns (nullptr = cancel). */
void pcSetKeyboard(const char* s);
#endif

/** Short vibration patterns of the controllers (HD rumble), for page turns. */
int rumblePatternCount();
const char* rumblePatternName(int i);
/** Plays pattern i at strength 0..1 (returns at once; the steps run frame by frame). */
void rumblePlay(int i, float strength);
/** The page-turn vibration chosen in the settings (nothing when it is off). */
void pageRumble();
