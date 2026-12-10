// One call for every saved server, whatever software answers.
//
// Jellyfin and Emby are served by jellyfin.cpp; Plex by plex.cpp. Both adapters
// speak the same shapes (jellyfin::Item, jellyfin::MediaSource,
// jellyfin::Library) and the same argument lists, so a screen asks this header
// and never branches on the kind. A connection that is not a server is refused
// with a readable sentence rather than a silent failure.
//
// The token of either kind travels only as a request header. auth_headers()
// builds the right one for the connection it is given: the MediaBrowser scheme
// for Jellyfin and Emby, X-Plex-Token for Plex.
#pragma once

#include "jellyfin.h"

#include <functional>
#include <string>
#include <vector>

namespace provider_client {

using providers::Connection;

// True when this connection is a Plex server (the only kind with its own
// adapter). False for Jellyfin, Emby and anything else.
bool is_plex(const Connection &connection);

// The request headers that carry this connection's credentials.
std::vector<std::string> auth_headers(const Connection &connection);

// Artwork URL for one item. `tag` is the server's own image identifier
// (Jellyfin's tag, Plex's absolute path); `scope` keeps two accounts on one
// host apart in the texture cache.
std::string artwork_url(const Connection &connection, const std::string &item_id, const std::string &tag,
		int max_width, bool backdrop, const std::string &scope);

// The Jellyfin-shaped operations, forwarded to the right adapter.
void fetch_views(const Connection &connection, jellyfin::ViewsDone done);
void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit,
		jellyfin::ItemsDone done);
void fetch_items_typed(const Connection &connection, const std::string &library_id, const std::string &item_type,
		int start, int limit, jellyfin::ItemsDone done);
void fetch_latest(const Connection &connection, const std::string &library_id, int limit, jellyfin::ItemsDone done);
void fetch_latest_page(const Connection &connection, const std::string &library_id, int start, int limit,
		jellyfin::ItemsDone done);
void fetch_resume(const Connection &connection, int limit, jellyfin::ItemsDone done);
void fetch_episodes(const Connection &connection, const std::string &series_id, jellyfin::ItemsDone done);
void fetch_item(const Connection &connection, const std::string &item_id, jellyfin::ItemDone done);
void fetch_playback(const Connection &connection, const std::string &item_id, jellyfin::PlaybackDone done);
void search(const Connection &connection, const std::string &term, int limit, jellyfin::ItemsDone done);
void search_page(const Connection &connection, const std::string &term, int start, int limit,
		jellyfin::ItemsDone done);
void find_by_imdb(const Connection &connection, const std::string &imdb_id, jellyfin::ItemsDone done);
void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done);

// Watch position and session state. `event` is "start", "progress" or "stop".
void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event, const std::string &play_method = "DirectPlay");
} // namespace provider_client
