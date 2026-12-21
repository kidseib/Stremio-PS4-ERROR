// "This profile": which destinations and services the active profile sees,
// which it may open at all, and the parent PIN that guards those choices.
//
// The screen is the only place these rules change. It refuses to open its
// controls while a parent PIN is set until that PIN is entered, so a restricted
// profile cannot simply widen its own access; a parent switches to their own
// profile (or enters the PIN) to change it.
#pragma once

#include "../core/profile_controls.h"
#include "screen.h"
#include "tab_bar.h"

#include <memory>
#include <string>
#include <vector>

class ProfileControlsScreen final : public Screen {
public:
	ProfileControlsScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	enum Kind { DESTINATION, SERVICE, INCLUDE, INCLUDE_STREMIO, STREMIO, AGE, UNRATED, LIBRARY, PIN, UNIFIED };
	struct Row {
		Kind kind = DESTINATION;
		std::string key; // destination key or connection id
		std::string label, value;
		profile_controls::Access access = profile_controls::Access::SHOWN;
		float focus = 0;
	};

	void rebuild();
	void save();
	void cycle(int direction);
	void activate();
	void ask_pin(bool setting_new);
	void ask_pin_to_unlock();
	std::string window_title() const;

	Fonts &fonts_;
	Navigator &nav_;
	tabs::TabBar bar_{ tabs::SETTINGS };
	std::vector<Row> rows_;
	profile_controls::Settings settings_;
	int index_ = 0;
	bool locked_ = false;
	bool asked_ = false;
	bool libraries_asked_ = false;
	int libraries_pending_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	int clear_armed_ = 0;
	std::string status_;
	bool status_error_ = false;
	bool on_bar_ = false;
};
