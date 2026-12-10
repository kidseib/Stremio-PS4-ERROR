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
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	enum Action { PROFILE, REMEMBER_PROFILE, SIGN_OUT, CATALOG_SETTINGS, PLAYBACK_SETTINGS, CONNECTED_SERVICES, HOME_ROWS, THEME, PROMPT_ICONS, UI_SCALE, RAIL_MODE, PROFILE_CONTROLS, DISPLAY, PERFORMANCE, VIDEO_PLAYER, ABOUT };
	struct Item {
		Action action;
		std::string label, value;
		bool danger = false; // daisyUI btn-error look (sign-out confirmation)
		float focus = 0;
	};
	void refresh_items();
	void activate();
	void step_scale(int steps);
	void step_rail(int steps);

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::SETTINGS };
	std::vector<Item> items_;
	int index_ = 0;
	float scroll_ = 0; // pixel scroll under the pointer; pad movement keeps the focus row visible
	bool on_bar_ = false;
	float sign_out_armed_ = 0; // seconds left to confirm sign-out
	bool avplayer_ = false;
};
