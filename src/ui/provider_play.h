// Playing one item from one connection, shared by the provider page and the
// unified Home shelf. The selected connection is copied into the request and
// the player, so progress always goes back to the server that served the bytes
// even if the connection is edited, disabled or removed while it plays.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "card.h"
#include "screen.h"

#include <functional>
#include <memory>
#include <string>

namespace provider_play {

// Negotiates a source and pushes PlayerScreen. `failed` receives a sentence for
// the UI; nothing is pushed when negotiation fails. `alive` guards a screen that
// may have been popped while the request was in flight.
void play(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
		std::weak_ptr<int> alive, std::function<void()> opened, std::function<void(const std::string &error)> failed);

// Provider-neutral entry point for a card source: a Jellyfin source plays on
// its own connection; a Stremio source opens the normal details/streams flow.
// `failed` is called for an unavailable or no-longer-allowed source.
// `exhausted` (optional) runs after every copy on this connection has failed,
// so the caller can try the next provider without returning to the menu.
//
// 1.8.4: `guard` is the calling screen's lifetime. The request keeps its own
// reference alive until the answer arrives (the 1.8.2 entry point owned it only
// for the duration of the call, so the callback always saw it expired and
// played nothing), while the guard still cancels after the screen is gone.
void open(Fonts &fonts, Navigator &nav, const Card &card, const CardSource &source,
		std::function<void(const std::string &error)> failed, std::weak_ptr<int> guard = {},
		std::function<void()> exhausted = {}, std::function<void()> opened = {});

// Continues a show on the server that is playing it: fetches the series' own
// episode order, takes the episode after `season`/`episode`, re-negotiates its
// best direct source and replaces the completed player. `opened` stops the old
// session; this function owns the navigation. `failed` also reports the natural
// end of the show ("This was the last episode.") so the caller can simply exit.
void play_next(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const std::string &series_id,
		const std::string &series_name, int season, int episode, std::weak_ptr<int> alive,
		std::function<void()> opened, std::function<void(const std::string &error)> failed,
		const std::string &series_meta_id = "");

} // namespace provider_play
