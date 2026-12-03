// Primary navigation: a compact left rail with Home, Discover, Search,
// Library, Settings and the signed-in profile at the bottom. It replaces the
// bottom tab bar of earlier builds: a TV app navigates from the side, and the
// rail leaves the full screen height for artwork.
#pragma once

#include "components.h"
#include "screen.h"
#include "theme.h"

#include <cstdint>
#include <string>

namespace tabs {

enum Tab { HOME, DISCOVER, SEARCH, LIBRARY, SETTINGS, COUNT };

// Layout shared by the tab screens. The rail itself widens a little when it
// has the focus; the content inset stays fixed so nothing jumps.
inline float rail_w() { return theme::S(208); }
inline float rail_expanded_w() { return theme::S(252); }
inline float content_left() { return rail_w() + theme::S(58); }
inline float content_right() { return 1920 - theme::S(52); }
inline float content_bottom() { return 1080 - theme::S(52); }
inline float item_h() { return theme::S(62); }

// Shows `tab` as the bottom screen.
void open(Tab tab, Fonts &fonts, Navigator &nav);

class TabBar {
public:
	explicit TabBar(Tab active) : active_(active), index_(active) {}

	// L1 / R1 anywhere on a tab screen. True if it switched tabs.
	bool handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav);
	// Up / down / accept while the rail has focus. True if it handled the
	// press (including opening the profile picker).
	bool handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav);
	void update(double dt, bool focused);
	// The rail, drawn over whatever the screen painted (its backdrop).
	void draw(Renderer &r, Fonts &fonts);
	void show_toast(const std::string &text) { toast_.show(text); }

	bool profile_focused() const { return focused_ && index_ == COUNT; }

private:
	Tab active_;
	int index_;
	bool focused_ = false;
	float focus_[COUNT + 1] = {};
	float expand_ = 0; // 0..1 rail width animation
	ui::Toast toast_;
};

} // namespace tabs
