// "Who's watching?" — the full-screen profile picker shown after sign-in.
//
// It lists the account's real Stremio profiles (names from the account; the
// avatar is the initial, since Stremio profiles carry no picture). A profile
// with a PIN asks for it with a keypad; the switch itself is the account's
// own AuthenticateProfile call, so Kids profiles keep their restrictions. The
// picker never falls back to the account owner when a locked profile was
// chosen: a failed authentication keeps the user here with the error.
#pragma once

#include "screen.h"

#include <string>
#include <vector>

class ProfileScreen : public Screen {
public:
	// `startup`: the launch picker (finishing opens Home). False: opened from
	// the rail to switch profiles mid-session.
	ProfileScreen(Fonts &fonts, Navigator &nav, bool startup);
	~ProfileScreen();
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	enum Mode { PICK, PIN, BUSY };
	struct Tile {
		std::string id, name;
		bool pin = false, selected = false;
		float focus = 0;
		float x = 0, y = 0, w = 0, h = 0;
	};
	void rebuild();
	void layout();
	void activate();
	void finish();
	void submit_pin();

	Fonts &fonts_;
	Navigator &nav_;
	bool startup_;
	std::vector<Tile> tiles_;
	Mode mode_ = PICK;
	int selected_ = 0;
	std::string target_id_;
	std::string digits_ = "0000";
	int digit_ = 0;
	float time_ = 0;
	std::string status_;
	bool status_is_error_ = false;
	bool waiting_ = false;
	int seen_auth_rev_ = -1;
	int seen_switch_rev_ = -1;
	float appear_ = 0;
	float roster_wait_ = 0; // seconds spent with no roster and a pending request
	bool auto_tried_ = false; // "remember last profile" is decided once per launch
};
