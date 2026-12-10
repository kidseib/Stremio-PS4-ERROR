// The app-facing Stremio facade: session, link (QR) login, library, add-ons,
// Continue Watching, new-episode notifications and the catalog board.
// A C++ port of the parts of stremio-core the app needs.
//
// Network results arrive on the main thread (http::poll). Screens read the
// public state each frame and compare the *_rev counters to notice changes.
#pragma once

#include "json.h"
#include "models.h"

#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// A short, stable tag for a profile id, so diagnostics can say which profile a
// Board revision belongs to without writing the account's id to a log.
inline std::string profile_fingerprint(const std::string &id) {
	if (id.empty()) return "-none-";
	uint64_t hash = 14695981039346656037ull; // FNV-1a offset basis
	for (unsigned char c : id) {
		hash ^= c;
		hash *= 1099511628211ull;
	}
	char out[9];
	snprintf(out, sizeof out, "%08x", (unsigned)(hash >> 32) ^ (unsigned)hash);
	return out;
}

struct BoardRow {
	std::string title, url;
	std::vector<MetaItem> items;
	bool loading = true;
	std::string error;
	int revision = 0;
	size_t status_index = 0;
};

struct CatalogStatus {
	std::string addon, name, title, type, id, mapping;
	int weight = 0;
	size_t order = 0; // one-based, zero for catalogs outside Board
	bool visible = false, hidden = false, failed = false, unmatched = false;
};

struct BoardSyncStatus {
	std::string source = "Waiting";
	std::string message = "Waiting for account data";
	// Which response supplied order/names/visibility (server, cache, manifest)
	// and what shape the server's catalogWeights had, so a fallback is not
	// mistaken for a server that deliberately returned defaults.
	std::string weights_origin = "none", server_weights = "unknown";
	size_t installed_addons = 0, invalid_weights = 0;
	int64_t last_success = 0;
	std::vector<CatalogStatus> catalogs;
};

struct AccountProfile {
	std::string id, name;
	bool pin = false, selected = false;
};

// Discover (stremio-core CatalogWithFilters): one add-on catalog at a time,
// picked by type, catalog and its filter (genre, year...), loaded a page at
// a time.
struct Discover {
	std::vector<std::string> types;          // movie and series first, then A-Z
	std::string type;
	std::vector<std::string> catalogs;       // the type's catalogs (names)
	int catalog = 0;
	std::vector<std::string> filter_options; // the catalog's genres, years...; "" = All
	std::string filter;
	std::vector<MetaItem> items;
	bool loading = false, has_more = false;
	std::string error;
};

struct LinkLogin {
	bool active = false;
	std::string code, link, qr_url;
	std::string status;
	bool error = false;
};

class Stremio {
public:
	void init(); // loads the saved session

#if defined(STREMIO_DEV)
	// Desktop testing without an account: no Stremio API calls; a small
	// sample library and the public Cinemeta add-on. Never saves a session.
	void start_demo();
	// Sample roster for checking the "Who's watching?" layout without an
	// account. Development builds only; the PS4 package never contains it.
	void start_demo_profiles();
	bool demo_profiles() const { return demo_profiles_; }
#endif

	bool logged_in() const { return !auth_key_.empty(); }
	std::string user_email() const { return user_["email"].as_string(""); }
	// The active profile's id (the account owner's when master_id_ is empty).
	std::string profile_id() const { return user_["_id"].as_string(master_id_); }
	void logout();
	std::string profile_label() const;
	std::vector<AccountProfile> profiles() const;
	// True once the account's profile list (names, PINs) has arrived.
	bool profiles_known() const { return !profile_roster_.items().empty(); }
	void switch_profile(const std::string &id, const std::string &pin);
	bool switching_profile() const { return switching_profile_; }
	const std::string &profile_error() const { return profile_error_; }

	// "Who's watching?" on launch: pending until the picker (or a single-profile
	// account) settles it. A successful switch bumps profile_switch_rev, which
	// tells the shell not to ask again.
	bool startup_profile_pending() const { return startup_profile_pending_; }
	void request_startup_profile();
	void mark_profile_ready() { startup_profile_pending_ = false; }

	// "Remember last profile" (default off). When on, the picker preselects the
	// last profile and signs in to it at launch, unless it is locked: a PIN is
	// always asked for. Stored beside the session, per account.
	bool remember_profile() const { return remember_profile_; }
	void set_remember_profile(bool on);
	const std::string &remembered_profile() const { return remembered_profile_; }

	// QR / link login (stremio-core models/link.rs).
	void start_link_login();
	void stop_link_login();
	const LinkLogin &link() const { return link_; }

	// Library + add-ons, then the board and notifications.
	void refresh();
	void refresh_catalogs();
	bool catalog_syncing() const { return pending_board_syncs_ > 0; }
	const BoardSyncStatus &board_status() const { return board_status_; }
	bool clear_catalog_cache();
	bool export_diagnostics() const;

	// stremio-core ContinueWatchingPreview: in-progress items plus items with
	// new episodes, newest first.
	std::vector<const LibraryItem *> continue_watching() const;
	int notification_count(const std::string &meta_id) const;

	const std::vector<BoardRow> &board() const { return board_; }

	// Search (stremio-core CatalogsWithExtra with the "search" extra): one row
	// per add-on catalog that supports searching. "" clears the results.
	void search(const std::string &query);
	const std::vector<BoardRow> &search_results() const { return search_; }
	const std::string &search_query() const { return search_query_; }
	// Discover: discover_open() loads the first catalog the first time;
	// discover_select() switches type / catalog / filter ("" type: keep).
	const Discover &discover() const { return discover_; }
	void discover_open();
	void discover_select(const std::string &type, int catalog, const std::string &filter);
	void discover_load_more();
	bool addons_loaded() const { return addons_loaded_; }

	bool library_loaded() const { return library_loaded_; }
	const std::string &library_error() const { return library_error_; }
	const std::string &addons_error() const { return addons_error_; }
	const std::string &board_error() const { return board_error_; }

	// Meta details from the first add-on that provides them.
	using MetaCallback = std::function<void(bool ok, const MetaItem &meta, const std::string &error)>;
	void request_meta(const std::string &type, const std::string &id, MetaCallback cb);

	// Poster for a library item that arrived without one. Asked from the same
	// meta add-ons the details page uses, then kept in poster-cache.json, so a
	// card falls back to its letter tile only when the answer really has none.
	std::string poster_for(const std::string &id) const;
	void resolve_missing_posters();
	// Streams for one video from every add-on that provides them:
	// `on_addon` once per add-on, then `on_done`.
	using StreamsCallback = std::function<void(const std::string &addon, std::vector<StreamItem> &streams, const std::string &error)>;
	// Subtitles from every add-on with the "subtitles" resource; `stream`
	// (optional) adds its filename / size / hash so add-ons can match it.
	using SubtitlesCallback = std::function<void(std::vector<SubtitleItem> &subtitles)>;
	void request_subtitles(const std::string &type, const std::string &video_id, const StreamItem *stream,
			SubtitlesCallback on_addon);
	void request_streams(const std::string &type, const std::string &video_id, StreamsCallback on_addon,
			std::function<void()> on_done, const std::string &preferred_addon = "");
	const LibraryItem *library_item(const std::string &id) const;
	// Marks an existing library entry watched/unwatched. Returns false when the
	// title is not in the Stremio library, so the caller can say so truthfully.
	bool set_watched(const std::string &meta_id, const std::string &video_id, bool watched);

	// The library page (stremio-core LibraryWithFilters): items that aren't
	// removed, of `type` ("" = all types), in `sort` order.
	enum class LibrarySort { LAST_WATCHED, NAME, TIMES_WATCHED };
	std::vector<const LibraryItem *> library(const std::string &type, LibrarySort sort) const;
	// The types in the library: movie and series first, then the rest A-Z.
	std::vector<std::string> library_types() const;
	bool in_library(const std::string &id) const;
	// ActionCtx::AddToLibrary / RemoveFromLibrary.
	void add_to_library(const MetaItem &meta);
	void remove_from_library(const std::string &id);

	// Player session: port of the library parts of stremio-core's player.rs.
	// Returns the resume position (ms) for `video_id`, 0 = from the start.
	int64_t player_start(const std::string &meta_id, const std::string &video_id, const MetaItem *meta);
	void player_time_changed(int64_t time_ms, int64_t duration_ms); // ~1/s while playing
	void player_seeked(int64_t time_ms, int64_t duration_ms);
	void player_stop();
	void suspend_catalogs(bool suspend);
	bool playing() const { return player_active_; }

	// Main-thread tick (link polling).
	void update(double dt);

	// Bumped whenever the corresponding state changes.
	int auth_rev = 0, library_rev = 0, board_rev = 0, notifications_rev = 0, search_rev = 0, discover_rev = 0;
	// Bumped when a profile switch succeeds (see startup_profile_pending).
	int profile_switch_rev = 0;

private:
	using ApiCallback = std::function<void(bool ok, const Json &result, const std::string &error)>;
	void call_api(const std::string &method, const Json &body, ApiCallback cb);
	void call_link_api(const std::string &method, const std::string &query, ApiCallback cb);
	void fetch_json(const std::string &url, std::function<void(bool ok, const Json &json, const std::string &error)> cb, bool stream_request = false);

	void apply_auth(const Json &result);
	void save_session();
	void load_profile_prefs();
	void save_profile_prefs();
	void reset_account_data();
	void sync_library();
	void sync_addons();
	void sync_user();
	void after_sync(bool board_dependency);
#if defined(STREMIO_DEV)
	void add_extra_addons(std::vector<std::string> urls, std::function<void()> done);
#endif
	void load_board();
	void fetch_board_rows();
	// Fetches meta for unrated library items, bounded per sync, so a restricted
	// profile can judge a title whose library entry carries no certification.
	void fetch_certifications();
	// Loads each row's catalog URL into its items; answers are dropped once
	// `current` is false (a newer board / search). Bumps `rev` per answer.
	void fetch_rows(std::vector<BoardRow> &rows, int &rev, std::function<bool()> current);
	std::vector<BoardRow> search_;
	std::string search_query_;
	int search_gen_ = 0;
	// Discover's selectable lists from the add-ons; keeps the selection when
	// it's still there.
	void discover_rebuild();
	void discover_lists(const std::string &catalog_key);
	std::string discover_catalog_key() const;
	void discover_fetch(bool next_page);
	Discover discover_;
	bool discover_opened_ = false;
	std::vector<std::pair<size_t, size_t>> discover_sources_; // the type's catalogs: (add-on, catalog) indices
	int discover_gen_ = 0;
	void pull_notifications();
	void poll_link();
	int64_t cw_time(const LibraryItem &item) const;

	bool demo_ = false;
	std::string auth_key_;
	// Details can open while a profile switch is still fetching its add-ons.
	// Keep those lookups until the collection arrives instead of answering "no
	// add-on" and making the screen fail for good.
	std::vector<std::function<void()>> pending_addon_requests_;
	void flush_pending_addon_requests();
	Json user_;
	Json board_cache_;
	BoardSyncStatus board_status_;
	bool user_sync_ok_ = false, profile_mismatch_ = false, library_syncing_ = false;
	std::string master_key_, master_id_, profile_error_;
	Json profile_roster_;
	bool switching_profile_ = false;
	bool startup_profile_pending_ = false;
	bool remember_profile_ = false;
	std::string remembered_profile_;
	bool demo_profiles_ = false; // STREMIO_DEV fixture, see start_demo_profiles()
#if defined(STREMIO_DEV)
	std::string demo_active_profile_ = "demo-owner"; // never in a release build
#endif
	std::string board_error_;
	int gen_ = 0; // bumped on logout: responses for the old session are dropped

	std::map<std::string, LibraryItem> library_;
	std::map<std::string, std::string> poster_cache_; // id -> poster URL ("" = asked, none)
	std::set<std::string> poster_requests_;            // ids asked in this session
	void load_poster_cache();
	void save_poster_cache();
	std::set<std::string> certification_requests_; // ids already asked about this session
	bool library_loaded_ = false;
	std::string library_error_;
	std::vector<Addon> addons_;
	bool addons_loaded_ = false;
	std::string addons_error_;
	int pending_board_syncs_ = 0;

	struct Notif {
		int count = 0;
		int64_t newest = 0;
	};
	std::map<std::string, Notif> notifications_;
	std::vector<BoardRow> board_;
	int board_generation_ = 0;
	size_t next_board_row_ = 0;
	size_t board_requests_ = 0;

	void push_library_item(LibraryItem item);
	void player_push_throttled();
	unsigned catalogs_suspended_ = 0; // one lease per overlapping player
	bool player_active_ = false;
	LibraryItem player_item_;
	std::string player_video_id_;
	bool player_has_meta_ = false;
	MetaItem player_meta_;
	double player_last_push_ = 0;

	LinkLogin link_;
	int link_gen_ = 0;
	double link_poll_in_ = 0;
	double link_age_ = 0;
	bool link_polling_ = false;
};

Stremio &stremio();
