#pragma once
#include "gfx.h"
#include "platform.h"
#include <memory>
#include <string>

enum class Key { A, B, X, Y, L, R, Minus, Plus, Up, Down, Left, Right, StickR };

/** A screen. Coordinates are logical: (0,0) is the top left of the screen as the user holds it. */
class View {
public:
	virtual ~View() {}
	virtual void draw(float W, float H) = 0;
	virtual void key(Key) {}
	virtual void tap(float, float) {}
	/** A finger held still on one spot for half a second. */
	virtual void longPress(float, float) {}
	/** Finger moved by (dx, dy); (x, y) is its current position. */
	virtual void drag(float, float, float, float) {}
	virtual void dragEnd(float, float) {}
	/** Two-finger pinch: scale since the last call and the midpoint between the fingers. */
	virtual void pinch(float, float, float) {}
	/** Stick vectors in logical screen space, called every frame while a stick is moved. */
	virtual void analog(float, float, float, float, float) {}
	/** Becomes the top view again (also after the screen was rotated). */
	virtual void enter() {}
	/** Called every frame while on top. */
	virtual void update() {}
	/** Views may handle Y themselves; otherwise it rotates the screen. */
	virtual bool ownsY() { return false; }
	/** Comics and book readers keep the colours of the settings whatever the skin is. */
	virtual bool isReader() { return false; }
};

namespace app {
void push(View* v);
void pop();
void replaceTop(View* v);
View* top();
void invalidate();
void animate(int ms);
void toast(const std::string& s, int ms = 1400);
void showError(const std::string& s);
/** Effective rotation: 0 landscape, 1 portrait (right edge up), 2 portrait (left edge up). */
int rot();
/** A view may temporarily override the user's rotation (wide spreads); -1 clears. */
void setRotOverride(int r);
void cycleRotation();
float width();
float height();
double now(); // ms, monotonic
void quit();
bool running();

// ---- used by main ----
void init(SDL_Renderer* r, int physW, int physH);
void frame(const RawInput& in);
void shutdown();
} // namespace app

// ---- shared drawing helpers ----
constexpr float HEADER_H = 64, FOOTER_H = 48;
void header(float W, const std::string& title, const std::string& right = "");
void footer(float W, float H, const std::vector<std::pair<std::string, std::string>>& hints);
float keyCap(const std::string& label, float x, float cy, const Theme& t, float h = 26);
void bar(float x, float y, float w, float h, float frac, const Theme& t, bool fromRight = false);
void placeholderCover(float x, float y, float w, float h, const std::string& title);
