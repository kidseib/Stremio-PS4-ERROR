#include "profile_controls.h"

#include "../platform/platform.h"
#include "json.h"
#include "sha256.h"
#include "stremio.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <random>

namespace profile_controls {
namespace {

const char *FILE_NAME = "profile-controls.json";
const int FILE_VERSION = 2;
const int PIN_ITERATIONS = 60000;
const int PIN_FREE_ATTEMPTS = 5;
const char *PIN_PREFIX = "pbkdf2-sha256$";

const char *DESTINATIONS[] = { "home", "discover", "search", "library", "settings" };

std::string path() { return platform::data_dir() + FILE_NAME; }

Access parse_access(const std::string &value) {
	if (value == "hidden") return Access::HIDDEN;
	if (value == "blocked") return Access::BLOCKED;
	return Access::SHOWN;
}

const char *access_value(Access access) {
	switch (access) {
		case Access::HIDDEN: return "hidden";
		case Access::BLOCKED: return "blocked";
		default: return "shown";
	}
}

Json settings_json(const Settings &settings) {
	Json j = Json::object();
	j.set("pin", settings.parent_pin);
	Json destinations = Json::object();
	for (const auto &entry : settings.destinations) {
		if (entry.second != Access::SHOWN) destinations.set(entry.first, std::string(access_value(entry.second)));
	}
	Json services = Json::object();
	for (const auto &entry : settings.services) {
		if (entry.second != Access::SHOWN) services.set(entry.first, std::string(access_value(entry.second)));
	}
	j.set("destinations", destinations);
	j.set("services", services);
	j.set("stremio", std::string(access_value(settings.stremio)));
	j.set("age_limit", settings.age_limit);
	if (settings.age_limit) {
		j.set("max_age", settings.max_age);
		j.set("allow_unrated", settings.allow_unrated);
	}
	Json libraries = Json::object();
	for (const auto &entry : settings.libraries) {
		if (!entry.second) libraries.set(entry.first, false);
	}
	j.set("libraries", libraries);
	j.set("unified_home", settings.unified_home);
	Json unified_services = Json::object();
	for (const auto &entry : settings.unified_services) {
		if (entry.second) unified_services.set(entry.first, true);
	}
	j.set("unified_services", unified_services);
	j.set("unified_stremio", settings.unified_stremio);
	j.set("youtube", settings.youtube_enabled);
	Json home_rows = Json::object();
	for (const auto &entry : settings.home_rows) {
		if (entry.second) home_rows.set(entry.first, true);
	}
	j.set("home_rows", home_rows);
	j.set("ui_scale", settings.ui_scale);
	j.set("torrentCacheMb", settings.torrent_cache_mb);
	if (settings.pin_failures > 0) j.set("pin_failures", settings.pin_failures);
	if (settings.pin_lock_until > 0) j.set("pin_lock_until", settings.pin_lock_until);
	return j;
}

void read_settings(const Json &j, Settings &settings) {
	settings.parent_pin = j["pin"].as_string();
	settings.destinations.clear();
	settings.services.clear();
	if (j["destinations"].is_object()) {
		for (const auto &entry : j["destinations"].items()) {
			settings.destinations[entry.first] = parse_access(entry.second.as_string());
		}
	}
	if (j["services"].is_object()) {
		for (const auto &entry : j["services"].items()) {
			settings.services[entry.first] = parse_access(entry.second.as_string());
		}
	}
	// Deliberately not read from the 1.7 "unified" key: that flag was stored
	// while nothing consumed it, and opt-in aggregation must never be inferred
	// from it.
	settings.stremio = parse_access(j["stremio"].as_string());
	settings.age_limit = j["age_limit"].as_bool(false);
	settings.max_age = (int)j["max_age"].as_int(7);
	if (settings.max_age < 0 || settings.max_age > 21) settings.max_age = 7;
	settings.allow_unrated = j["allow_unrated"].as_bool(false);
	settings.libraries.clear();
	if (j["libraries"].is_object()) {
		for (const auto &entry : j["libraries"].items()) {
			settings.libraries[entry.first] = entry.second.as_bool(true);
		}
	}
	settings.unified_home = j["unified_home"].as_bool(false);
	settings.unified_stremio = j["unified_stremio"].as_bool(false);
	settings.youtube_enabled = j["youtube"].as_bool(true);
	settings.home_rows.clear();
	if (j["home_rows"].is_object()) {
		for (const auto &entry : j["home_rows"].items()) {
			if (entry.second.as_bool(false)) settings.home_rows[entry.first] = true;
		}
	}
	settings.unified_services.clear();
	if (j["unified_services"].is_object()) {
		for (const auto &entry : j["unified_services"].items()) {
			if (entry.second.as_bool(false)) settings.unified_services[entry.first] = true;
		}
	}
	settings.ui_scale = (int)j["ui_scale"].as_int(0);
	// A hand-edited or older value outside the slider range means Auto rather
	// than a size the interface cannot show.
	if (settings.ui_scale < 75 || settings.ui_scale > 200) settings.ui_scale = 0;
	settings.torrent_cache_mb = (int)j["torrentCacheMb"].as_int(4096);
	if (settings.torrent_cache_mb < 256 || settings.torrent_cache_mb > 102400) settings.torrent_cache_mb = 4096;
	settings.pin_failures = (int)j["pin_failures"].as_int(0);
	settings.pin_lock_until = j["pin_lock_until"].as_int(0);
}

Json read_root() {
	std::string text;
	if (!platform::read_file(path(), text)) return Json::object();
	Json root = Json::parse(text);
	if (!root.is_object() || !root["profiles"].is_object()) return Json::object();
	return root;
}

} // namespace

const char *access_name(Access access) {
	switch (access) {
		case Access::HIDDEN: return "Hidden";
		case Access::BLOCKED: return "Blocked";
		default: return "Shown";
	}
}

Access Settings::destination(const std::string &key) const {
	const auto it = destinations.find(key);
	return it == destinations.end() ? Access::SHOWN : it->second;
}

Access Settings::service(const std::string &connection_id) const {
	const auto it = services.find(connection_id);
	return it == services.end() ? Access::SHOWN : it->second;
}

void set_destination(Settings &settings, const std::string &key, Access access) {
	if (key.empty()) return;
	if (access == Access::SHOWN) settings.destinations.erase(key);
	else settings.destinations[key] = access;
}

void set_service(Settings &settings, const std::string &connection_id, Access access) {
	if (connection_id.empty()) return;
	if (access == Access::SHOWN) settings.services.erase(connection_id);
	else settings.services[connection_id] = access;
}

namespace {

std::string random_salt_hex() {
	// A salt need not be secret, only unique. random_device is the primary
	// source; the clock and a counter keep two records from sharing a salt even
	// on a platform whose random_device is deterministic.
	static unsigned counter = 0;
	uint8_t bytes[16];
	std::random_device device;
	for (int i = 0; i < 8; i++) {
		const unsigned value = device();
		bytes[i * 2] = (uint8_t)(value >> 8);
		bytes[i * 2 + 1] = (uint8_t)value;
	}
	const int64_t now = platform::unix_time();
	std::string entropy = std::to_string(now) + ":" + std::to_string(++counter) + ":" +
			sha256::to_hex(bytes, sizeof(bytes));
	const std::string mixed = sha256::digest_hex(entropy);
	return mixed.substr(0, 32);
}

bool hex_value(char c, uint8_t &out) {
	if (c >= '0' && c <= '9') out = (uint8_t)(c - '0');
	else if (c >= 'a' && c <= 'f') out = (uint8_t)(c - 'a' + 10);
	else if (c >= 'A' && c <= 'F') out = (uint8_t)(c - 'A' + 10);
	else return false;
	return true;
}

bool decode_hex(const std::string &text, uint8_t *out, size_t size) {
	if (text.size() != size * 2) return false;
	for (size_t i = 0; i < size; i++) {
		uint8_t hi = 0, lo = 0;
		if (!hex_value(text[i * 2], hi) || !hex_value(text[i * 2 + 1], lo)) return false;
		out[i] = (uint8_t)((hi << 4) | lo);
	}
	return true;
}

} // namespace

std::string hash_pin(const std::string &profile_id, const std::string &pin) {
	// FNV-1a, with the profile id as salt so two profiles may share a PIN
	// without sharing a fingerprint.
	uint64_t h = 1469598103934665603ull;
	const std::string seeded = profile_id + ":" + pin;
	for (unsigned char c : seeded) {
		h ^= c;
		h *= 1099511628211ull;
	}
	char out[17];
	snprintf(out, sizeof(out), "%016llx", (unsigned long long)h);
	return out;
}

bool valid_pin(const std::string &pin) {
	if (pin.size() != 4) return false;
	for (char c : pin) {
		if (c < '0' || c > '9') return false;
	}
	return true;
}

std::string derive_pin(const std::string &pin) {
	const std::string salt = random_salt_hex();
	uint8_t derived[32];
	sha256::pbkdf2(pin, salt, PIN_ITERATIONS, derived);
	return std::string(PIN_PREFIX) + std::to_string(PIN_ITERATIONS) + "$" + salt + "$" +
			sha256::to_hex(derived, sizeof(derived));
}

bool pin_record_is_current(const std::string &record) {
	return record.rfind(PIN_PREFIX, 0) == 0;
}

namespace {

bool pbkdf2_record_matches(const std::string &profile_id, const std::string &record, const std::string &pin) {
	// pbkdf2-sha256$<iterations>$<salt>$<hash>. The profile id is not part of
	// the derivation any more: the salt already separates profiles.
	(void)profile_id;
	const std::string prefix = PIN_PREFIX;
	if (record.rfind(prefix, 0) != 0) return false;
	const size_t a = record.find('$', prefix.size());
	if (a == std::string::npos) return false;
	const size_t b = record.find('$', a + 1);
	if (b == std::string::npos) return false;
	const std::string iterations_text = record.substr(prefix.size(), a - prefix.size());
	const std::string salt = record.substr(a + 1, b - a - 1);
	const std::string expected = record.substr(b + 1);
	int iterations = 0;
	for (char c : iterations_text) {
		if (c < '0' || c > '9') return false;
		iterations = iterations * 10 + (c - '0');
		if (iterations > 10000000) return false; // a corrupt field must not hang the app
	}
	if (iterations < 1 || salt.empty()) return false;
	uint8_t derived[32];
	sha256::pbkdf2(pin, salt, iterations, derived);
	return sha256::to_hex(derived, sizeof(derived)) == expected;
}

} // namespace

bool pin_matches(const Settings &settings, const std::string &pin) {
	if (!settings.has_parent_pin()) return true; // no lock: nothing to ask
	if (!valid_pin(pin)) return false;
	if (pin_record_is_current(settings.parent_pin)) return pbkdf2_record_matches(settings.profile_id, settings.parent_pin, pin);
	return hash_pin(settings.profile_id, pin) == settings.parent_pin;
}

int pin_retry_after(const Settings &settings, int64_t now) {
	if (settings.pin_lock_until <= 0) return 0;
	if (now <= 0) now = platform::unix_time();
	if (now >= settings.pin_lock_until) return 0;
	return (int)(settings.pin_lock_until - now);
}

PinResult pin_check(Settings &settings, const std::string &pin, int64_t now) {
	if (!settings.has_parent_pin()) return PinResult::NoPin;
	if (pin_retry_after(settings, now) > 0) return PinResult::Throttled;
	if (!valid_pin(pin) || !pin_matches(settings, pin)) {
		settings.pin_failures++;
		if (settings.pin_failures >= PIN_FREE_ATTEMPTS) {
			// Five free guesses, then 30 s; every further five add a minute, up
			// to five minutes. Persisted, so relaunching does not skip the wait.
			const int rounds = settings.pin_failures / PIN_FREE_ATTEMPTS;
			const int wait = 30 + (rounds - 1) * 60;
			if (now <= 0) now = platform::unix_time();
			settings.pin_lock_until = now + std::min(wait, 300);
		}
		return PinResult::Wrong;
	}
	settings.pin_failures = 0;
	settings.pin_lock_until = 0;
	if (!pin_record_is_current(settings.parent_pin)) {
		// Upgrade in place, only after the old fingerprint proved correct. The
		// caller saves; a failure to save leaves the old record valid.
		settings.parent_pin = derive_pin(pin);
	}
	return PinResult::Ok;
}

void set_parent_pin(Settings &settings, const std::string &pin) {
	settings.parent_pin = pin.empty() ? std::string() : derive_pin(pin);
	settings.pin_failures = 0;
	settings.pin_lock_until = 0;
}

std::string to_json(const Settings &settings) {
	Json root = Json::object();
	root.set("version", FILE_VERSION);
	Json profiles = Json::object();
	profiles.set(settings.profile_id, settings_json(settings));
	root.set("profiles", profiles);
	return root.dump();
}

bool from_json(const std::string &text, Settings &settings) {
	Json root = Json::parse(text);
	if (!root.is_object() || !root["profiles"].is_object()) return false;
	Json profile = root["profiles"][settings.profile_id];
	if (!profile.is_object()) {
		// A file with other profiles is still valid, but it says nothing about
		// this one: keep the defaults rather than borrowing another profile's
		// restrictions.
		if (root["profiles"].size() == 0) return true;
		return true;
	}
	read_settings(profile, settings);
	return true;
}

Settings load(const std::string &profile_id) {
	Settings settings;
	settings.profile_id = profile_id;
	if (profile_id.empty()) return settings;
	const Json root = read_root();
	Json profile = root["profiles"][profile_id];
	if (profile.is_object()) read_settings(profile, settings);
	return settings;
}

std::string active_profile_id() {
	const std::string id = stremio().profile_id();
	return id.empty() ? "local" : id;
}

void merge_stricter(Settings &into, const Settings &from) {
	auto strictest = [](Access a, Access b) { return (int)a > (int)b ? a : b; };
	for (const auto &entry : from.destinations)
		into.destinations[entry.first] = strictest(into.destination(entry.first), entry.second);
	for (const auto &entry : from.services)
		into.services[entry.first] = strictest(into.service(entry.first), entry.second);
	into.stremio = strictest(into.stremio, from.stremio);
	if (from.age_limit && (!into.age_limit || from.max_age < into.max_age)) {
		into.age_limit = true;
		into.max_age = from.max_age;
	}
	if (into.age_limit && from.age_limit) into.allow_unrated = into.allow_unrated && from.allow_unrated;
	for (const auto &entry : from.libraries)
		if (!entry.second) into.libraries[entry.first] = false;
	if (!into.has_parent_pin() && from.has_parent_pin()) {
		into.parent_pin = from.parent_pin;
		into.pin_failures = from.pin_failures;
		into.pin_lock_until = from.pin_lock_until;
	}
	if (!from.home_rows.empty()) into.home_rows = from.home_rows;
	if (!from.youtube_enabled) into.youtube_enabled = false;
}

void preserve_active_for_local() {
	const std::string active = stremio().profile_id();
	if (active.empty() || active == "local") return;
	Settings local = load("local");
	local.profile_id = "local";
	merge_stricter(local, load(active));
	save(local);
}

namespace {
unsigned g_saved = 0; // bumped by save(), so current() reloads exactly once

const Settings &cached_current() {
	static Settings cached;
	static std::string profile;
	static unsigned seen = 0;
	static bool loaded = false;
	const std::string active = active_profile_id();
	if (!loaded || profile != active || seen != g_saved) {
		cached = load(active);
		profile = active;
		seen = g_saved;
		loaded = true;
	}
	return cached;
}
} // namespace

const Settings &current() { return cached_current(); }

bool save(const Settings &settings) {
	if (settings.profile_id.empty()) return false;
	const Json old = read_root();
	// Copy every other profile's rules first: saving one profile must never
	// drop the rest of the household's choices.
	Json profiles = Json::object();
	if (old.is_object() && old["profiles"].is_object()) {
		for (const auto &entry : old["profiles"].items()) profiles.set(entry.first, entry.second);
	}
	profiles.set(settings.profile_id, settings_json(settings));
	Json root = Json::object();
	root.set("version", FILE_VERSION);
	root.set("profiles", profiles);
	// Temp + rename, like the connection store: an interrupted save must never
	// leave a half file that silently drops another profile's rules.
	const std::string target = path();
	const std::string temp = target + ".tmp";
	if (!platform::write_file(temp, root.dump())) return false;
	++g_saved;
	if (platform::replace_file(temp, target)) return true;
	return platform::write_file(target, root.dump());
}

const char *destination_key(int tab) {
	if (tab < 0 || tab >= (int)(sizeof(DESTINATIONS) / sizeof(DESTINATIONS[0]))) return "";
	return DESTINATIONS[tab];
}

} // namespace profile_controls
