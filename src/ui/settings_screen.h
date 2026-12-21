// Settings tab: profile, account (sign out), UI scale, video player choice, build info.
#pragma once

#include "screen.h"
#include "tab_bar.h"

#include <string>
#include <vector>

class SettingsScreen : public Screen {
public:
	SettingsScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum Action { PROFILE, REMEMBER_PROFILE, SIGN_OUT, CATALOG_SETTINGS, PLAYBACK_SETTINGS, CONNECTED_SERVICES, YOUTUBE, HOME_ROWS, THEME, UI_SCALE, RAIL_MODE, PROFILE_CONTROLS, DISPLAY, VIDEO_PLAYER, EXPORT_DIAGNOSTICS, VERSION, CHECK_UPDATES, AUTO_UPDATE, ABOUT, PROMPT_STYLE };
	struct Item {
		Action action;
		std::string label, value;
		bool danger = false; // daisyUI btn-error look (sign-out confirmation)
		bool header = false; // a section label, never focusable
		float focus = 0;
	};
	void refresh_items();
	void activate();
	// 2.0.1: the list scrolls by itself. The wheel moves the view and never the
	// selected row, so the list cannot snap back to the row under the pointer.
	float row_height(int i) const;
	float row_top(int i) const;
	float list_height() const;
	float view_height() const;
	void clamp_scroll();
	void reveal(int i);
	void step_scale(int steps);
	void step_rail(int steps);
	void step_row(int direction);

#if !defined(PRISM_CONSOLE)
	// The PC pointer: a click runs the row under it, the wheel walks the list.
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::SETTINGS };
	std::vector<Item> items_;
	int index_ = 0;
	float scroll_ = 0; // first pixel of the list hidden above the view
	bool on_bar_ = false;
	float sign_out_armed_ = 0; // seconds left to confirm sign-out
	bool avplayer_ = false;
#if !defined(PRISM_CONSOLE)
	static const int MOUSE_ROW = 16000; // + item index
#endif
};
