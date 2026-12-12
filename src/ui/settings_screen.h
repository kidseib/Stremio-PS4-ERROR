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
	enum Action { PROFILE, REMEMBER_PROFILE, SIGN_OUT, CATALOG_SETTINGS, PLAYBACK_SETTINGS, CONNECTED_SERVICES, YOUTUBE, HOME_ROWS, THEME, UI_SCALE, RAIL_MODE, PROFILE_CONTROLS, DISPLAY, VIDEO_PLAYER, EXPORT_DIAGNOSTICS, VERSION, CHECK_UPDATES, AUTO_UPDATE, ABOUT };
	struct Item {
		Action action;
		std::string label, value;
		bool danger = false; // daisyUI btn-error look (sign-out confirmation)
		bool header = false; // a section label, never focusable
		float focus = 0;
	};
	void refresh_items();
	void activate();
	void step_scale(int steps);
	void step_rail(int steps);
	void step_row(int direction);

#if !defined(STREMIO_PS4)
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
	bool on_bar_ = false;
	float sign_out_armed_ = 0; // seconds left to confirm sign-out
	bool avplayer_ = false;
#if !defined(STREMIO_PS4)
	static const int MOUSE_ROW = 16000; // + item index
#endif
};
