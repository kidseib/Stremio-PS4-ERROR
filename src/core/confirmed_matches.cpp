#include "confirmed_matches.h"

#include "../platform/platform.h"
#include "json.h"

#include <cstdio>
#include <map>

namespace confirmed_matches {
namespace {

struct Store {
	bool loaded = false;
	std::map<std::string, std::vector<Match>> by_meta;
};

Store &store() {
	static Store s;
	return s;
}

std::string test_path;
std::string store_path() {
	if (!test_path.empty()) return test_path;
	return platform::data_dir() + "/confirmed_matches.json";
}

Json encode(const Match &m) {
	Json o = Json::object();
	o.set("connection_id", m.connection_id);
	o.set("item_id", m.item_id);
	o.set("type", m.type);
	o.set("season", m.season);
	o.set("episode", m.episode);
	o.set("title", m.title);
	o.set("year", m.year);
	o.set("library_id", m.library_id);
	o.set("rating", m.rating);
	o.set("profile_id", m.profile_id);
	return o;
}

Match decode(const Json &v) {
	Match m;
	m.connection_id = v["connection_id"].as_string("");
	m.item_id = v["item_id"].as_string("");
	m.type = v["type"].as_string("");
	m.season = (int)v["season"].as_int(-1);
	m.episode = (int)v["episode"].as_int(-1);
	m.title = v["title"].as_string("");
	m.year = (int)v["year"].as_int(0);
	m.library_id = v["library_id"].as_string("");
	m.rating = v["rating"].as_string("");
	m.profile_id = v["profile_id"].as_string("");
	return m;
}

void load() {
	Store &s = store();
	if (s.loaded) return;
	s.loaded = true;
	std::string text;
	if (!platform::read_file(store_path(), text)) return;
	const Json root = Json::parse(text);
	if (!root.is_object()) return;
	const Json &titles = root["titles"];
	if (!titles.is_object()) return;
	for (const auto &entry : titles.items()) {
		const Json &list = entry.second;
		if (!list.is_array()) continue;
		std::vector<Match> matches;
		for (size_t i = 0; i < list.size(); i++) {
			const Json &v = list[i];
			if (!v.is_object()) continue;
			Match m = decode(v);
			if (m.connection_id.empty() || m.item_id.empty()) continue;
			matches.push_back(std::move(m));
		}
		if (!matches.empty()) s.by_meta[entry.first] = std::move(matches);
	}
}

bool save() {
	const Store &s = store();
	Json root = Json::object();
	root.set("version", 1);
	Json titles = Json::object();
	for (const auto &entry : s.by_meta) {
		Json list = Json::array();
		for (const Match &m : entry.second) list.push(encode(m));
		titles.set(entry.first, list);
	}
	root.set("titles", titles);
	const std::string path = store_path();
	// Write to a sibling first so a crash cannot truncate the store.
	if (!platform::write_file(path + ".tmp", root.dump())) return false;
	if (std::rename((path + ".tmp").c_str(), path.c_str()) != 0) {
		platform::write_file(path, root.dump());
	}
	return true;
}

} // namespace

namespace {

// An episode mapping is one that names a season, an episode or the episode kind.
bool episode_level(const Match &m) {
	return m.season >= 0 || m.episode >= 0 || m.type == "episode" || m.type == "Episode";
}

} // namespace

bool remember(const std::string &meta_id, const Match &match) {
	if (meta_id.empty() || match.connection_id.empty() || match.item_id.empty()) return false;
	load();
	std::vector<Match> &list = store().by_meta[meta_id];
	for (Match &existing : list) {
		// One entry per service and episode slot: a second episode of the same
		// show must not replace the first one's answer.
		if (existing.connection_id == match.connection_id && existing.season == match.season &&
				existing.episode == match.episode) {
			existing = match;
			return save();
		}
	}
	list.push_back(match);
	return save();
}

const Match *find(const std::string &meta_id, const std::string &connection_id, int season, int episode) {
	load();
	auto it = store().by_meta.find(meta_id);
	if (it == store().by_meta.end()) return nullptr;
	for (const Match &m : it->second) {
		if (m.connection_id != connection_id) continue;
		if (season < 0) {
			// A movie or a series page: never answered by a stored episode.
			if (!episode_level(m)) return &m;
			continue;
		}
		if (episode_level(m) && m.season == season && m.episode == episode) return &m;
	}
	return nullptr;
}

std::vector<Match> all(const std::string &meta_id) {
	load();
	auto it = store().by_meta.find(meta_id);
	if (it == store().by_meta.end()) return {};
	return it->second;
}

bool forget(const std::string &meta_id, const std::string &connection_id) {
	load();
	auto it = store().by_meta.find(meta_id);
	if (it == store().by_meta.end()) return false;
	auto &list = it->second;
	for (size_t i = 0; i < list.size(); i++) {
		if (list[i].connection_id == connection_id) {
			list.erase(list.begin() + (long)i);
			if (list.empty()) store().by_meta.erase(it);
			return save();
		}
	}
	return false;
}

size_t size() {
	load();
	return store().by_meta.size();
}

void set_store_path_for_tests(const std::string &path) {
	store() = Store();
	test_path = path;
}

} // namespace confirmed_matches
