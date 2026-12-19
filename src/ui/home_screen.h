// Home: a cinematic featured panel for the focused title over poster rows of
// Continue watching and the account's Board catalogs, with the left rail for
// navigation. The panel follows the selected card: backdrop, title, year,
// duration, genres, rating, synopsis and watch progress are all the title's,
// not unrelated featured content.
#pragma once

#include "../core/unified.h"
#include "card.h"
#include "components.h"
#include "screen.h"
#include "tab_bar.h"

#include <map>
#include <string>
#include <vector>

class HomeScreen : public Screen {
public:
	HomeScreen(Fonts &fonts, Navigator &nav, bool stremio_only = false);
	~HomeScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
#if defined(PRISM_SWITCH)
	// Phase 2 of the Switch port: play sdmc:/switch/prism/test.mp4 to prove the
	// console's decoder. Does nothing when that file is absent.
	void open_switch_test_video();
#endif
	// A click on a footer chip runs the same action as its key. hint_press_
	// carries it into update(), where that key is already handled.
	int hint_hover_ = -1;
	uint32_t hint_press_ = 0;
	struct Hero {
		MetaItem meta;
		bool loaded = false, failed = false, pending = false;
	};
	void rebuild_rows();
	void rebuild_stremio_rows();
	void move(int dx, int dy);
	void enter_rail(); // hands focus to the rail, keeping the artwork
	float row_top(int index) const;
	const Card *focused_card() const;
	// The card whose artwork the page shows: the focused one, or the one the
	// rail was entered from (the artwork must never blink out on Back).
	const Card *shown_card() const;
	const Hero &hero_for(const Card &c);
	void request_hero_meta(const Card &c);
	// Selective unification: fetch the included connections' continue-watching
	// rows and merge them. Nothing here runs while the master switch is off.
	void refresh_unified();
	void check_unified_selection();
	// 1.8.5: Prism's own Home categories, built from every included source.
	void fetch_source_pool(const providers::Connection &connection, int gen);
	void rebuild_prism_grouping();
	void rebuild_prism_rows();
	Card prism_card(const unified::Group &group) const;
	void play_provider_card(const Card &c);
	void play_source(const Card &card, const CardSource &source);
	// Triangle: one menu for every card, whatever provider it came from.
	void open_card_menu(const Card &c);
	void card_menu_action(int index, const Card &c);
	// A card that exists only on native services has no Stremio meta to open,
	// so its details page is the provider's own; that page offers the shared
	// All sources action, keeping the entry point independent of the source.
	void rebuild_unified_grouping();

	Fonts &fonts_;
	Navigator &navigator_;
	bool stremio_only_ = false;
	std::string policy_signature_;
	std::vector<CardRow> rows_;
	tabs::TabBar bar_;
	int focus_row_ = -1; // index into rows_, or -1 for the rail
	bool user_moved_ = false;
	Card rail_card_;          // what the page showed when Back entered the rail
	bool has_rail_card_ = false;
	int rail_from_row_ = -2;  // row Back left from (-2: not from content)
	// Stable identity for the return, so an async catalog rebuild that reorders
	// rows cannot land the user on a different title.
	std::string rail_card_id_, rail_card_type_;
	float content_scroll_ = 0;
	int seen_library_rev_ = -1, seen_board_rev_ = -1, seen_notifications_rev_ = -1;
	int seen_collections_rev_ = -1;

	// Featured panel artwork and metadata (fetch debounced, one at a time).
	float hero_h_ = theme::S(430);
	std::map<std::string, Hero> hero_cache_;
	std::string pending_hero_id_;
	float pending_hero_time_ = 0;
	float hero_retry_ = 0;
	int hero_gen_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0); // guards async callbacks

	// Unified shelf state. `unified_sources_` is the selection the current
	// requests belong to; an answer from an older generation is dropped.
	struct UnifiedSource {
		std::string id, label;
		bool loading = false, error = false;
		std::string message;
	};
	std::vector<UnifiedSource> unified_sources_;
	std::map<std::string, std::vector<unified::Item>> unified_by_source_;
	std::vector<unified::Group> unified_groups_; // still used for nothing; removed below
	// Category inputs: in-progress entries, everything a source has, and the
	// profile's saved collections. Each is grouped into Prism rows on rebuild.
	std::map<std::string, std::vector<unified::Item>> cw_by_source_;
	std::map<std::string, std::vector<unified::Item>> pool_by_source_;
	std::map<std::string, std::vector<unified::Item>> collections_by_kind_;
	int pool_gen_ = 0;
	std::map<std::string, std::vector<unified::Group>> category_groups_;
	ui::QuickMenu card_menu_;
	ui::Toast toast_;
	Card card_menu_card_;
	std::vector<ui::QuickMenu::Item> card_menu_items_;
	std::string unified_signature_, unified_status_, provider_error_;
	int unified_gen_ = 0;
	float unified_check_ = 0;
	bool unified_checked_ = false; // first pass must run even with an empty signature

#if defined(STREMIO_DEV)
	double fps_time_ = 0;
	int fps_frames_ = 0, fps_ = 0;
#endif
};
