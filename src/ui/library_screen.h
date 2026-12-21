// Library tab (stremio-core LibraryWithFilters): every title in the user's
// library as a poster grid, filtered by type (All / Movies / Series / ...)
// and sorted by last watched, name or times watched.
#pragma once

#include "../core/unified.h"
#include "card.h"
#include "screen.h"
#include "tab_bar.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class LibraryScreen : public Screen {
public:
	LibraryScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	enum Zone { FILTERS, GRID, BAR };
	// A pill of the filter row: a type ("" = all) or a sort order.
	struct Chip {
		std::string label, type;
		int sort = -1; // a Stremio::LibrarySort, or -1 for a type chip
		float x = 0, w = 0, focus = 0;
	};
	// Rebuilds the chips and cards from the library; `keep_selection` keeps
	// the focused title (by id) when it's still there.
	void rebuild(bool keep_selection);
	void move(int dx, int dy);
	void activate_chip();
	bool chip_active(const Chip &c) const;
	// Unified "Continue" chip (1.8.2): Stremio and the permitted servers'
	// in-progress titles, one card per confidently matched title.
	void load_continue();
	void build_continue();
	// Universal Library: the first page of every permitted server view is
	// merged with Stremio's library, so "All" is not Stremio-only.
	void load_server_library();
	void ensure_server_library();
	void open_card(const Card &card);

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::LIBRARY };
	std::vector<Chip> chips_;
	std::vector<Card> cards_;
	Zone zone_ = GRID;
	bool user_moved_ = false;
	ui::QuickMenu menu_;
	Card menu_card_;
	std::vector<ui::QuickMenu::Item> menu_items_;
	ui::Toast toast_;
	int chip_ = 0, selected_ = 0;
	float scroll_ = 0;
	float wheel_scroll_ = 0; // pixel scroll under the pointer; pad movement clears it
	std::string status_; // instead of the grid: loading, error, empty
	bool status_is_error_ = false;
	int seen_library_rev_ = -1, seen_notifications_rev_ = -1;
	std::string policy_signature_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	int seen_collections_rev_ = -1;
	int continue_gen_ = 0;
	bool continue_loaded_ = false, continue_loading_ = false;
	std::string continue_note_;
	std::vector<Card> continue_cards_;
	std::vector<unified::Item> continue_local_;
	std::map<std::string, std::vector<unified::Item>> continue_by_source_;
	int server_gen_ = 0;
	bool server_loaded_ = false, server_loading_ = false;
	std::string server_note_, server_signature_;
	std::vector<unified::Item> server_items_;
};
