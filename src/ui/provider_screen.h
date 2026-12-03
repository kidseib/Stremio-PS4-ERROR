// A connected service's own home: libraries, a paged poster grid and episodes,
// all straight from the provider (Jellyfin today). This is the independent
// browsing path — it never touches the Stremio account and never aggregates.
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

private:
	void load_libraries();
	void select_library(int index);
	void load_items();
	void load_more();
	void rebuild_cards();
	void open_selected();
	void move(int dx, int dy);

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
	// Counts down only while this screen is the one being updated, so returning
	// from the player refreshes the resume positions once playback has stopped.
	float refresh_in_ = 0;
	// Answers carry the request they belong to: switching library while a page
	// is in flight must not let the old answer overwrite the new list.
	int request_gen_ = 0;
	bool focus_on_rail_ = false;
	std::string status_, error_;
	std::string pending_play_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	ui::Toast toast_;
};
