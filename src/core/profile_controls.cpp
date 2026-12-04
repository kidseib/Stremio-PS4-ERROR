#include "profile_controls.h"

#include "../platform/platform.h"
#include "json.h"
#include "stremio.h"

#include <cstdio>

namespace profile_controls {
namespace {

const char *FILE_NAME = "profile-controls.json";
const int FILE_VERSION = 1;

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
	j.set("unified", settings.include_unified);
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
	settings.include_unified = j["unified"].as_bool(true);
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

bool pin_matches(const Settings &settings, const std::string &pin) {
	if (!settings.has_parent_pin()) return true; // no lock: nothing to ask
	if (!valid_pin(pin)) return false;
	return hash_pin(settings.profile_id, pin) == settings.parent_pin;
}

void set_parent_pin(Settings &settings, const std::string &pin) {
	settings.parent_pin = pin.empty() ? std::string() : hash_pin(settings.profile_id, pin);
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

namespace {
unsigned g_saved = 0; // bumped by save(), so current() reloads exactly once

const Settings &cached_current() {
	static Settings cached;
	static std::string profile;
	static unsigned seen = 0;
	static bool loaded = false;
	const std::string active = stremio().profile_id();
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
