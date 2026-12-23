// Small UI components shared by the screens, modelled on daisyUI's (btn,
// badge, progress, kbd, status, toast, avatar) and drawn with the theme
// tokens. Sizes are in canvas pixels (1920x1080).
#pragma once

#include "screen.h"
#include "text_field.h"
#include "text_input.h"
#include "theme.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ui {

// Exponential approach used for every animation (~95% in FOCUS_DURATION).
float approach(float current, float target, double dt);
// Animates `scroll` so the span [start, start + size) is inside a window of
// `view` pixels (lists and rows following the focused item).
float follow(float scroll, float start, float size, float view, double dt);

// Focus chrome of a focusable element (btn, card, key, list row), `focus`
// animated 0..1: begin_focus scales the element about its centre and draws
// the focus ring behind it; the caller then draws the element; end_focus
// dims it while unfocused (docs/DESIGN.md) with a `behind`-coloured overlay
// and ends the scale.
void begin_focus(Renderer &r, float x, float y, float w, float h, float radius, float focus,
		float scale = theme::FOCUS_SCALE, const Color &ring = theme::PRIMARY);
void end_focus(Renderer &r, float x, float y, float w, float h, float radius, float focus,
		const Color &behind = theme::BASE_100);

// Pill button (daisyUI btn / filter / tab), label centred: filled with the
// primary colour when `active`, else BASE_200 lightening with `focus`. An
// active chip is ringed in the secondary colour while focused so the two
// states stay distinguishable. `behind` is the colour around it.
float chip_width(Font &font, const std::string &label);
void chip(Renderer &r, Font &font, const std::string &label, float x, float y, float w, float h, bool active,
		float focus, const Color &behind = theme::BASE_100);

// Pill with a label. Returns its width.
float badge_width(Font &font, const std::string &text);
float badge(Renderer &r, Font &font, const std::string &text, float x, float y, const Color &bg, const Color &fg);
float badge_height(Font &font);

// Track and fill; `value` 0..1.
void progress(Renderer &r, float x, float y, float w, float h, float value, float alpha = 1.0f);

// A dot marking the item in use (the playing track, the current episode).
void status(Renderer &r, float cx, float cy, const Color &c = theme::ACCENT);

// Initial in a circle, for the signed-in account.
void avatar(Renderer &r, Font &font, const std::string &name, float x, float y, float size);

#if !defined(STREMIO_PS4)
// Mouse hit testing. Screens register every clickable rectangle while they
// draw; the last one registered wins, so the topmost control is the target.
// The main loop hit-tests the previous frame before calling the screen's
// hover/click handlers. PS4 compiles all of this out.
void mouse_begin_frame();
void mouse_target(int id, float x, float y, float w, float h);
// A field that takes typing: the pointer shows an I-beam over it.
void mouse_target_text(int id, float x, float y, float w, float h);
bool mouse_is_text(int id);
int mouse_hit(float x, float y);
// For the pointer log: how many targets this frame had, and one of them.
int mouse_count();
bool mouse_rect(int i, int &id, float &x, float &y, float &w, float &h);
// The control under the pointer and the one it is held on. The main loop sets
// them; mouse_draw_states then tints those rectangles, so every button in the
// app reacts to the pointer without each screen drawing its own states.
void mouse_set_state(int hovered, int pressed, bool held);
void mouse_draw_states(Renderer &r);
// Debug only: outline every rectangle this frame registered, so a picture shows
// where the hit areas really are. Drawn when PRISM_DEBUG_HITS is set.
void mouse_draw_debug(Renderer &r);
// Clicks in the current press (2 for a double-click) and whether Shift is held,
// so a text field can place the caret, select a word or extend a selection.
int mouse_clicks();
bool mouse_shift();
void mouse_draw_pointer(Renderer &r, float x, float y);
// A left arrow shown over the rail strip on a pushed page, where a click
// goes Back. The target id is reserved below the rail's own ids.
constexpr int MOUSE_BACK = 899999;
void mouse_back_edge(float width);
void mouse_draw_back_pointer(Renderer &r, float x, float y);
#endif

// A button prompt, named by its meaning rather than its glyph, so one
// Settings choice decides how every screen draws it. Off shows keyboard
// words; Xbox and PlayStation show their face buttons.
enum class Prompt {
	Accept,
	// The same action on the keyboard, for a player where Space is the natural
	// pause key. The pad shows Accept's own glyph for it.
	Space,
	Back,
	Backspace,
	Triangle,
	Square,
	Options,
	L1,
	R1,
	Shoulders,
	Up,
	Down,
	Left,
	Right,
	UpDown,
	LeftRight,
};

// A hint is a prompt and the action it performs.
struct Hint {
	Prompt prompt = Prompt::Accept;
	// A written key for an action that has no Prompt of its own (R3, L1, the
	// console's own glyphs). Empty when the prompt draws the cap.
	std::string key;
	std::string label;
	Hint(Prompt p, std::string l) : prompt(p), label(std::move(l)) {}
	Hint(const char *k, std::string l) : key(k), label(std::move(l)) {}
};
float hints_width(Font &font, const std::vector<Hint> &hints);
// Draws the hints from x (left edge) with the text baseline at `baseline`.
void hints(Renderer &r, Font &font, const std::vector<Hint> &hints, float x, float baseline);
// The same hints as clickable chips for a mouse or trackpad: the key (or the
// pad face) stays small on the left, and each chip is a real target that
// highlights under the pointer. `base` is the first target id; a screen maps
// target - base back to its hint index. Returns the width used.
constexpr int MOUSE_HINTS = 910000;
float hint_buttons_width(Font &font, const std::vector<Hint> &list);
float hint_buttons(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline, int base, int hovered);

// A screen that came from the console writes its hint row once, in the pad's own
// glyphs (× ○ □ △ OPTIONS L1/R1). On the PC the same row is drawn here: every
// glyph becomes the named key of the Settings prompt style (Enter, Esc, F, E
// and so on), and each chip is a click target. A click on chip `index` runs
// pc_hint_button_at(index), which is the button that chip stands for (0 for a
// chip that only names a direction). Call it straight after drawing the row.
float pc_hints(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline,
		int base, int hovered);
uint32_t pc_hint_button_at(int index);

// A single prompt cap, e.g. the L1 / R1 marks around the tab bar. Returns its
// width. The cap is drawn in the style chosen in Settings.
float kbd_width(Font &font, Prompt prompt);
float kbd(Renderer &r, Font &font, Prompt prompt, float x, float baseline);
// The same cap for a key written by hand, e.g. "R3" or the console's glyphs.
float kbd_width(Font &font, const std::string &key);
float kbd(Renderer &r, Font &font, const std::string &key, float x, float baseline);
// The prompt's name for a sentence, e.g. "Press X to retry", in the chosen
// style. Use this instead of spelling a pad button in status text.
std::string prompt_name(Prompt prompt);

// An editable text field drawn in the app's style: fill, selection highlight,
// the caret, and the horizontal scroll that keeps the caret inside the box.
// `scroll` belongs to the screen and is updated here. Every text field in the
// app goes through this, so they all look and behave the same.
struct TextFieldPaint {
	bool focused = false;
	bool caret = true;      // draw the caret at all
	double time = 0;        // blink phase, in seconds
	std::string placeholder;
};
void text_field(Renderer &r, Font &font, TextField &field, float &scroll, float x, float y, float w, float h,
		float pad, const TextFieldPaint &paint);

#if !defined(STREMIO_PS4)
// The right-click menu of a text field: Cut, Copy, Paste, Select all. A screen
// opens it at the pointer, closes it on a click outside, and forwards the ids
// this class owns. Ids sit above every screen's own target ids.
constexpr int MOUSE_TEXT_MENU = 940000;
class TextMenu {
public:
	enum Action { ACT_CUT = 0, ACT_COPY, ACT_PASTE, ACT_SELECT_ALL, ACT_COUNT };

	// `clipboard_has_text` decides whether Paste is offered at all.
	void open(float x, float y, bool has_selection, bool password, bool clipboard_has_text);
	void close() { open_ = false; }
	bool is_open() const { return open_; }
	static bool owns(int target) { return target >= MOUSE_TEXT_MENU && target < MOUSE_TEXT_MENU + ACT_COUNT; }
	static Action action_of(int target) { return (Action)(target - MOUSE_TEXT_MENU); }
	// True when the pointer is inside the popup.
	bool hit(float x, float y) const;
	// Keyboard: a menu opens on the first action it can offer, and Up/Down step
	// through the enabled rows, so a menu works without a mouse too.
	int selected() const { return selected_; }
	void select(int index);
	void move(int delta);
	Action action() const { return (Action)selected_; }
	// Draws the popup last, over the screen, and registers its targets.
	void draw(Renderer &r, Font &font, int hovered) const;

private:
	bool open_ = false;
	float x_ = 0, y_ = 0, w_ = 0, h_ = 0;
	int selected_ = 0;
	bool enabled_[ACT_COUNT] = {};
};
#endif

// A short message that fades out by itself (alert style).
class Toast {
public:
	void show(const std::string &text, bool error = false);
	void update(double dt);
	bool visible() const { return time_ > 0; }
	void hide() { time_ = 0; }
	// Centred on cx, top edge at y.
	void draw(Renderer &r, Font &font, float cx, float y) const;

private:
	std::string text_;
	bool error_ = false;
	float time_ = 0;
};

// Universal quick-action menu (Triangle on a card). One component for every
// screen, so a saved title behaves the same wherever it is met.
class QuickMenu {
public:
        enum class Action { PlayBest, WatchLater, Favorites, Library, RemoveProgress, Watched, Details, Sources };
        struct Item {
                Action action = Action::Details;
                std::string label;
                bool checked = false; // already in the collection / already watched
                bool enabled = true;
        };
        void open(std::vector<Item> items);
        void close() { active_ = false; }
        bool active() const { return active_; }
        // Returns the chosen action index, or -1 (still open, or closed by Back).
        int update(double dt, uint32_t pressed);
        void draw(Renderer &r, Fonts &fonts) const;
#if !defined(STREMIO_PS4)
        // 2.0.10: the menu takes the pointer too. draw() registers a full-screen
        // backdrop and one target per row. A click on a row picks it (update()
        // returns that row next frame); a click anywhere else closes the menu.
        // While active, every click belongs to the menu, so nothing behind it
        // opens. The keyboard path (up/down/accept/back) is unchanged.
        static const int MOUSE_BASE = 920000;
        void mouse_hover(int target);
        bool mouse_click(int target);
#endif

private:
        std::vector<Item> items_;
        int selected_ = 0;
        bool active_ = false;
        bool choose_pending_ = false; // a mouse click chose selected_; update() returns it
        float anim_ = 0;
        std::vector<float> focus_;
};

} // namespace ui
