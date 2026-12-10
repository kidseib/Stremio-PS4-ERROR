// Search tab: a query field that opens the shared controller keyboard, a
// source filter (All sources, Stremio, or one connected service), and results:
// one row per searching Stremio catalog plus one row per Jellyfin server asked.
//
// 1.8.1: connected Jellyfin servers are searched natively (server-side
// SearchTerm). Requests are bounded, cancellable and generation-checked, so an
// old query can never overwrite a newer one, and a blocked or disabled service
// is never asked and never shown. Independent of Unified Home.
#pragma once

#include "../providers/jellyfin.h"
#include "../providers/youtube.h"
#include "card.h"
#include "components.h"
#include "screen.h"
#include "tab_bar.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class SearchScreen : public Screen {
public:
	SearchScreen(Fonts &fonts, Navigator &nav, bool youtube_only = false);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
	bool wants_text_input() const override {
#if defined(_WIN32)
		return area_ == FIELD; // direct typing on the query field
#else
		return false;          // PS4 and Linux use the on-screen keyboard
#endif
	}
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_down(int target, float x, float y) override;
	void mouse_drag(int target, float x, float y) override;
	void mouse_up(int target, float x, float y) override;
	void mouse_wheel(float delta) override;
	void mouse_right_click(int target, float x, float y) override;
#endif

private:
	enum Area { FIELD, RESULTS, BAR };
	struct Service {
		std::string id, label;
	};

	void open_editor();
	void move_results(int dx, int dy);
	void rebuild_rows();
	void draw_empty(Renderer &r, bool searching);
	void refresh_filters();
	void run_search();
	void load_more(const std::string &service_id);
	void cycle_filter(int step);
	bool service_allowed(const std::string &id) const;
	bool stremio_offered() const; // Stremio is not hidden or blocked for this profile
	bool youtube_allowed() const; // this profile may see unrated YouTube results
	int service_base() const { return stremio_offered() ? 2 : 1; }
	int youtube_filter() const { return service_base() + (int)services_.size(); }
	CardRow row_for_service(const Service &service) const;
#if !defined(STREMIO_PS4)
	void apply_menu(ui::TextMenu::Action action);
#endif

	Fonts &fonts_;
	Navigator &navigator_;
	bool youtube_only_ = false;
	tabs::TabBar bar_;
	Area area_ = FIELD;
	// The query is one real text field: caret, selection, clipboard, word motion.
	ui::TextField field_;
	float search_delay_ = -1; // seconds until the typed query is searched
	std::vector<CardRow> rows_;      // assembled view (Stremio + services)
	std::vector<CardRow> service_rows_; // one row per asked server
	CardRow youtube_row_;              // native YouTube results for the current query
	bool youtube_loading_ = false;
	std::vector<Service> services_;  // permitted, enabled connections
	int filter_ = 0;                 // 0 = All sources, 1 = Stremio, 2+ = services_[filter_-2]
	std::string filter_signature_;
	std::string policy_signature_;
	int service_gen_ = 0;            // stale-answer guard for server requests
	int service_loading_ = 0;        // requests still out
	// Per-server cursor for results beyond the first bounded page. The UI never
	// downloads a whole library: it asks the server for the next slice.
	std::map<std::string, int> service_next_;
	std::map<std::string, bool> service_more_;
	std::map<std::string, bool> service_more_loading_;
	std::string searched_query_;     // the query the current answers belong to
	ui::QuickMenu menu_;
	Card menu_card_;
	std::vector<ui::QuickMenu::Item> menu_items_;
	int row_ = 0;
	float content_scroll_ = 0;
	float wheel_scroll_ = 0; // pixel scroll under the pointer; pad movement clears it
	float field_scroll_ = 0; // horizontal scroll of the query field
	bool dragging_text_ = false;
#if !defined(STREMIO_PS4)
	ui::TextMenu menu_;
	int menu_hover_ = -1;
#endif
	int seen_search_rev_ = -1;
	float cursor_time_ = 0;
	ui::Toast toast_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};
