// A connected service's own home: the server's libraries as visible
// categories, a per-server home of useful rows, and a paged poster grid.
// Everything comes straight from the provider (Jellyfin today) and is scoped to
// one connection: the page never touches the Stremio account and never
// aggregates two servers.
//
// 1.7.0 fixes the two things that made a server look like it had one category:
//   * mixed libraries (no CollectionType) were filtered out in load_libraries();
//   * L1/R1 were consumed by the rail's tab switch before the library handler.
// It also adds the category chips and the home rows, so every library the
// account can browse is visible and reachable without guessing a gesture.
//
// The rail keeps the app's primary pages and shows this connection as its own
// shortcut; Back from the content focuses that shortcut, and returning lands
// on the same library, card and scroll.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "card.h"
#include "screen.h"
#include "tab_bar.h"

#include <memory>
#include <string>
#include <vector>

class ProviderScreen : public Screen {
public:
	// `standalone` is the no-Stremio path: the page is pushed from Connected
	// Services, so Back pops to that list and no rail is drawn.
	ProviderScreen(Fonts &fonts, Navigator &nav, std::string connection_id, bool standalone = false);
	~ProviderScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
	void on_show() override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

#if !defined(PRISM_CONSOLE)
	// The footer chips are click targets on the PC; a click queues the key.
	int hint_hover_ = -1;
	uint32_t queued_ = 0;
#endif

private:
	// Home is a server's landing page (resume + newest per library); Grid is one
	// library's paged titles. The chips switch between them.
	enum View { HOME, GRID };
	enum Zone { CHIPS, CONTENT, RAIL };

	// One row of the server home. A failed or empty row keeps its title and a
	// readable status, so one unavailable library cannot blank the page.
	struct HomeRow {
		std::string key, title, library_id;
		std::vector<jellyfin::Item> items;
		std::vector<Card> cards;
		std::string status;
		bool loading = false, error = false;
		int selected = 0;
		float scroll = 0;
		int gen = 0;
	};

	void load_libraries();
	void select_library(int index, bool show_grid);
	void load_items(bool keep_window = false);
	void load_more();
	void rebuild_cards();
	void load_home();
	void refresh_home_row(int index);
	void load_rows();
	void open_item(const jellyfin::Item &item);
	void open_selected();
	void open_home_item();
	void move(int dx, int dy);
	void move_home(int dx, int dy);
	void cycle_chip(int step);
	bool open_chip();
	void begin_reauth();
	int home_columns() const;
	float home_pitch() const;
	float home_row_height(const HomeRow &row) const;
	void clamp_home_rows();

	Fonts &fonts_;
	Navigator &nav_;
	bool standalone_ = false;
	std::string connection_id_;
	providers::Connection connection_;
	tabs::TabBar bar_;

	std::vector<jellyfin::Library> libraries_;
	int library_ = 0;
	std::vector<jellyfin::Item> items_;
	std::vector<Card> cards_;
	int selected_ = 0;
	float scroll_ = 0;
	bool loading_libraries_ = true, loading_items_ = false;
	bool loading_more_ = false, no_more_ = false;
	// Answers carry the request they belong to: switching library while a page
	// is in flight must not let the old answer overwrite the new list.
	int request_gen_ = 0;
	int home_gen_ = 0;
	bool focus_on_rail_ = false;
	View view_ = HOME;
	Zone zone_ = CONTENT;
	// 0 is the home chip; 1..n map to libraries_[chip - 1].
	int chip_ = 0;
	std::vector<HomeRow> rows_;
	int row_ = 0;
	float rows_scroll_ = 0;
	// The last failure was a refused session token, not a transport error and
	// not "this account may not open that". Triangle then re-authenticates.
	bool auth_error_ = false;
	std::string status_, error_;
	std::string pending_play_;
	bool first_show_ = true;
	std::vector<float> chip_focus_; // one animation value per chip (Home + libraries)
	// Chip labels and widths, measured once per library list and UI scale
	// instead of every frame: shaping a label is not free.
	std::vector<std::string> chip_labels_;
	std::vector<float> chip_widths_;
	int chip_scale_ = 0;
	void rebuild_chip_layout();
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	ui::QuickMenu card_menu_;
	Card card_menu_card_;
	std::vector<ui::QuickMenu::Item> card_menu_items_;
	ui::Toast toast_;
};
