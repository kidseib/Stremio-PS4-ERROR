// Native Jellyfin client: authentication, libraries, items, episodes,
// playback negotiation and progress reports. No hosted add-on, no companion
// server, no middleware — the PS4 talks to the user's own Jellyfin server.
//
// The token travels in the standard Jellyfin Authorization header (the
// MediaBrowser scheme) on every request, including artwork and the video
// stream, and is never put in a URL. That is the only scheme current servers
// accept: since Jellyfin 10.11 the old X-Emby-Token header is legacy and on
// 12.x it is refused unless legacy authorization is turned on, which is why
// signing in succeeded while every following request answered 401. Direct
// play is preferred; a server transcode URL is only used when the caller asks
// for it and the server offered one (HLS is not routed through the byte
// reader).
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

// AV1 is a platform rule, not one shared answer. The console's player has no AV1
// decoder, so it skips AV1 routes and asks the server for a transcode. The PC
// build ships FFmpeg with dav1d, which decodes AV1 up to 10-bit in software, so it
// takes the file as it is. Everything that asks about AV1 asks this.
constexpr bool av1_decode_available() {
#if defined(STREMIO_PS4)
	return false;
#else
	return true;
#endif
}


using providers::Connection;

struct Auth {
	std::string token, user_id, user_name, server_name, server_version;
};

// Jellyfin Quick Connect: the server shows a short code, the user approves it
// in the server's own web UI, and Prism receives a token without asking for a
// password on the console.
struct QuickConnect {
	std::string secret, code;
	bool authenticated = false;
};

struct Library {
	// type is the server's CollectionType: "movies", "tvshows", "mixed",
	// "boxsets", "music", ... A library the user created as "Mixed Movies and
	// Shows" has no CollectionType at all; parse_views calls that "mixed",
	// because refusing it is what made 1.6.3 show only a server's first
	// category.
	std::string id, name, type;
	bool browsable() const { return type.empty() || type == "movies" || type == "tvshows" || type == "mixed"; }
	bool is_mixed() const { return type.empty() || type == "mixed"; }
};

struct Item {
	std::string id, name, type;      // "Movie", "Series", "Episode", ...
	std::string overview, series_id, series_name;
	// The server's certification ("PG-13", "TV-MA", "FSK 12"), "" when unknown.
	std::string official_rating;
	// Provider ids as the server reports them. They are what a merged title
	// may be matched on across sources; a missing id is never guessed from a
	// title alone.
	// The library (view) this item was listed under, when the server reports
	// it; used to honour a profile's library allowlist in shared paths.
	std::string library_id;
	std::string imdb_id, tmdb_id, tvdb_id;
	std::string series_imdb_id, series_tmdb_id, series_tvdb_id;
	std::string image_tag, backdrop_tag;
	// Some servers expose the backdrop on the item's parent (a series for an
	// episode, a collection for a movie) instead of the item itself.
	std::string parent_backdrop_item_id, parent_backdrop_tag;
	int year = 0;
	// DateCreated, epoch seconds; 0 when the server did not report one.
	int64_t date_created = 0;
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
	// What the copy actually contains, from MediaStreams. Empty means the server
	// did not say, which is never treated as proof either way.
	std::string video_codec, audio_codec;
	int height = 0, width = 0, audio_channels = 0;
	int64_t bitrate = 0; // bits per second, when the server reports it
	int64_t runtime_ticks = 0;
	bool supports_direct_play = false;
	bool supports_direct_stream = false;
	bool has_direct_url() const { return !direct_url.empty(); }
	// Only a transcode (HLS) route is left. The byte reader cannot open a
	// playlist/segment stream, so the UI must say so instead of failing later.
	bool transcode_only() const { return play_method == "Transcode"; }
	// False only when the server named an audio codec the PS4 decoder cannot
	// output. Unknown is allowed: refusing every unnamed copy would hide working
	// media on servers that do not report streams.
	bool audio_playable() const;
	bool video_playable() const;
	bool direct_dimensions_safe() const;
	// The AvPlayer backend only opens MP4/H.264 with an audio format it can
	// output. The default FFmpeg backend decodes the wider list in software.
	bool audio_playable_hardware() const;
	bool video_playable_hardware() const;
};

// The route Prism will use for a PlaybackInfo answer. Direct play/stream wins;
// a server-side HLS transcode is the fallback when the FFmpeg backend is in use
// (sceAvPlayer cannot open HLS). `transcode` is false for direct routes.
struct PlaybackChoice {
	const MediaSource *source = nullptr;
	bool transcode = false;
};
PlaybackChoice choose_source(const std::vector<MediaSource> &sources, bool hardware_backend, int preferred_height = 1080);

// Other copies that can actually play: bounded direct routes, then HLS
// transcodes, then remaining dimension-safe direct routes. Never raw UHD.
// Exclude only the failed route, not a distinct transcode of the same copy.
std::vector<MediaSource> fallback_sources(const std::vector<MediaSource> &sources, bool hardware_backend,
                const std::string &chosen_id, bool chosen_transcode = false, int preferred_height = 1080);

// The audio codecs the FFmpeg software decoder handles on the console. Pure and
// exposed so the play path and the tests use one list.
bool audio_codec_playable(const std::string &codec);
// The narrower list the sceAvPlayer backend can output.
bool audio_codec_playable_hardware(const std::string &codec);

// The best wide artwork for an item: its own backdrop, then a parent backdrop,
// then a cropped poster. Empty when the server published no image.
std::string artwork_backdrop(const std::string &base_url, const Item &item, int max_width,
                const std::string &scope);

// The episodes that provably belong to series_id: the server's own SeriesId
// must name that series. Episodes that name another series are dropped, so an
// episode list that carries a foreign item can never hand back another show's
// episode. A list in which the server named no series at all is returned as it
// is (older servers omit the field); a list that names only other series
// returns nothing.
std::vector<Item> owned_episodes(const std::vector<Item> &episodes, const std::string &series_id);
// The episode a show card should start: the requested season/episode when the
// list has it, otherwise the first unwatched regular episode, otherwise the
// first episode. nullptr when the list is empty.
const Item *choose_episode(const std::vector<Item> &episodes, int season, int episode);
// The episode that follows `season`/`episode` in server order, or nullptr at the
// end of the show. Never crosses into a special (season 0) by accident.
const Item *episode_after(const std::vector<Item> &episodes, int season, int episode);

// --- pure helpers (unit tested) ---------------------------------------------------

// A server's DateCreated ("2024-05-01T12:34:56.0000000Z") as epoch seconds.
// Returns 0 for a missing or malformed value: an unknown date is never replaced
// with "now", because Home's Recently Added must not invent a timestamp.
int64_t parse_created(const std::string &iso);

// Authorization header used to sign in: Jellyfin's MediaBrowser scheme with
// the client and device identity, and no token yet.
std::string login_authorization(const std::string &device_id, const std::string &version);
// The same scheme with this connection's token. Accepted by every Jellyfin
// release, including those where X-Emby-Token was removed.
std::string authorization_header(const std::string &device_id, const std::string &version, const std::string &token);
// Emby's own scheme: X-Emby-Authorization identifies the client, and the token
// travels in X-Emby-Token. Emby also accepts the MediaBrowser scheme on recent
// releases, but its documented pair is the one every release understands.
std::string emby_authorization_header(const std::string &device_id, const std::string &version,
                const std::string &token);
// Headers for an authenticated request (the token is only ever a header).
std::vector<std::string> auth_headers(const Connection &connection);

// The message used when an authenticated request answers 401: the token was
// refused, not the password (the server already accepted the sign-in).
extern const char *SESSION_REJECTED_MESSAGE;
bool session_rejected(const std::string &message);

bool parse_auth(const std::string &body, Auth &out, std::string &error);
bool parse_views(const std::string &body, std::vector<Library> &out);
bool parse_items(const std::string &body, std::vector<Item> &out);
bool parse_item(const std::string &body, Item &out);
bool parse_playback(const std::string &body, std::vector<MediaSource> &out);

std::string views_path(const std::string &user_id);
std::string items_path(const std::string &user_id, const std::string &library_id, int start, int limit);
// Newest titles of one library (a server home row).
std::string latest_path(const std::string &user_id, const std::string &library_id, int limit);
std::string latest_path(const std::string &user_id, const std::string &library_id, int start, int limit);
// In-progress items across every library the account can see.
std::string resume_path(const std::string &user_id, int limit);
std::string episodes_path(const std::string &user_id, const std::string &series_id);
std::string item_path(const std::string &user_id, const std::string &item_id);
// Server-side search: Jellyfin does the matching, Prism never pages a whole
// library to filter it locally.
std::string search_path(const std::string &user_id, const std::string &term, int limit);
// The same query at an explicit cursor. The first page keeps the 60-item
// request bound; later pages continue the server's ordering, so Search can
// reach every match without downloading a library. At most 200 per request.
std::string search_page_path(const std::string &user_id, const std::string &term, int start, int limit);
// Lookup by a provider id ("Imdb"/"Tmdb") for Watch Later recovery.
std::string provider_lookup_path(const std::string &user_id, const std::string &provider, const std::string &id, int limit);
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
using QuickConnectDone = std::function<void(bool ok, const QuickConnect &state, const std::string &error)>;
using ViewsDone = std::function<void(bool ok, std::vector<Library> &views, const std::string &error)>;
using ItemsDone = std::function<void(bool ok, std::vector<Item> &items, const std::string &error)>;
using ItemDone = std::function<void(bool ok, Item &item, const std::string &error)>;
using PlaybackDone = std::function<void(bool ok, std::vector<MediaSource> &sources, const std::string &error)>;

// Signs in. `connection.base_url` and `connection.device_id` are used.
void login(const Connection &connection, const std::string &username, const std::string &password, AuthDone done);
// Quick Connect is the password-free Jellyfin path. A server with it disabled
// answers 401 to start(); callers then fall back to login().
void quick_connect_start(const Connection &connection, QuickConnectDone done);
void quick_connect_poll(const Connection &connection, const std::string &secret, QuickConnectDone done);
void quick_connect_authenticate(const Connection &connection, const std::string &secret, AuthDone done);
void fetch_views(const Connection &connection, ViewsDone done);
void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit, ItemsDone done);
// 1.8.7: the same cursor with a server-side type filter ("Movie", "Series",
// or "" for both), so Movies and Shows can page separately without downloading
// the other type and hiding it on the client.
void fetch_items_typed(const Connection &connection, const std::string &library_id,
		const std::string &item_type, int start, int limit, ItemsDone done);
void fetch_latest(const Connection &connection, const std::string &library_id, int limit, ItemsDone done);
// The same DateCreated-descending list, paged: the only correct source for a
// "Recently Added" shelf larger than one page.
void fetch_latest_page(const Connection &connection, const std::string &library_id, int start, int limit,
		ItemsDone done);
void fetch_resume(const Connection &connection, int limit, ItemsDone done);
void fetch_episodes(const Connection &connection, const std::string &series_id, ItemsDone done);
void fetch_item(const Connection &connection, const std::string &item_id, ItemDone done);
void fetch_playback(const Connection &connection, const std::string &item_id, PlaybackDone done, int preferred_height = 1080);
void search(const Connection &connection, const std::string &term, int limit, ItemsDone done);
void search_page(const Connection &connection, const std::string &term, int start, int limit, ItemsDone done);
// Matches a Stremio library entry (IMDb id) against this server. Empty answer
// is normal: the server does not have the title.
void find_by_imdb(const Connection &connection, const std::string &imdb_id, ItemsDone done);

// Probes a saved session with GET /Users/Me and reports a sentence for the UI:
// signed in as …, token rejected, account not allowed, or the transport error.
void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done);

// Playback session lifecycle (fire and forget). `event` is "start", "progress"
// or "stop"; failures are logged at most once per call and never interrupt
// playback.
// `play_method` is what actually served the bytes (DirectPlay/DirectStream), so
// the server's dashboard shows the truth rather than always DirectPlay.
void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event, const std::string &play_method = "DirectPlay");

// Marks the item played (or not) on the server. This is the server's own watched
// state, so Prism's Mark watched can stay in step where the API supports it.
void set_played(const Connection &connection, const std::string &item_id, bool played,
                std::function<void(bool ok, const std::string &error)> done = {});

// Clears the server's resume position without changing its watched flag. Used
// by "Remove from Continue Watching"; it never deletes media.
void clear_resume(const Connection &connection, const std::string &item_id,
                std::function<void(bool ok, const std::string &error)> done = {});

// The user's own favourite flag on the server. Prism's Favorites action maps
// to this because Jellyfin has an equivalent per-item flag; Watch Later and
// Library do not, so those stay Prism-only.
std::string favorite_path(const std::string &user_id, const std::string &item_id);
void set_favorite(const Connection &connection, const std::string &item_id, bool favorite,
                std::function<void(bool ok, const std::string &error)> done = {});

} // namespace jellyfin
