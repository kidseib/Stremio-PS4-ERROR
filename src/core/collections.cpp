#include "collections.h"

#include "../platform/platform.h"
#include "json.h"
#include "profile_controls.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>

namespace collections {
namespace {

struct Store {
	bool loaded = false;
	std::string loaded_profile;
	std::map<std::string, std::vector<Entry>> lists; // by key()
	int revision = 0;
};

Store &store() {
	static Store s;
	return s;
}

std::string test_path, test_profile;
std::string store_path() {
	if (!test_path.empty()) return test_path;
	return platform::data_dir() + "/collections.json";
}

std::string profile_id() {
	if (!test_profile.empty()) return test_profile;
	// 1.9.0: collections follow the same Prism profile key as the settings, so
	// a Jellyfin-only install keeps them and a Stremio profile keeps its data.
	return profile_controls::active_profile_id();
}

const char *key(Kind kind) {
        switch (kind) {
                case Kind::WatchLater: return "watch_later";
                case Kind::Favorites: return "favorites";
                case Kind::Library: return "library";
                case Kind::Watched: return "watched";
                case Kind::HiddenProgress: return "hidden_progress";
        }
        return "watch_later";
}

Json encode(const Entry &e) {
	Json o = Json::object();
	o.set("meta_id", e.meta_id);
	o.set("provider_id", e.provider_id);
	o.set("item_id", e.item_id);
	o.set("type", e.type);
	o.set("title", e.title);
	o.set("year", e.year);
	o.set("rating", e.rating);
	o.set("poster", e.poster);
	{
		Json headers = Json::array();
		for (const std::string &h : e.poster_headers) headers.push(h);
		o.set("poster_headers", headers);
	}
	o.set("added_at", e.added_at);
	return o;
}

Entry decode(const Json &v) {
	Entry e;
	e.meta_id = v["meta_id"].as_string("");
	e.provider_id = v["provider_id"].as_string("");
	e.item_id = v["item_id"].as_string("");
	e.type = v["type"].as_string("");
	e.title = v["title"].as_string("");
	e.year = (int)v["year"].as_int(0);
	e.rating = v["rating"].as_string("");
	e.poster = v["poster"].as_string("");
	const Json &headers = v["poster_headers"];
	if (headers.is_array()) {
		for (size_t i = 0; i < headers.size(); i++) {
			if (headers[i].is_string()) e.poster_headers.push_back(headers[i].as_string(""));
		}
	}
	e.added_at = v["added_at"].as_int(0);
	return e;
}

bool same(const Entry &a, const Entry &b) {
	// A shared external id identifies the title across services. This keeps one
	// saved movie "saved" when it is opened from another server, and lets the
	// entry re-point at whichever server is reachable now.
	if (!a.meta_id.empty() && a.meta_id == b.meta_id) return true;
	if (!a.provider_id.empty() || !b.provider_id.empty()) {
		return a.provider_id == b.provider_id && a.item_id == b.item_id;
	}
	return false;
}

void load() {
	Store &s = store();
	const std::string profile = profile_id();
	if (s.loaded && s.loaded_profile == profile) return;
	s = Store();
	s.loaded = true;
	s.loaded_profile = profile;
	std::string text;
	if (!platform::read_file(store_path(), text)) return;
	const Json root = Json::parse(text);
	if (!root.is_object()) return;
	const Json &profiles = root["profiles"];
	if (!profiles.is_object()) return;
	Json mine = profiles[profile];
	// 1.8.x used "default" for the no-Stremio case; the local profile keeps
	// those saved titles rather than starting empty. A household that only
	// used Prism while signed in also keeps the last account's collections
	// visible after sign-out; the next local save makes the local store
	// authoritative, so removing one of those titles cannot bring it back.
	if (!mine.is_object() && profile == "local") {
		mine = profiles["default"];
		if (!mine.is_object()) {
			std::string source = root["last_profile"].as_string("");
			// Files written before 1.9.0 have no marker. A single saved profile
			// is unambiguous, so a signing-out household keeps that store; with
			// several accounts we never borrow another person's list.
			if (source.empty() && profiles.is_object() && profiles.size() == 1) {
				for (const auto &entry : profiles.items()) source = entry.first;
			}
			if (!source.empty() && source != "local") mine = profiles[source];
		}
	}
	if (!mine.is_object()) return;
	for (const char *k : { "watch_later", "favorites", "library", "watched", "hidden_progress" }) {
		const Json &list = mine[k];
		if (!list.is_array()) continue;
		std::vector<Entry> entries;
		for (size_t i = 0; i < list.size(); i++) {
			if (!list[i].is_object()) continue;
			Entry e = decode(list[i]);
			if (e.meta_id.empty() && e.item_id.empty()) continue;
			entries.push_back(std::move(e));
		}
		s.lists[k] = std::move(entries);
	}
}

bool save() {
	Store &s = store();
	Json root = Json::object();
	root.set("version", 1);
	Json profiles = Json::object();
	std::string text;
	std::string last_profile;
	if (platform::read_file(store_path(), text)) {
		const Json existing = Json::parse(text);
		if (existing.is_object()) {
			if (existing["profiles"].is_object()) profiles = existing["profiles"];
			last_profile = existing["last_profile"].as_string("");
		}
	}
	if (profile_id() != "local") last_profile = profile_id();
	Json mine = profiles[profile_id()];
	if (!mine.is_object()) mine = Json::object();
	for (const char *k : { "watch_later", "favorites", "library", "watched", "hidden_progress" }) {
		Json list = Json::array();
		auto it = s.lists.find(k);
		if (it != s.lists.end()) {
			for (const Entry &e : it->second) list.push(encode(e));
		}
		mine.set(k, list);
	}
	profiles.set(profile_id(), mine);
	root.set("profiles", profiles);
	if (!last_profile.empty()) root.set("last_profile", last_profile);
	const std::string path = store_path();
	if (!platform::write_file(path + ".tmp", root.dump())) return false;
	if (std::rename((path + ".tmp").c_str(), path.c_str()) != 0) platform::write_file(path, root.dump());
	s.revision++;
	return true;
}

} // namespace

std::vector<Entry> list(Kind kind) {
	load();
	auto it = store().lists.find(key(kind));
	if (it == store().lists.end()) return {};
	std::vector<Entry> out = it->second;
	// Most recently saved first, then by title, so the grid is stable.
	std::stable_sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
		if (a.added_at != b.added_at) return a.added_at > b.added_at;
		return a.title < b.title;
	});
	return out;
}

bool contains(Kind kind, const Entry &entry) {
	load();
	auto it = store().lists.find(key(kind));
	if (it == store().lists.end()) return false;
	for (const Entry &e : it->second) {
		if (same(e, entry)) return true;
	}
	return false;
}

bool add(Kind kind, const Entry &entry) {
	if (entry.meta_id.empty() && entry.item_id.empty()) return false;
	load();
	std::vector<Entry> &entries = store().lists[key(kind)];
	for (Entry &e : entries) {
		if (same(e, entry)) {
			// Refresh display metadata without moving the saved time.
			const int64_t saved_at = e.added_at;
			e = entry;
			e.added_at = saved_at;
			return save();
		}
	}
	Entry stored = entry;
	if (stored.added_at == 0) stored.added_at = (int64_t)std::time(nullptr);
	entries.push_back(std::move(stored));
	return save();
}

bool remove(Kind kind, const Entry &entry) {
	load();
	auto it = store().lists.find(key(kind));
	if (it == store().lists.end()) return false;
	std::vector<Entry> &entries = it->second;
	for (size_t i = 0; i < entries.size(); i++) {
		if (same(entries[i], entry)) {
			entries.erase(entries.begin() + (long)i);
			return save();
		}
	}
	return false;
}

int revision() {
	load();
	return store().revision;
}

void set_store_path_for_tests(const std::string &path) {
	store() = Store();
	test_path = path;
}

void set_profile_for_tests(const std::string &profile_id) {
	store() = Store();
	test_profile = profile_id;
}

void clear_for_tests() {
	store() = Store();
}

} // namespace collections
