#include "access_policy.h"

#include <cctype>
#include <map>

namespace access_policy {

int rating_age(const std::string &certification) {
	std::string s;
	for (char c : certification) {
		if (std::isalnum((unsigned char)c)) s += (char)std::toupper((unsigned char)c);
		else if (c == '-') s += '-';
		else if (c == ' ') s += ' ';
	}
	if (s.empty()) return -1;
	// Numeric age systems (FSK 12, "12", BBFC "15").
	std::string digits;
	for (char c : s)
		if (std::isdigit((unsigned char)c)) digits += c;
	if (!digits.empty()) {
		int age = std::stoi(digits);
		if (age >= 0 && age <= 21) return age;
		return -1;
	}
	static const std::map<std::string, int> known = {
		{ "G", 0 }, { "TVY", 0 }, { "TVY7", 7 }, { "TVG", 0 }, { "U", 0 }, { "TVPG", 7 },
		{ "PG", 7 }, { "PG13", 13 }, { "TV14", 14 }, { "TVMA", 17 }, { "R", 17 }, { "NC17", 18 },
		{ "18", 18 }, { "X", 18 }, { "MA", 17 }, { "M", 15 }, { "12A", 12 }, { "A", 18 },
	};
	// Remove separators for the comparison ("TV-MA" -> "TVMA", "PG-13" -> "PG13").
	std::string compact;
	for (char c : s)
		if (c != '-' && c != ' ') compact += c;
	const auto it = known.find(compact);
	if (it != known.end()) return it->second;
	return -1;
}

bool rating_allowed(const profile_controls::Settings &settings, const std::string &certification) {
	if (!settings.age_limit) return true;
	if (certification.empty()) return settings.allow_unrated;
	const int age = rating_age(certification);
	if (age < 0) return settings.allow_unrated; // fail closed on unknown systems
	return age <= settings.max_age;
}

std::string library_key(const std::string &connection_id, const std::string &library_id) {
	return connection_id + "/" + library_id;
}

bool library_allowed(const profile_controls::Settings &settings, const std::string &library_key) {
	const auto it = settings.libraries.find(library_key);
	return it == settings.libraries.end() || it->second;
}

bool any_library_restricted(const profile_controls::Settings &settings) {
	for (const auto &entry : settings.libraries) {
		if (!entry.second) return true;
	}
	return false;
}

bool library_id_allowed(const profile_controls::Settings &settings, const std::string &connection_id,
		const std::string &library_id) {
	if (!any_library_restricted(settings)) return true;
	if (library_id.empty()) return false; // cannot prove it belongs to an allowed library
	return library_allowed(settings, library_key(connection_id, library_id));
}

void set_library_allowed(profile_controls::Settings &settings, const std::string &connection_id,
		const std::string &library_id, bool allowed) {
	const std::string key = library_key(connection_id, library_id);
	if (allowed) settings.libraries.erase(key);
	else settings.libraries[key] = false;
}

bool stremio_allowed(const profile_controls::Settings &settings) { return settings.stremio != profile_controls::Access::BLOCKED; }
bool stremio_visible(const profile_controls::Settings &settings) { return settings.stremio == profile_controls::Access::SHOWN; }

std::string fingerprint(const profile_controls::Settings &settings) {
	std::string out = settings.profile_id;
	out += '|' + std::to_string((int)settings.stremio);
	out += settings.age_limit ? "|age:" + std::to_string(settings.max_age) : "|age:off";
	out += settings.allow_unrated ? "|unrated" : "|rated";
	out += "|d";
	for (const auto &entry : settings.destinations) out += entry.first + ":" + std::to_string((int)entry.second) + ";";
	out += "|s";
	for (const auto &entry : settings.services) out += entry.first + ":" + std::to_string((int)entry.second) + ";";
	out += "|l";
	for (const auto &entry : settings.libraries) out += entry.first + ":" + (entry.second ? "1" : "0") + ";";
	out += "|h";
	for (const auto &entry : settings.home_rows) out += entry.first + ":" + (entry.second ? "1" : "0") + ";";
	return out;
}

} // namespace access_policy
