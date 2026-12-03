// Search tab: a query field that opens the shared controller keyboard, and one
// row of results per add-on catalog that supports searching. Searches after a
// short pause once the keyboard is done, like Stremio's TV app.
#pragma once

#include "card.h"
#include "screen.h"
#include "tab_bar.h"

#include <memory>
#include <string>
#include <vector>

class SearchScreen : public Screen {
public:
	SearchScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum Area { FIELD, RESULTS, BAR };
	void open_editor();
	void move_results(int dx, int dy);
	void rebuild_rows();
	void draw_empty(Renderer &r, bool searching);

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::SEARCH };
	Area area_ = FIELD;
	std::string query_;
	float search_delay_ = -1; // seconds until the typed query is searched
	std::vector<CardRow> rows_;
	int row_ = 0;
	float content_scroll_ = 0;
	int seen_search_rev_ = -1;
	float cursor_time_ = 0;
	// The keyboard's Done callback must not touch a destroyed screen (an auth
	// change clears the stack).
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};
