#include "artwork.h"

#include "../core/json.h"
#include "../core/system_profile.h"
#include "../platform/platform.h"
#include "../platform/threads.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <thread>

namespace artwork {
namespace {

// One saved picture. `key` is the hash of its URL, which is also its file name
// and the "artfile:" identifier used in a card's candidate list.
struct Entry {
	std::string url;
	std::string title; // what the picture belongs to, for the name match
	std::string file;  // name inside the data folder
	size_t bytes = 0;
	uint64_t used = 0; // larger = more recently saved or used
};

struct State {
	threads::Mutex lock;
	std::map<std::string, Entry> by_key;    // key -> entry
	std::map<std::string, std::string> by_id; // meta id -> best picture URL
	std::map<std::string, std::string> by_name; // normalized title -> key
	size_t bytes = 0;
	uint64_t clock = 0;
	bool loaded = false, dirty = false;
	bool saving = false; // a background index write is in flight
	double last_save = -1;
};

State &state() {
	// 2.0.10: heap-owned so the background index writer can never race a
	// static destructor at process exit (the OS reclaims it).
	static State *s = new State();
	return *s;
}

std::string index_path() { return platform::data_dir() + "artwork-index.json"; }

// FNV-1a 64: stable between runs and platforms, and short enough for a file
// name. Not a security function; it only keys a cache.
uint64_t hash64(const std::string &text) {
	uint64_t h = 1469598103934665603ULL;
	for (unsigned char c : text) {
		h ^= c;
		h *= 1099511628211ULL;
	}
	return h;
}

std::string key_of(const std::string &url) {
	char key[24];
	snprintf(key, sizeof(key), "%016llx", (unsigned long long)hash64(url));
	return key;
}

// Lower case, letters and digits only: "Dune: Part Two" == "dune part two".
std::string normalize(const std::string &title) {
	std::string out;
	out.reserve(title.size());
	for (unsigned char c : title) {
		if (c < 128 && isalnum(c)) out += (char)tolower(c);
	}
	return out;
}

bool same_url(const std::vector<std::string> &urls, const std::string &url) {
	return std::find(urls.begin(), urls.end(), url) != urls.end();
}

void add(std::vector<std::string> &urls, const std::string &url) {
	if (!url.empty() && !same_url(urls, url)) urls.push_back(url);
}

void save_locked() {
	State &s = state();
	Json root = Json::object();
	root.set("v", 1);
	Json entries = Json::object();
	for (const auto &kv : s.by_key) {
		Json e = Json::object();
		e.set("url", kv.second.url).set("title", kv.second.title).set("file", kv.second.file)
				.set("bytes", (int64_t)kv.second.bytes).set("used", (int64_t)kv.second.used);
		entries.set(kv.first, e);
	}
	Json ids = Json::object();
	for (const auto &kv : s.by_id) ids.set(kv.first, kv.second);
	root.set("entries", entries).set("ids", ids);
	s.dirty = false;
	if (!platform::write_file(index_path(), root.dump())) {
		platform::log("artwork: could not write the cache index");
	}
}

// Removes the least recently used files while the folder is over its budget.
// Called with the lock held; the file removal is cheap.
void trim_locked() {
	State &s = state();
	const size_t limit = limit_bytes(); // 0 removes every entry
	while (s.bytes > limit && !s.by_key.empty()) {
		auto oldest = s.by_key.begin();
		for (auto it = s.by_key.begin(); it != s.by_key.end(); ++it) {
			if (it->second.used < oldest->second.used) oldest = it;
		}
		platform::remove_file(platform::data_dir() + oldest->second.file);
		s.bytes -= std::min(s.bytes, oldest->second.bytes);
		const std::string name = normalize(oldest->second.title);
		const auto named = s.by_name.find(name);
		if (named != s.by_name.end() && named->second == oldest->first) s.by_name.erase(named);
		s.by_key.erase(oldest);
		s.dirty = true;
	}
}

std::string extension_of(const std::string &body) {
	if (body.size() > 8 && (unsigned char)body[0] == 0x89 && body.compare(1, 3, "PNG") == 0) return "png";
	if (body.size() > 3 && (unsigned char)body[0] == 0xFF && (unsigned char)body[1] == 0xD8) return "jpg";
	if (body.size() > 12 && body.compare(0, 4, "RIFF") == 0 && body.compare(8, 4, "WEBP") == 0) return "webp";
	if (body.size() > 6 && body.compare(0, 3, "GIF") == 0) return "gif";
	return "img";
}

} // namespace

size_t limit_bytes() {
	const int mb = system_profile::values().art_disk_mb;
	if (mb <= 0) return 0;
	return (size_t)mb * 1024 * 1024;
}

void init() {
	State &s = state();
	threads::Lock guard(s.lock);
	if (s.loaded) return;
	s.loaded = true;
	std::string text;
	if (!platform::read_file(index_path(), text)) return;
	const Json root = Json::parse(text);
	if (!root.is_object()) return;
	for (const auto &kv : root["entries"].items()) {
		const Json &e = kv.second;
		if (!e.is_object()) continue;
		Entry entry;
		entry.url = e["url"].as_string();
		entry.title = e["title"].as_string();
		entry.file = e["file"].as_string();
		entry.bytes = (size_t)e["bytes"].as_int();
		entry.used = (uint64_t)e["used"].as_int();
		if (entry.url.empty() || entry.file.empty()) continue;
		s.by_key[kv.first] = entry;
		s.bytes += entry.bytes;
		s.clock = std::max(s.clock, entry.used);
		const std::string name = normalize(entry.title);
		if (!name.empty()) s.by_name[name] = kv.first;
	}
	for (const auto &kv : root["ids"].items()) {
		if (kv.second.is_string()) s.by_id[kv.first] = kv.second.as_string();
	}
	// A file deleted outside Prism must not count against the budget.
	for (auto it = s.by_key.begin(); it != s.by_key.end();) {
		FILE *f = fopen((platform::data_dir() + it->second.file).c_str(), "rb");
		if (f) fclose(f);
		if (!f) {
			s.bytes -= std::min(s.bytes, it->second.bytes);
			const std::string name = normalize(it->second.title);
			if (!name.empty() && s.by_name[name] == it->first) s.by_name.erase(name);
			it = s.by_key.erase(it);
			s.dirty = true;
		} else {
			++it;
		}
	}
	trim_locked();
	if (s.dirty) save_locked();
	s.last_save = platform::now();
	platform::log("artwork: %zu pictures on disk (%.1f MB, budget %.1f MB)", s.by_key.size(),
			s.bytes / (1024.0 * 1024.0), limit_bytes() / (1024.0 * 1024.0));
}

void flush() {
	// 2.0.10: at most one index write a second, and the serialization and file
	// write run on a worker thread. The old flush built the JSON of every
	// cached picture and wrote the file on the UI thread, once a second, while
	// holding the artwork lock that image workers also need. A picture saved
	// just marks the index dirty; the next second's flush picks it up.
	State &s = state();
	std::map<std::string, Entry> by_key;
	std::map<std::string, std::string> by_id;
	{
		threads::Lock guard(s.lock);
		if (!s.dirty || s.saving) return;
		const double now = platform::now();
		if (s.last_save >= 0 && now - s.last_save < 1.0) return;
		s.last_save = now;
		s.dirty = false;
		s.saving = true;
		by_key = s.by_key;
		by_id = s.by_id;
	}
	std::thread([by_key = std::move(by_key), by_id = std::move(by_id)]() {
		Json root = Json::object();
		root.set("v", 1);
		Json entries = Json::object();
		for (const auto &kv : by_key) {
			Json e = Json::object();
			e.set("url", kv.second.url).set("title", kv.second.title).set("file", kv.second.file)
					.set("bytes", (int64_t)kv.second.bytes).set("used", (int64_t)kv.second.used);
			entries.set(kv.first, e);
		}
		Json ids = Json::object();
		for (const auto &kv : by_id) ids.set(kv.first, kv.second);
		root.set("entries", entries).set("ids", ids);
		// Write a temporary file and swap it in, so a crash or exit mid-write
		// cannot leave a truncated artwork index behind.
		const std::string path = index_path();
		const std::string temporary = path + ".tmp";
		bool ok = platform::write_file(temporary, root.dump()) && platform::replace_file(temporary, path);
		if (!ok) platform::remove_file(temporary);
		State &st = state();
		{
			threads::Lock guard(st.lock);
			st.saving = false;
			if (!ok) st.dirty = true;
		}
		if (!ok) platform::log("artwork: could not write the cache index");
	}).detach();
}

size_t cached_count() {
	State &s = state();
	threads::Lock guard(s.lock);
	return s.by_key.size();
}

std::string cached_file(const std::string &url) {
	if (url.empty() || is_file_url(url)) return std::string();
	State &s = state();
	threads::Lock guard(s.lock);
	const auto it = s.by_key.find(key_of(url));
	if (it == s.by_key.end() || it->second.file.empty()) return std::string();
	it->second.used = ++s.clock;
	return platform::data_dir() + it->second.file;
}

bool read_cached(const std::string &file, std::string &out) {
	std::string path = file;
	std::string key;
	if (is_file_url(file)) {
		key = file.substr(8);
		State &s = state();
		threads::Lock guard(s.lock);
		const auto it = s.by_key.find(key);
		if (it == s.by_key.end()) return false;
		path = platform::data_dir() + it->second.file;
	}
	if (!platform::read_file(path, out) || out.empty()) {
		if (!key.empty()) forget("artfile:" + key);
		return false;
	}
	if (!key.empty()) {
		State &s = state();
		threads::Lock guard(s.lock);
		const auto it = s.by_key.find(key);
		if (it != s.by_key.end()) it->second.used = ++s.clock;
	}
	return true;
}

void store(const std::string &url, const std::string &title, const std::string &body) {
	if (url.empty() || body.empty() || is_file_url(url)) return;
	if (limit_bytes() == 0) return; // the profile turned the disk cache off
	State &s = state();
	const std::string key = key_of(url);
	const std::string file = "art-" + key + "." + extension_of(body);
	const std::string path = platform::data_dir() + file;
	if (!platform::write_file(path, body)) {
		platform::log("artwork: could not save a picture (%s)", file.c_str());
		return;
	}
	threads::Lock guard(s.lock);
	const auto old = s.by_key.find(key);
	if (old != s.by_key.end()) s.bytes -= std::min(s.bytes, old->second.bytes);
	Entry &entry = s.by_key[key];
	entry.url = url;
	entry.title = title;
	entry.file = file;
	entry.bytes = body.size();
	entry.used = ++s.clock;
	s.bytes += entry.bytes;
	const std::string name = normalize(title);
	if (!name.empty()) s.by_name[name] = key;
	s.dirty = true;
	trim_locked();
}

void forget(const std::string &url) {
	if (url.empty()) return;
	State &s = state();
	threads::Lock guard(s.lock);
	const std::string key = is_file_url(url) ? url.substr(8) : key_of(url);
	const auto it = s.by_key.find(key);
	if (it == s.by_key.end()) return;
	const std::string name = normalize(it->second.title);
	if (!name.empty() && s.by_name[name] == key) s.by_name.erase(name);
	s.bytes -= std::min(s.bytes, it->second.bytes);
	s.by_key.erase(it);
	s.dirty = true;
}

std::string file_url(const std::string &url) { return "artfile:" + key_of(url); }

bool is_file_url(const std::string &url) { return url.compare(0, 8, "artfile:") == 0; }

std::string known_poster(const std::string &id) {
	if (id.empty()) return std::string();
	State &s = state();
	threads::Lock guard(s.lock);
	const auto it = s.by_id.find(id);
	return it == s.by_id.end() ? std::string() : it->second;
}

void remember(const Item &item) {
	if (item.id.empty()) return;
	std::string best;
	for (const std::string &url : item.posters) {
		if (!url.empty()) {
			best = url;
			break;
		}
	}
	if (best.empty()) {
		for (const std::string &url : item.wide) {
			if (!url.empty()) {
				best = url;
				break;
			}
		}
	}
	if (best.empty()) return;
	State &s = state();
	threads::Lock guard(s.lock);
	if (s.by_id[item.id] == best) return;
	// Bounded: a large account can answer thousands of ids, and this map is
	// serialized with the index.
	if (s.by_id.size() >= 4096 && s.by_id.find(item.id) == s.by_id.end()) return;
	s.by_id[item.id] = best;
	s.dirty = true;
}

void append_fallbacks(const Item &item, std::vector<std::string> &urls) {
	// 3. the same id, as another add-on answered it.
	const std::string other = known_poster(item.id);
	add(urls, other);
	// 4. a saved picture whose file name matches the title. A title of one
	// character would match too much, so it is ignored.
	const std::string name = normalize(item.title);
	if (name.size() < 2) return;
	State &s = state();
	threads::Lock guard(s.lock);
	const auto it = s.by_name.find(name);
	if (it == s.by_name.end()) return;
	const auto entry = s.by_key.find(it->second);
	if (entry == s.by_key.end() || entry->second.url.empty()) return;
	add(urls, file_url(entry->second.url));
}

std::vector<std::string> chain(const std::string &id, const std::string &type, const std::string &title,
		const std::vector<std::string> &posters, const std::vector<std::string> &wide,
		const std::vector<std::string> &logos) {
	Item item;
	item.id = id;
	item.type = type;
	item.title = title;
	item.posters = posters;
	item.wide = wide;
	item.logos = logos;
	return chain(item);
}

std::vector<std::string> chain(const Item &item) {
	std::vector<std::string> urls;
	for (const std::string &url : item.posters) add(urls, url);
	for (const std::string &url : item.logos) add(urls, url);
	for (const std::string &url : item.wide) add(urls, url);
	append_fallbacks(item, urls);
	return urls;
}

uint32_t tile_color(const std::string &title) {
	// FNV over the title, then a fixed saturation and lightness so every tile
	// sits in the same family and white initials always read on it.
	const uint64_t h = hash64(title);
	const double hue = (double)(h % 360);
	const double sat = 0.42;
	const double light = 0.34;
	const double c = (1.0 - std::fabs(2.0 * light - 1.0)) * sat;
	const double x = c * (1.0 - std::fabs(std::fmod(hue / 60.0, 2.0) - 1.0));
	const double m = light - c / 2.0;
	double r = 0, g = 0, b = 0;
	if (hue < 60) { r = c; g = x; }
	else if (hue < 120) { r = x; g = c; }
	else if (hue < 180) { g = c; b = x; }
	else if (hue < 240) { g = x; b = c; }
	else if (hue < 300) { r = x; b = c; }
	else { r = c; b = x; }
	auto channel = [](double v, double base) {
		const double out = std::clamp(v + base, 0.0, 1.0);
		return (uint32_t)std::lround(out * 255.0);
	};
	return (channel(r, m) << 16) | (channel(g, m) << 8) | channel(b, m);
}

std::string tile_initials(const std::string &title) {
	// The first letter of the first two words, in upper case: "The Bear" is TB,
	// "View all" is VA, "Dune" is D. Whole UTF-8 characters are kept, so a
	// title in any script gets its own first character.
	auto word_char = [](const std::string &text, size_t i) {
		const unsigned char c = (unsigned char)text[i];
		return c >= 0x80 || isalnum(c) != 0;
	};
	std::string out;
	size_t i = 0;
	int words = 0;
	while (i < title.size() && words < 2) {
		while (i < title.size() && !word_char(title, i)) i++;
		if (i >= title.size()) break;
		const unsigned char lead = (unsigned char)title[i];
		const size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
		std::string first = title.substr(i, std::min(length, title.size() - i));
		if (first.size() == 1 && first[0] >= 'a' && first[0] <= 'z') first[0] = (char)(first[0] - 'a' + 'A');
		out += first;
		words++;
		while (i < title.size() && word_char(title, i)) i++; // the rest of this word
	}
	return out.substr(0, 8);
}

} // namespace artwork
