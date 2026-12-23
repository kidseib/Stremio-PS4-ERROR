#include "connection_store.h"

#include "../core/json.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>

namespace providers {
namespace {

const int STORE_VERSION = 1;
const char *STORE_FILE = "connections.json";

std::string trim(const std::string &s) {
	const size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return std::string();
	const size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
	for (char &c : s) c = (char)tolower((unsigned char)c);
	return s;
}

// Appends a new connection in a way that never reuses an old id: the counter
// is seeded from the clock and a per-install value, and collisions within one
// process are impossible.
std::string make_id() {
	static uint64_t counter = 0;
	const uint64_t now = (uint64_t)(platform::now() * 1000000.0) ^ (uint64_t)platform::unix_time() << 20;
	uint64_t x = now + (++counter * 0x9E3779B97F4A7C15ULL);
	x ^= x >> 33;
	x *= 0xff51afd7ed558ccdULL;
	x ^= x >> 33;
	char out[17];
	snprintf(out, sizeof(out), "%016llx", (unsigned long long)x);
	return out;
}

Json connection_to_json(const Connection &c) {
	Json j = Json::object();
	j.set("id", c.id);
	j.set("kind", std::string(kind_name(c.kind)));
	j.set("label", c.label);
	j.set("base_url", c.base_url);
	j.set("username", c.username);
	j.set("user_id", c.user_id);
	j.set("token", c.token);
	j.set("device_id", c.device_id);
	j.set("enabled", c.enabled);
	j.set("in_rail", c.in_rail);
	j.set("include_unified", c.include_unified);
	j.set("order", c.order);
	return j;
}

Kind parse_kind(const std::string &name) {
	if (name == "Stremio") return Kind::STREMIO;
	if (name == "Plex") return Kind::PLEX;
	if (name == "Emby") return Kind::EMBY;
	if (name == "YouTube") return Kind::YOUTUBE;
	return Kind::JELLYFIN; // the only server kind that existed before 1.2.2
}

Connection connection_from_json(const Json &j) {
	Connection c;
	c.id = j["id"].as_string();
	c.kind = parse_kind(j["kind"].as_string("Jellyfin"));
	c.label = j["label"].as_string();
	c.base_url = j["base_url"].as_string();
	c.username = j["username"].as_string();
	c.user_id = j["user_id"].as_string();
	c.token = j["token"].as_string();
	c.device_id = j["device_id"].as_string();
	c.enabled = j["enabled"].as_bool(true);
	c.in_rail = j["in_rail"].as_bool(true);
	c.include_unified = j["include_unified"].as_bool(false);
	c.order = (int)j["order"].as_int(-1);
	return c;
}

} // namespace

const char *kind_name(Kind kind) {
	switch (kind) {
		case Kind::STREMIO: return "Stremio";
		case Kind::JELLYFIN: return "Jellyfin";
		case Kind::PLEX: return "Plex";
		case Kind::EMBY: return "Emby";
		case Kind::YOUTUBE: return "YouTube";
	}
	return "Jellyfin";
}

bool implemented(Kind kind) { return kind == Kind::STREMIO || kind == Kind::JELLYFIN || kind == Kind::EMBY || kind == Kind::PLEX; }

bool is_server(Kind kind) { return kind == Kind::JELLYFIN || kind == Kind::PLEX || kind == Kind::EMBY; }

namespace {

bool normalize_impl(const std::string &input, int default_port, std::string &out, std::string &error) {
	out.clear();
	error.clear();
	std::string s = trim(input);
	if (s.empty()) {
		error = "Enter the server address";
		return false;
	}
	if (s.find_first_of(" \t\r\n") != std::string::npos) {
		error = "The address cannot contain spaces";
		return false;
	}
	const size_t scheme_end = s.find("://");
	const bool explicit_scheme = scheme_end != std::string::npos;
	std::string scheme, rest;
	if (!explicit_scheme) {
		scheme = "http";
		rest = s; // "192.168.1.5:8096" is a host, not a path
	} else {
		scheme = lower(s.substr(0, scheme_end));
		rest = s.substr(scheme_end + 3);
	}
	s.swap(rest);
	if (scheme != "http" && scheme != "https") {
		error = "Use an http:// or https:// address";
		return false;
	}
	// Split off a base path, and refuse query/fragment: they are not part of a
	// server address and usually mean a copied link.
	const size_t cut = s.find_first_of("?#");
	std::string path;
	if (cut != std::string::npos) {
		error = s[cut] == '?' ? "Use the server address only, without ?query"
							  : "Use the server address only, without #fragment";
		return false;
	}
	if (!explicit_scheme && default_port > 0) {
		const size_t slash_for_port = s.find('/');
		const std::string host_part = slash_for_port == std::string::npos ? s : s.substr(0, slash_for_port);
		if (host_part.find(':') == std::string::npos) {
			s.insert(slash_for_port == std::string::npos ? s.size() : slash_for_port,
					":" + std::to_string(default_port));
		}
	}
	const size_t slash = s.find('/');
	if (slash != std::string::npos) {
		path = s.substr(slash);
		s.erase(slash);
	}
	if (s.empty()) {
		error = "Enter the server address";
		return false;
	}
	if (s.find('@') != std::string::npos) {
		error = "Do not put a username or password in the address";
		return false;
	}
	// Host: lower-case, port kept as written.
	const size_t colon = s.rfind(':');
	std::string host = colon == std::string::npos ? s : s.substr(0, colon);
	const std::string port = colon == std::string::npos ? std::string() : s.substr(colon);
	if (host.empty()) {
		error = "Enter the server address";
		return false;
	}
	for (char c : host) {
		if (!isalnum((unsigned char)c) && c != '-' && c != '.' && c != '_' && c != '[' && c != ']' && c != ':') {
			error = "That does not look like a server address";
			return false;
		}
	}
	host = lower(host);
	// Trailing slashes on a base path are noise; Jellyfin appends its own.
	while (!path.empty() && path.back() == '/') path.pop_back();
	if (!path.empty() && path[0] != '/') path = "/" + path;
	out = scheme + "://" + host + port + path;
	return true;
}

} // namespace

bool normalize_base_url(const std::string &input, std::string &out, std::string &error) {
	return normalize_impl(input, 0, out, error);
}

bool normalize_base_url(const std::string &input, Kind kind, std::string &out, std::string &error) {
	const int port = kind == Kind::PLEX ? 32400 : (kind == Kind::JELLYFIN || kind == Kind::EMBY) ? 8096 : 0;
	return normalize_impl(input, port, out, error);
}

std::string new_id() { return make_id(); }

std::string new_device_id(Kind kind) {
	// Stable-looking, provider-recognisable, unique per install: Jellyfin shows
	// it under the user's devices.
	const char *prefix = "PRISM-PS4-";
	if (kind == Kind::STREMIO) prefix = "PRISM-STREMIO-";
	else if (kind == Kind::PLEX) prefix = "PRISM-PLEX-";
	else if (kind == Kind::EMBY) prefix = "PRISM-EMBY-";
	else if (kind == Kind::YOUTUBE) prefix = "PRISM-YOUTUBE-";
	return std::string(prefix) + make_id();
}

// An address saved by an older build or written by hand can end in a slash;
// every provider route already starts with one, so "https://host//Users" would
// be asked for and refused by the server.
void trim_base_url(std::string &url) {
	while (url.size() > 7 && url.back() == '/') url.pop_back();
}

void Store::assign_missing() {
	// Orders are explicit, including 0: a saved first connection must not be
	// mistaken for "no order" and moved behind the second one on reload.
	int highest = -1;
	for (Connection &c : list_) {
		if (c.id.empty()) c.id = make_id();
		if (c.device_id.empty()) c.device_id = new_device_id(c.kind);
		if (c.label.empty()) c.label = c.username.empty() ? kind_name(c.kind) : c.username;
		if (is_server(c.kind)) trim_base_url(c.base_url);
		if (c.order >= 0) highest = std::max(highest, c.order);
	}
	next_order_ = std::max(next_order_, highest + 1);
	for (Connection &c : list_) {
		if (c.order < 0) c.order = next_order_++;
	}
}

void Store::set(std::vector<Connection> list) {
	list_ = std::move(list);
	next_order_ = 0;
	// Keep explicit orders; give the rest a slot after the highest one.
	assign_missing();
}

bool Store::load(const std::string &path) {
	list_.clear();
	next_order_ = 0;
	std::string text;
	if (!platform::read_file(path, text)) return true; // no file yet: first run
	Json j = Json::parse(text);
	if (j.is_null() || !j.is_object() || !j["connections"].is_array()) {
		const std::string keep = path + ".bad";
		platform::remove_file(keep);
		platform::replace_file(path, keep); // keep what the user had
		return false;
	}
	next_order_ = (int)j["next_order"].as_int(0);
	for (const Json &jc : j["connections"].elements()) {
		if (!jc.is_object()) continue;
		Connection c = connection_from_json(jc);
		if (c.id.empty()) continue;
		list_.push_back(std::move(c));
	}
	assign_missing();
	return true;
}

bool Store::save(const std::string &path) const {
	Json root = Json::object();
	root.set("version", STORE_VERSION);
	root.set("next_order", next_order_);
	Json list = Json::array();
	for (const Connection &c : list_) list.push(connection_to_json(c));
	root.set("connections", list);
	const std::string temp = path + ".tmp";
	if (!platform::write_file(temp, root.dump())) return false;
	if (platform::replace_file(temp, path)) return true;
	// A filesystem without rename: write in place, but only after the temp
	// file exists (so a failure to write never truncates the original).
	return platform::write_file(path, root.dump());
}

std::string Store::to_json() const {
	Json root = Json::object();
	root.set("version", STORE_VERSION);
	root.set("next_order", next_order_);
	Json list = Json::array();
	for (const Connection &c : list_) list.push(connection_to_json(c));
	root.set("connections", list);
	return root.dump();
}

bool Store::from_json(const std::string &text) {
	Json j = Json::parse(text);
	if (j.is_null() || !j["connections"].is_array()) return false;
	std::vector<Connection> list;
	for (const Json &jc : j["connections"].elements()) {
		if (jc.is_object()) list.push_back(connection_from_json(jc));
	}
	set(std::move(list));
	return true;
}

Connection *Store::find(const std::string &id) {
	for (Connection &c : list_) {
		if (c.id == id) return &c;
	}
	return nullptr;
}

const Connection *Store::find(const std::string &id) const {
	for (const Connection &c : list_) {
		if (c.id == id) return &c;
	}
	return nullptr;
}

Connection Store::add(Connection connection) {
	if (connection.id.empty()) connection.id = make_id();
	if (connection.device_id.empty()) connection.device_id = new_device_id(connection.kind);
	if (connection.label.empty()) connection.label = connection.username.empty() ? kind_name(connection.kind) : connection.username;
	if (is_server(connection.kind)) trim_base_url(connection.base_url);
	// A new connection goes last, never on a slot already in the file.
	for (const Connection &c : list_) next_order_ = std::max(next_order_, c.order + 1);
	connection.order = next_order_++;
	list_.push_back(connection);
	return connection;
}

bool Store::remove(const std::string &id) {
	const auto it = std::find_if(list_.begin(), list_.end(), [&](const Connection &c) { return c.id == id; });
	if (it == list_.end()) return false;
	list_.erase(it);
	return true;
}

bool Store::rename(const std::string &id, const std::string &label) {
        const size_t first = label.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return false;
        const size_t last = label.find_last_not_of(" \t\r\n");
        Connection *c = find(id);
        if (!c) return false;
        c->label = label.substr(first, last - first + 1);
        return true;
}

bool Store::update(const Connection &connection) {
	for (Connection &c : list_) {
		if (c.id == connection.id) {
			c = connection;
			return true;
		}
	}
	return false;
}

std::vector<const Connection *> Store::rail_shortcuts() const {
	std::vector<const Connection *> out;
	for (const Connection &c : list_) {
		if (c.enabled && c.in_rail) out.push_back(&c);
	}
	std::sort(out.begin(), out.end(), [](const Connection *a, const Connection *b) { return a->order < b->order; });
	return out;
}

namespace {
Store g_store;
std::string store_path() { return platform::data_dir() + STORE_FILE; }
} // namespace

Store &store() { return g_store; }

bool load_store() { return g_store.load(store_path()); }

bool save_store() { return g_store.save(store_path()); }

} // namespace providers
