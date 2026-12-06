// Saved provider connections: native Jellyfin, Emby and Plex servers,
// independent of the Stremio session.
//
// One file, `<data dir>/connections.json`, versioned and written atomically
// (temp file + rename), so an interrupted save never leaves a half file. A
// file that cannot be parsed is kept as `connections.json.bad` and the app
// starts with no connections rather than overwriting what the user had.
//
// Identity rules (from the 1.5.0 mission):
//   * `id` is generated once and never reused: it is the key for saved
//     playback positions, artwork caches and the rail, so reordering or
//     renaming a connection cannot change which media it points at.
//   * Provider kind, server URL, account id and display label are separate
//     fields. Two servers with the same label stay separate connections.
//   * The token is only ever sent as a request header; it is never part of a
//     label, a cache key or a log line.
//
// Storage protection is the platform's: the PS4 data folder is per-title and
// not readable by other applications, but this file is *not* encrypted. Say
// so in the UI rather than implying more.
#pragma once

#include <string>
#include <vector>

namespace providers {

// Implemented providers come first. YOUTUBE names a client that is searched
// from its own row and is not stored as a connection; a stored file that names
// one is parsed but never routed.
enum class Kind { STREMIO, JELLYFIN, PLEX, EMBY, YOUTUBE };

const char *kind_name(Kind kind); // "Stremio", "Jellyfin", "Plex", "Emby", "YouTube"
// True for the kinds this build can actually talk to.
bool implemented(Kind kind);
// True for a self-hosted media server (Jellyfin, Emby or Plex).
bool is_server(Kind kind);

struct Connection {
	std::string id;       // stable, random, never reused
	Kind kind = Kind::JELLYFIN;
	std::string label;    // editable friendly name
	std::string base_url; // normalized: scheme://host[:port][/path], no trailing slash
	std::string username; // account name as shown to the user
	std::string user_id;  // provider's own account id
	std::string token;    // access token (header only)
	std::string device_id; // stable per connection, sent as Jellyfin DeviceId
	bool enabled = true;      // participates in browsing at all
	bool in_rail = true;      // shows its shortcut in the navigation rail
	bool include_unified = false; // opt-in: part of unified views
	int order = 0;            // rail / settings order, low first

	bool valid() const { return !id.empty() && !base_url.empty(); }
};

// "192.168.1.5:8096" -> "http://192.168.1.5:8096"; keeps a base path
// ("https://host/jellyfin/") and drops trailing slashes. Rejects non-HTTP
// schemes, embedded credentials and query/fragment parts, and returns a
// message the settings screen can show.
bool normalize_base_url(const std::string &input, std::string &out, std::string &error);
// The same, with the service's usual port for a bare host: Jellyfin/Emby 8096,
// Plex 32400. An explicit scheme or port always wins.
bool normalize_base_url(const std::string &input, Kind kind, std::string &out, std::string &error);

// A new stable id (16 lower-case hex characters).
std::string new_id();
// A device id Jellyfin can use to tell this install apart.
std::string new_device_id(Kind kind);

class Store {
public:
	// Reads the file if there is one. Returns false only when a file existed
	// and could not be used (it is then preserved as .bad).
	bool load(const std::string &path);
	bool save(const std::string &path) const;

	// Replaces the list (load calls this, tests too), assigning missing ids
	// and orders.
	void set(std::vector<Connection> list);
	const std::vector<Connection> &all() const { return list_; }

	Connection *find(const std::string &id);
	const Connection *find(const std::string &id) const;
	// Adds and returns the stored copy (with id/order assigned).
	Connection add(Connection connection);
	bool remove(const std::string &id);
	bool update(const Connection &connection); // by id
	// Changes only the display label. The id, URL, account and token stay put;
	// surrounding whitespace is dropped and an empty name is refused.
	bool rename(const std::string &id, const std::string &label);
	// Enabled connections in rail order.
	std::vector<const Connection *> rail_shortcuts() const;

	// The JSON form (versioned); exposed for tests and diagnostics.
	std::string to_json() const;
	bool from_json(const std::string &text);

private:
	void assign_missing();
	std::vector<Connection> list_;
	int next_order_ = 0;
};

// The application's store (loaded once at startup).
Store &store();
bool load_store();
bool save_store();

} // namespace providers
