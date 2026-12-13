// Primary navigation: a compact left rail with Home, Discover, Search and
// Library, then the connected services' own shortcuts, Add service, Settings
// and the signed-in profile at the bottom. It replaces the bottom tab bar of
// earlier builds: a TV app navigates from the side, and the rail leaves the
// full screen height for artwork.
//
// The rail is one ordered list, built from the provider store, so adding a
// server, hiding it, removing it or reordering it shows up without restarting
// the app, and a long list scrolls instead of running under the profile card.
// A service shortcut is a real page, not a mode switch.
#pragma once

#include "components.h"
#include "hit_map.h"
#include "screen.h"
#include "theme.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace tabs {

enum class Hub { YouTube };
enum Tab { HOME, DISCOVER, SEARCH, LIBRARY, SETTINGS, COUNT };

// Layout shared by the tab screens.
//
// 1.7.0: the rail collapses to an icon strip once a destination is chosen and
// expands again when it takes the focus. The width is animated over ~200ms and
// every screen asks for the *current* width through content_left(), so the
// columns, poster sizes and right edge follow the rail instead of leaving a
// dead band behind it.
enum RailMode { RAIL_AUTO, RAIL_EXPANDED, RAIL_COLLAPSED };

// The rail grows with the interface scale, but never takes more than about a
// fifth of the window: at 200% in a 900-wide window a fixed 208-unit rail would
// leave too little room for the page, and its labels would be cut. The widths
// live in hit_map.h, so the unit test measures the same rail the app draws.
inline float rail_collapsed_w() { return ui::rail_collapsed_w(); }
inline float rail_w() { return ui::rail_w(); }
inline float rail_expanded_w() { return ui::rail_expanded_w(); }
// The animated width for this frame (0 until the first update sets it up).
float rail_width();
void rail_tick(double dt, bool focused);
RailMode rail_mode();
void set_rail_mode(RailMode mode);
const char *rail_mode_name(RailMode mode);
// Persisted in <data dir>/rail_mode.txt; load once at startup.
void load_rail_mode();
void save_rail_mode();

inline float content_left() { return rail_width() + theme::S(58); }
inline float content_right() { return theme::canvas_w() - theme::S(52); }
// A fixed content column may not be wider than the room the window has: at a
// large interface scale, or in a small window, the column narrows and its text
// ellipsizes instead of running off the right edge.
inline float content_width(float preferred) {
	return std::max(theme::S(240), std::min(preferred, content_right() - content_left()));
}
inline float content_bottom() { return theme::canvas_h() - theme::S(52); }
inline float item_h() { return theme::S(62); }

// Shows `tab` as the bottom screen.
void open(Tab tab, Fonts &fonts, Navigator &nav);
// Shows a connected service's own page as the bottom screen.
void open_provider(const std::string &connection_id, Fonts &fonts, Navigator &nav);
// Shows the Stremio hub: Stremio's own rows and library, beside the
// independent Jellyfin pages, without switching to a provider's server.
void open_stremio_hub(Fonts &fonts, Navigator &nav);

struct ProviderShortcut {
	std::string id, label;
};
// Enabled connections that asked to appear in the rail, in stored order. Two
// servers with the same friendly name gain their host so they stay distinct.
std::vector<ProviderShortcut> provider_shortcuts();

class TabBar {
public:
	explicit TabBar(Tab active) : active_(active) {}
	explicit TabBar(Hub) : youtube_root_(true) {}
	explicit TabBar(bool stremio_root) : stremio_root_(stremio_root) {}
	explicit TabBar(const std::string &provider_id) : provider_root_(true), provider_id_(provider_id) {}

	// L1 / R1 anywhere on a tab screen. True if it switched tabs.
	bool handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav);
	// Up / down / accept while the rail has focus. True if it handled the
	// press (including opening the profile picker, a service or Add service).
	bool handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav);
	// A pointer click on row `local` (or on the profile card, the index after
	// the last row). It moves the highlight and runs the row's own action in
	// the same frame, so a click on a rail row changes the page instead of
	// only marking the row and waiting for a Select that never comes.
	bool click_row(int local, Fonts &fonts, Navigator &nav);
	void update(double dt, bool focused);
	// The rail, drawn over whatever the screen painted (its backdrop).
	void draw(Renderer &r, Fonts &fonts);
	void show_toast(const std::string &text) { toast_.show(text); }

#if !defined(PRISM_CONSOLE)
	// Hit ids for the rail rows, including the profile card at profile_index().
	// Screens forward ids at or above this base to the bar. The number itself
	// is in hit_map.h, so the test decodes the same id the app registers.
	static constexpr int MOUSE_BASE = ui::MOUSE_RAIL_BASE;
	void mouse_hover(int local);
#endif

	bool profile_focused() const { return focused_ && index_ == profile_index(); }

private:
	// One row of the rail. Profile is drawn separately at the foot.
	enum Kind { ITEM_TAB, ITEM_STREMIO, ITEM_YOUTUBE, ITEM_SERVICE, ITEM_ADD, ITEM_SETTINGS };
	struct Item {
		Kind kind = ITEM_TAB;
		int tab = HOME;        // ITEM_TAB
		std::string id;        // ITEM_SERVICE
		std::string label;
		int icon = 0;
	};

	std::vector<Item> items() const;
	int profile_index() const;
	int default_index() const;
	float row_y(int index) const;
	int capacity() const;
	void keep_visible();

	Tab active_ = HOME;
	bool provider_root_ = false;
	bool stremio_root_ = false;
	bool youtube_root_ = false;
	std::string provider_id_;
	int index_ = 0;
	int offset_ = 0; // first drawn row when the rail is longer than the screen
	bool focused_ = false;
	static const int MAX_ITEMS = 28;
	float focus_[MAX_ITEMS] = {};
	ui::Toast toast_;
};

} // namespace tabs
