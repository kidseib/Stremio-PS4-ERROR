// Plex adapter. Plex exposes a JSON API under the same server the user owns;
// Prism talks to it directly with the user's X-Plex-Token. The adapter maps
// Plex metadata and playback routes onto the shared jellyfin::Item and
// jellyfin::MediaSource shapes so every existing screen keeps working.
#pragma once

#include "jellyfin.h"

#include <functional>
#include <string>
#include <vector>

namespace plex {

using providers::Connection;

// Confirms that a server address and token can read the library list. The
// detail is a sentence for the setup screen, never the token.
void validate(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done);

// Read-only and playback operations used through the Jellyfin-shaped facade.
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
void report_progress(const Connection &connection, const std::string &item_id, int64_t position_ms, bool paused,
                const char *event);
void set_played(const Connection &connection, const std::string &item_id, bool played,
                std::function<void(bool ok, const std::string &error)> done);
void clear_resume(const Connection &connection, const std::string &item_id,
                std::function<void(bool ok, const std::string &error)> done);

// Plex has no per-item favourite flag. The Prism collection remains the source
// of truth, so this reports success without inventing a server change.
void set_favorite(const Connection &connection, const std::string &item_id, bool favorite,
                std::function<void(bool ok, const std::string &error)> done);

// Artwork paths are absolute Plex paths. The image loader sends the token
// header, so no credential is added to the URL.
bool is_artwork_path(const std::string &tag);
std::string artwork_url(const std::string &base_url, const std::string &tag, const std::string &scope);

} // namespace plex
