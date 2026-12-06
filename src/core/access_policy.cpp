#include "access_policy.h"

#include <cctype>
#include <deque>
#include <map>
#include <vector>

namespace access_policy {
namespace {

// Uppercase letters and digits only: "TV-MA", "PG 13" and "PG-13" all become
// "TVMA"/"PG13", so separators and punctuation cannot change the answer.
std::string compact_label(const std::string &text) {
	std::string out;
	for (char c : text) {
		if (std::isalnum((unsigned char)c)) out += (char)std::toupper((unsigned char)c);
	}
	return out;
}

// One certification value. Multi-value fields are split by `rating_age`.
int token_age(const std::string &token) {
	std::string s = compact_label(token);
	if (s.empty()) return -1;
	// Some sources write the whole phrase: "Rated PG-13", "Rating: TV-14".
	bool esrb = false;
	if (s.rfind("RATED", 0) == 0) {
		s = s.substr(5);
		esrb = s == "E" || s == "E10" || s == "T" || s == "M" || s == "AO" || s == "RP";
	}
	if (s.rfind("RATING", 0) == 0) s = s.substr(6);
	if (s.empty()) return -1;
	if (esrb) {
		// "Rated M" is ESRB Mature (17+), not Australia's M (15). The prefix is
		// what tells them apart.
		static const std::map<std::string, int> esrb_ages = {
			{ "E", 0 }, { "E10", 10 }, { "T", 13 }, { "M", 17 }, { "AO", 18 },
		};
		const auto e = esrb_ages.find(s);
		return e == esrb_ages.end() ? -1 : e->second;
	}

	// Certifications that mean "for everyone". These used to be unknown, which
	// made a restricted profile hide every all-ages title that used one.
	static const std::map<std::string, int> all_ages = {
		{ "ALL", 0 }, { "ALLAGES", 0 }, { "EVERYONE", 0 }, { "E", 0 }, { "EC", 0 },
		{ "KIDS", 0 }, { "KID", 0 }, { "GENERAL", 0 }, { "SUITABLEFORALL", 0 },
		{ "SUITABLEFORALLAGES", 0 }, { "G", 0 }, { "TVY", 0 }, { "TVG", 0 }, { "U", 0 },
		{ "APPROVED", 0 },
	};
	const auto all = all_ages.find(s);
	if (all != all_ages.end()) return all->second;

	// Named systems. Checked before the numeric fallback so "NC-17" is 18
	// rather than the 17 its digits suggest, and so "R" is not unknown.
	static const std::map<std::string, int> known = {
		{ "TVY7", 7 }, { "TVY7FV", 7 }, { "TVPG", 7 }, { "PG", 7 }, { "PG13", 13 },
		{ "TV14", 14 }, { "TVMA", 17 }, { "R", 17 }, { "NC17", 18 }, { "X", 18 },
		{ "MA", 17 }, { "MA15", 15 }, { "M", 15 }, { "12A", 12 }, { "15A", 15 },
		{ "A", 18 }, { "18", 18 }, { "R18", 18 },
	};
	const auto it = known.find(s);
	if (it != known.end()) return it->second;

	// Numeric age systems (FSK 12, "12", BBFC "15", "14+"). Anything longer
	// than two digits (a year, or garbage from an add-on) and anything above the
	// highest age this app models is unknown, never an age. Parsed by hand:
	// std::stoi throws on an overlong field, and this runs on metadata from
	// arbitrary add-ons.
	std::string digits;
	for (char c : s) {
		if (std::isdigit((unsigned char)c)) digits += c;
	}
	if (digits.empty() || digits.size() > 2) return -1;
	const int age = (digits[0] - '0') * 10 + (digits.size() == 2 ? digits[1] - '0' : 0);
	if (age >= 0 && age <= 21) return age;
	return -1;
}

// Certifications seen per meta id this run. FIFO, so a long browse cannot
// grow it without bound. Only the UI thread reads and writes it.
constexpr size_t CERTIFICATION_CACHE_LIMIT = 256;
std::map<std::string, std::string> &certification_cache() {
	static std::map<std::string, std::string> cache;
	return cache;
}
std::deque<std::string> &certification_order() {
	static std::deque<std::string> order;
	return order;
}

} // namespace

void remember_certification(const std::string &meta_id, const std::string &certification) {
	if (meta_id.empty() || certification.empty()) return;
	auto &cache = certification_cache();
	auto &order = certification_order();
	if (cache.find(meta_id) == cache.end()) {
		order.push_back(meta_id);
		if (cache.size() >= CERTIFICATION_CACHE_LIMIT) {
			cache.erase(order.front());
			order.pop_front();
		}
	}
	cache[meta_id] = certification;
}

std::string cached_certification(const std::string &meta_id) {
	const auto &cache = certification_cache();
	const auto it = cache.find(meta_id);
	return it == cache.end() ? std::string() : it->second;
}

std::string effective_certification(const std::string &meta_id, const std::string &certification) {
	return certification.empty() ? cached_certification(meta_id) : certification;
}

void clear_certification_cache() {
	certification_cache().clear();
	certification_order().clear();
}

int rating_age(const std::string &certification) {
	// A source may report several certifications together ("TV-14, TV-MA").
	// The strictest recognized one decides: taking the first or the lowest
	// could admit a title the other value forbids. A slash only separates two
	// numbers ("FSK 12/16"); systems such as Portugal's "M/12" use it inside
	// one value, and splitting there would read "M" (15) instead of 12.
	std::string text = certification;
	for (size_t i = 1; i + 1 < text.size(); i++) {
		if (text[i] == '/' && std::isdigit((unsigned char)text[i - 1]) && std::isdigit((unsigned char)text[i + 1])) {
			text[i] = ',';
		}
	}
	int strictest = -1;
	size_t start = 0;
	while (start <= text.size()) {
		const size_t comma = text.find_first_of(",;|", start);
		const std::string token = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
		const int age = token_age(token);
		if (age > strictest) strictest = age;
		if (comma == std::string::npos) break;
		start = comma + 1;
	}
	return strictest;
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
	out += settings.youtube_enabled ? "|yt:on" : "|yt:off";
	out += "|h";
	for (const auto &entry : settings.home_rows) out += entry.first + ":" + (entry.second ? "1" : "0") + ";";
	return out;
}

} // namespace access_policy
