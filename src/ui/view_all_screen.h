// View All (1.8.7): a catalog that never ends at an arbitrary number. Every
// shared Home category opens here, and Discover's provider-neutral browse uses
// it too. Pages are fetched only as the owner moves toward the end of what is
// already loaded, per library, with a small in-flight bound; the catalog is
// exhausted, never cut off.
#pragma once

#include "../core/unified.h"
#include "../providers/connection_store.h"
#include "card.h"
#include "screen.h"

#include <memory>
#include <string>
#include <vector>

class ViewAllScreen : public Screen {
public:
	enum class Mode { Recent, Movies, Shows, Continue, WatchLater, Favorites };
	static const char *mode_key(Mode mode);
	static Mode mode_from_key(const std::string &key);

	ViewAllScreen(Fonts &fonts, Navigator &nav, std::string title, Mode mode);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	// One library on one server, read front to back. `offset` only moves when a
	// page comes back, so a failed request can be retried without skipping.
	struct Feed {
		providers::Connection connection;
		std::string label, view_id;
		int offset = 0;
		bool exhausted = false, failed = false, requesting = false;
	};
	void seed_local();
	void seed_provider_views();
	void seed_resume();
	void pump();
	void request_page(int feed_index);
	void append(std::vector<unified::Item> items);
	void rebuild_cards(bool keep_selection);
	void move(int dx, int dy);
	void activate();
	void restart_feeds();
	bool accepts(const unified::Item &item) const;
	Card card_for(const unified::Group &group) const;
	std::string empty_text() const;

	Fonts &fonts_;
	Navigator &nav_;
	std::string title_;
	Mode mode_;
	std::vector<Feed> feeds_;
	std::vector<unified::Item> items_;
	std::vector<unified::Group> groups_;
	std::vector<Card> cards_;
	std::vector<float> focus_;

	ui::QuickMenu menu_;
	Card menu_card_;
	std::vector<ui::QuickMenu::Item> menu_items_;
	ui::Toast toast_;
	int selected_ = 0;
	float scroll_ = 0;
	float wheel_scroll_ = 0; // pixel scroll under the pointer; pad movement clears it
	int inflight_ = 0;
	int start_cursor_ = 0;
	bool demand_ = false;
	bool started_views_ = false;
	bool finished_seeding_ = false;
	bool status_is_error_ = false;
	std::string status_;
	std::string policy_signature_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	int generation_ = 0;
};
