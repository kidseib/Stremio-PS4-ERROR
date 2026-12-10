// Plex adapter. Plex exposes a JSON API under the same server the user owns;
// Prism talks to it directly with the user's X-Plex-Token. The adapter maps
// Plex metadata and playback routes onto the shared jellyfin::Item and
// jellyfin::MediaSource shapes, so every existing screen keeps working without
// knowing which server software answered.
//
// The Windows build routes a Plex connection here and a Jellyfin/Emby
// connection to jellyfin.cpp. The function names, argument lists and callback
// types match jellyfin.h one for one, so a small dispatcher can forward either
// kind (fetch_playback and report_progress included).
//
// The token is only ever sent as the X-Plex-Token request header. It is never
// part of a URL, a cache key or a log line.
#pragma once

#include "jellyfin.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace plex {

using providers::Connection;

// Plex account linking (plex.tv PIN flow) and server discovery. These calls do
// not touch a server; they only exchange the short code the user approves on
// plex.tv/link for an account token, then list the servers that token can see.
struct AccountPin {
	int id = 0;
	std::string code;
	std::string token;
};

struct AccountServer {
	std::string name;
	std::string client_id;
	std::string uri;   // best connection, without a trailing slash
	std::string token; // per-server token when Plex Home supplies one
};

using PinDone = std::function<void(bool ok, const AccountPin &pin, const std::string &error)>;
using ServersDone = std::function<void(bool ok, std::vector<AccountServer> &servers, const std::string &error)>;

void create_account_pin(const std::string &device_id, PinDone done);
void poll_account_pin(const std::string &device_id, int id, const std::string &code, PinDone done);
void fetch_account_servers(const std::string &token, const std::string &device_id, ServersDone done);

// Confirms that a server address and token can read the library list. The
// detail is a sentence for the setup screen, never the token.
void validate(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done);

// Read-only and playback operations, in the Jellyfin-shaped form the screens
// already use.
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
// The same three-argument form as the Windows Jellyfin client: the transcode
// route is negotiated for a 1080p stream.
void fetch_playback(const Connection &connection, const std::string &item_id, jellyfin::PlaybackDone done);
void search(const Connection &connection, const std::string &term, int limit, jellyfin::ItemsDone done);
void search_page(const Connection &connection, const std::string &term, int start, int limit,
		jellyfin::ItemsDone done);
void find_by_imdb(const Connection &connection, const std::string &imdb_id, jellyfin::ItemsDone done);
void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done);
// Plex has no separate media-source id in the shared shape, and its timeline
// report takes the item's rating key; the extra arguments are accepted so a
// dispatcher can call either provider and are ignored here.
void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event, const std::string &play_method = "DirectPlay");
void set_played(const Connection &connection, const std::string &item_id, bool played,
		std::function<void(bool ok, const std::string &error)> done);
void clear_resume(const Connection &connection, const std::string &item_id,
		std::function<void(bool ok, const std::string &error)> done);

// Plex has no per-item favourite flag. The Prism collection remains the source
// of truth, so this reports success without inventing a server change.
void set_favorite(const Connection &connection, const std::string &item_id, bool favorite,
		std::function<void(bool ok, const std::string &error)> done);

// Artwork paths are absolute Plex paths (Item::image_tag holds one). The image
// loader sends the connection's headers, so no credential is added to the URL.
bool is_artwork_path(const std::string &tag);
std::string artwork_url(const std::string &base_url, const std::string &tag, int max_width,
		const std::string &scope);

// The headers every Plex request and image download carries: the client
// identity Plex expects and the token, which is never put in a URL.
std::vector<std::string> request_headers(const Connection &connection);

} // namespace plex
