// Platform layer: window + GPU context, controller input, time, files, logs.
// Implemented by platform_ps4.cpp (Piglet, scePad), platform_desktop.cpp
// (SDL2 + OpenGL ES 2), platform_windows.cpp (SDL2 + ANGLE on Windows) and
// platform_switch.cpp (SDL2 + GLES2 on the Nintendo Switch).
// Everything above this layer is shared.
#pragma once

#ifndef APP_VERSION
#define APP_VERSION "dev" // set from the VERSION file by CMake / Makefile.ps4 / Makefile.switch
#endif

// A console: a pad, no pointer, no browser, no clipboard. The screens test this
// instead of one console's name, so the PS4 and the Switch share one branch.
// The build files also pass it to the compiler; it is repeated here so a source
// that includes this header can never disagree with them.
#if defined(STREMIO_PS4) || defined(PRISM_SWITCH)
#ifndef PRISM_CONSOLE
#define PRISM_CONSOLE 1
#endif
#endif

#include <cstdint>
#include <string>
#include <vector>

namespace platform {

// Logical buttons (bit flags), mapped from the DualShock 4 or keyboard/gamepad.
enum Button : uint32_t {
	BUTTON_UP = 1u << 0,
	BUTTON_DOWN = 1u << 1,
	BUTTON_LEFT = 1u << 2,
	BUTTON_RIGHT = 1u << 3,
	BUTTON_ACCEPT = 1u << 4, // Cross / Enter
	BUTTON_BACK = 1u << 5,   // Circle / Escape
	BUTTON_OPTIONS = 1u << 6,
	BUTTON_L1 = 1u << 7,     // previous tab (keyboard: Q / Page Up)
	BUTTON_R1 = 1u << 8,     // next tab (keyboard: E / Page Down)
	BUTTON_TRIANGLE = 1u << 9, // secondary action (keyboard: T)
	BUTTON_SQUARE = 1u << 10,  // menus such as Discover's filters (keyboard: F)
	BUTTON_R3 = 1u << 11,    // right stick click (keyboard: I); stats overlay in the player
	// Keyboard Page Up / Page Down: a list moves by a page, not one row. No pad
	// sets these, so the pad bindings are unchanged. The console took bit 11 for
	// R3, so the keyboard-only keys start at bit 12.
	BUTTON_PAGE_UP = 1u << 12,
	BUTTON_PAGE_DOWN = 1u << 13,
	// Keyboard Tab / Shift+Tab: the next or previous group of controls. No pad
	// sets these, so the pad bindings are unchanged.
	BUTTON_TAB = 1u << 14,
	BUTTON_SHIFT_TAB = 1u << 15,
	DIRECTIONS = BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT,
};

// 2.0.2: the pointer shape, for every platform: the PS4 and the development
// build accept the call and draw nothing. Arrow is the Prism mark (tip on the
// hot spot), Hand is for a control that takes a click, Text is an I-beam for a
// text field. A machine that cannot build one gets the system pointer back,
// never an invisible one.
enum class Pointer { Arrow, Hand, Text };
void set_pointer(Pointer shape);

#if defined(_WIN32)
// Desktop mouse state, in the same 1920x1080 logical space as the UI. The
// pointer is hidden after any pad/keyboard input and appears again on the
// next mouse movement. Transient fields (moved, clicks, wheel) describe the
// events since the previous poll().
struct Mouse {
	float x = 0, y = 0;       // logical canvas position
	bool inside = false;      // over the drawable area
	bool moved = false;
	bool left_clicked = false; // pressed this frame
	bool left_held = false;
	bool left_up = false;      // released this frame
	bool right_clicked = false; // right button pressed this frame (context menu)
	int clicks = 0;            // 1 for a click, 2 for a double-click
	bool ctrl = false;         // Ctrl held at the last click or key
	bool shift = false;
	float wheel = 0;           // positive is up / previous
	bool visible = false;     // draw the arrow
};

const Mouse &mouse();

// 2.0.6: the pointer's position this instant, in logical canvas units. A drag
// reads this instead of the last motion event, because Windows sends no motion
// for a drag over a window that lost focus, which froze a seek bar drag.
bool pointer_now(float &x, float &y);

// An editing key pressed while a text field is active. The field applies it;
// it never also becomes a menu action, so Backspace edits and Escape leaves.
enum class EditKey {
	Backspace,
	Delete,
	Left,
	Right,
	WordLeft,
	WordRight,
	Home,
	End,
	SelectAll,
	Copy,
	Cut,
	Paste,
};

struct EditKeyEvent {
	EditKey key = EditKey::Backspace;
	bool shift = false; // Shift held: movement extends the selection
};

// The next editing key since the last call. False when the queue is empty.
bool take_edit_key(EditKeyEvent &event);

// Reads the system clipboard as UTF-8. False when it holds no text or another
// program has it locked.
bool read_text(std::string &out);
#endif

// Creates the window / display and a current OpenGL ES 2 context.
// The UI always draws in a logical `width` x `height` space.
bool init(int width, int height);

// The path of the running program (Switch: the .nro on the SD card), so the
// asset folder can sit beside it. Other platforms know their folder already and
// ignore this.
#if defined(PRISM_SWITCH)
void set_program_path(const char *path);
#else
inline void set_program_path(const char *) {}
#endif

// Pixel size of the window's client area, in device pixels. The PC lays its
// interface out at this size; the console reports its fixed 1920x1080.
void window_pixels(int &w, int &h);

// Tells the platform which logical space the UI draws in, so the viewport and the
// pointer use it too (both are 1:1 with the window on the PC). The console keeps
// 1920x1080 and never calls this.
void set_logical_size(int w, int h);

// Pumps events. Returns false when the app should quit (desktop only).
// `held` receives the buttons currently held down.
bool poll(uint32_t &held);

// Shows the frame that was just drawn.
void present();

// Seconds since an arbitrary start point.
double now();

// Full path of a bundled asset, e.g. asset_path("fonts/Inter-Regular.ttf").
std::string asset_path(const std::string &relative);

// Viewport (in pixels) the logical space is drawn into.
void viewport(int &x, int &y, int &w, int &h);

void log(const char *fmt, ...);

// Which kind of pad is connected now. It only decides the button glyphs on a
// first run, before the owner has chosen a style in Settings.
enum PadKind { PAD_NONE = 0, PAD_XBOX, PAD_PLAYSTATION };
PadKind pad_kind();

// Opens a web address in the owner's default browser, the way a link in any
// other program does. False when there is no browser, or the system refused.
// It never types into the browser or drives it.
bool open_url(const std::string &url);

// Puts plain UTF-8 text on the system clipboard, so a long address never has
// to be typed by hand.
bool copy_text(const std::string &text);

// Full-screen on the monitor the window is on (F11 / Alt+Enter), or back to the
// window size it had.
void set_fullscreen(bool on);
bool fullscreen();

// Writable folder for the session and settings (ends with '/').
// PS4: /data/prism_ps4/   Desktop: $XDG_DATA_HOME/prism_ps4/ (~/.local/share)
// Windows: %LOCALAPPDATA%\Prism\ (or PRISM_DATA_DIR)
std::string data_dir();

// The folder Prism 1.6.0 and the Catalog Stream title used (ends with '/'):
// /data/catalog_stream_ps4/ on PS4, the matching folder under the XDG data
// home on desktop. Read-only to the migration; never created here.
std::string legacy_data_dir();

// Names directly under `path`, excluding '.' and '..'. False when the folder
// cannot be read. Used by the one-time data migration.
bool list_dir(const std::string &path, std::vector<std::string> &names);

// Restricts the data folder and the files directly inside it to 0700/0600,
// because they hold the Stremio session and Jellyfin tokens. Where the /data
// filesystem honours POSIX bits (desktop), other users cannot read them; the
// PS4 mount is not verified to enforce them. Called once at startup.
void harden_data_dir(const std::string &dir);

// Wall-clock time, seconds since the Unix epoch.
int64_t unix_time();

bool read_file(const std::string &path, std::string &out);
bool write_file(const std::string &path, const std::string &data);
bool remove_file(const std::string &path);
bool replace_file(const std::string &source, const std::string &destination);

// Folder the running program is in, without a trailing slash; empty when the
// platform gives no path. The updater installs the new version into it.
std::string exe_dir();

// Starts a detached process from one command line (through the platform shell
// on the PC), so it outlives Prism. False where the platform has no such path.
bool run_detached(const std::string &command);

// Hands a downloaded package to the platform's own installer. False, with a
// plain reason in `why`, where the platform gives an app no way to do it.
bool install_package(const std::string &path, std::string &why);

#if defined(STREMIO_PS4)
// Loads libSceGnmDriver (AvPlayer's H.264 decoder needs it). Once loaded, the
// system treats the app as a GNM app and won't suspend/close it until it
// calls sceGnmSubmitDone; present() does that while the system UI is up.
bool load_gnm_driver();
#endif

// Builds a shader program from one of Sony's precompiled shader names
// (e.g. "swordfish/vpBasic.vert" + "swordfish/fpSolidColor.frag").
// On desktop, equivalent GLSL is compiled instead. Returns 0 on failure.
unsigned int load_program(const char *vertex_name, const char *fragment_name);

// Text typed since the last call (UTF-8), from a physical keyboard. Returns
// false when the queue is empty. Main thread.
bool take_text_input(std::string &text);

// While a text field is on top, physical keys become text instead of menu
// shortcuts. The main loop sets this before each screen update from
// Screen::wants_text_input(). PS4 has no direct typing path, so these are
// no-ops there.
void set_text_input_active(bool active);

// Desktop testing hook: true once the scripted test run is complete.
bool should_quit();

} // namespace platform
