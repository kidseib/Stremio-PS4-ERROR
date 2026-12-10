// Platform layer: window + GPU context, controller input, time, files, logs.
// Implemented by platform_ps4.cpp (Piglet, scePad), platform_desktop.cpp
// (SDL2 + OpenGL ES 2) and platform_windows.cpp (SDL2 + ANGLE on Windows).
// Everything above this layer is shared.
#pragma once

#ifndef APP_VERSION
#define APP_VERSION "dev" // set from the VERSION file by CMake / Makefile.ps4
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
	// Keyboard Page Up / Page Down: a list moves by a page, not one row. No pad
	// sets these, so the pad bindings are unchanged.
	BUTTON_PAGE_UP = 1u << 11,
	BUTTON_PAGE_DOWN = 1u << 12,
	DIRECTIONS = BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT,
};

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
	float wheel = 0;           // positive is up / previous
	bool visible = false;     // draw the arrow
};

const Mouse &mouse();

// Physical Backspace while a text field is active. Separate from
// BUTTON_BACK so direct typing can edit without leaving the field.
bool take_text_backspace();
#endif

// Creates the window / display and a current OpenGL ES 2 context.
// The UI always draws in a logical `width` x `height` space.
bool init(int width, int height);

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
