// YouTube: search public videos and play them, beside the saved servers.
//
// This is the client for the YouTube source that Settings > Connected services
// lists. It searches with YouTube's own InnerTube API (providers/youtube.h),
// then offers the one muxed H.264/AAC copy (or the HLS manifest) the player can
// open. No account is needed for either step, and nothing is stored: no watch
// position, no history, no token. Account linking needs the owner's own Google
// client (see providers/youtube_account.h) and is not part of this screen.
#pragma once

#include "../providers/youtube.h"
#include "components.h"
#include "screen.h"
#include "tab_bar.h"

#include <memory>
#include <string>
#include <vector>

class YouTubeScreen : public Screen {
public:
	YouTubeScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	void ask_query();
	void run_search();
	void play(int index);
	void set_status(const std::string &text, bool error = false);

	Fonts &fonts_;
	Navigator &nav_;
	std::vector<youtube::Video> videos_;
	std::string query_, status_;
	bool loading_ = false, status_is_error_ = false;
	int selected_ = 0; // 0 = the "Search YouTube" row, then one row per video
	int hover_ = -1;
	int gen_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	ui::Toast toast_;
};
