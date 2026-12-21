// One title from a connected service: wide artwork, synopsis, resume state and
// the actions that matter (play / resume, or the episode list for a show).
//
// It is a pushed screen over the provider grid, so Back returns to the same
// library and card; nothing here reads or writes the Stremio account.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "screen.h"
#include "tab_bar.h"
#include "theme.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class ProviderDetailsScreen : public Screen {
public:
	ProviderDetailsScreen(Fonts &fonts, Navigator &nav, providers::Connection connection, jellyfin::Item item,
			bool standalone);
	~ProviderDetailsScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
	void on_show() override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
#endif

private:
	void load();
	// The title's art chain, built when the item arrives (not per frame).
	void rebuild_art();
	void activate();
	void open_all_sources(); // one shared resolver/details page for this title
	void toggle_collection(bool favorite);
	std::string stremio_id() const;

	Fonts &fonts_;
	Navigator &nav_;
	providers::Connection connection_;
	jellyfin::Item item_;
	bool standalone_ = false;
	bool loading_ = false;
	int pending_ = -1; // a play request is out
	float refresh_in_ = 0;
	std::string status_;
	bool status_is_error_ = false;
	std::shared_ptr<int> alive_;
	bool saved_watch_later_ = false, saved_favorite_ = false;
	std::vector<std::string> art_urls_;
	tabs::TabBar bar_;
};

// Shared with the provider grid so both paths use the same negotiation, player
// arguments and progress reporting.
void play_provider_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection,
		const jellyfin::Item &item, std::weak_ptr<int> alive, std::function<void()> opened,
		std::function<void(const std::string &error)> failed);
void open_provider_episodes(Fonts &fonts, Navigator &nav, const providers::Connection &connection,
		const jellyfin::Item &series, bool standalone);
