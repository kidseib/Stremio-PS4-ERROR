// Native Jellyfin client: authentication, libraries, items, episodes,
// playback negotiation and progress reports. No hosted add-on, no companion
// server, no middleware — the PS4 talks to the user's own Jellyfin server.
//
// The token travels in the X-Emby-Token header on every request, including
// artwork and the video stream, and is never put in a URL. Direct play is
// preferred; a server transcode URL is only used when the caller asks for it
// and the server offered one (HLS is not routed through the byte reader).
//
// Fields are mapped to milliseconds in the UI layer (Jellyfin uses 10,000
// ticks per millisecond).
#pragma once

#include "../core/json.h"
#include "../net/http.h"
#include "connection_store.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace jellyfin {

using providers::Connection;

struct Auth {
	std::string token, user_id, user_name, server_name, server_version;
};

struct Library {
	std::string id, name, type; // type: "movies", "tvshows", "boxsets", ...
};

struct Item {
	std::string id, name, type;      // "Movie", "Series", "Episode", ...
	std::string overview, series_id, series_name;
	std::string image_tag, backdrop_tag;
	int year = 0;
	int season = -1, episode = -1;
	int64_t runtime_ticks = 0;       // 10,000 per millisecond
	int64_t position_ticks = 0;      // resume position
	bool played = false;
	bool is_series() const { return type == "Series"; }
	bool is_episode() const { return type == "Episode"; }
	// "S2 · E5", or "" for a movie.
	std::string episode_label() const;
	double progress() const;         // 0..1
	int minutes_left() const;
};

struct MediaSource {
	std::string id, name, container, direct_url, transcoding_url;
	std::string play_method;         // "DirectPlay", "DirectStream", "Transcode"
	int64_t runtime_ticks = 0;
	bool supports_direct_play = false;
	bool has_direct_url() const { return !direct_url.empty(); }
};

// --- pure helpers (unit tested) ---------------------------------------------------

// Authorization header used to sign in (Jellyfin's MediaBrowser scheme).
std::string login_authorization(const std::string &device_id, const std::string &version);
// Headers for an authenticated request.
std::vector<std::string> token_headers(const std::string &token);

bool parse_auth(const std::string &body, Auth &out, std::string &error);
bool parse_views(const std::string &body, std::vector<Library> &out);
bool parse_items(const std::string &body, std::vector<Item> &out);
bool parse_item(const std::string &body, Item &out);
bool parse_playback(const std::string &body, std::vector<MediaSource> &out);

std::string views_path(const std::string &user_id);
std::string items_path(const std::string &user_id, const std::string &library_id, int start, int limit);
std::string episodes_path(const std::string &user_id, const std::string &series_id);
std::string item_path(const std::string &user_id, const std::string &item_id);
std::string image_path(const std::string &item_id, const std::string &tag, int max_width, bool backdrop);
// Full artwork URL: image_path under `base_url`, with an opaque `scope` added
// as a query parameter (the decoded-texture cache keys on the URL, and two
// accounts on one host must not share an entry). Handles existing query
// strings, so the result always has exactly one '?'.
std::string artwork_url(const std::string &base_url, const std::string &item_id, const std::string &tag,
		int max_width, bool backdrop, const std::string &scope);
std::string progress_body(const std::string &item_id, const std::string &media_source_id, int64_t position_ticks,
		bool paused, const std::string &play_method);
// A message for the UI: what actually went wrong, not "request failed".
std::string error_for(const http::Response &response, const std::string &fallback);
// A friendly server label from a base URL ("192.168.1.5:8096").
std::string server_label(const std::string &base_url);

using AuthDone = std::function<void(bool ok, const Auth &auth, const std::string &error)>;
using ViewsDone = std::function<void(bool ok, std::vector<Library> &views, const std::string &error)>;
using ItemsDone = std::function<void(bool ok, std::vector<Item> &items, const std::string &error)>;
using ItemDone = std::function<void(bool ok, Item &item, const std::string &error)>;
using PlaybackDone = std::function<void(bool ok, std::vector<MediaSource> &sources, const std::string &error)>;

// Signs in. `connection.base_url` and `connection.device_id` are used.
void login(const Connection &connection, const std::string &username, const std::string &password, AuthDone done);
void fetch_views(const Connection &connection, ViewsDone done);
void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit, ItemsDone done);
void fetch_episodes(const Connection &connection, const std::string &series_id, ItemsDone done);
void fetch_item(const Connection &connection, const std::string &item_id, ItemDone done);
void fetch_playback(const Connection &connection, const std::string &item_id, PlaybackDone done);

// Playback session lifecycle (fire and forget). `event` is "start", "progress"
// or "stop"; failures are logged at most once per call and never interrupt
// playback.
void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event);

} // namespace jellyfin
