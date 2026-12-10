// Confirmed cross-provider matches (1.8.4).
//
// When the owner explicitly picks a server copy for a title whose id the
// service cannot be asked about (a removed Stremio add-on's custom id, or a
// title-year search that returned candidates), that decision is remembered.
// The next resolve() for the same meta id asks the remembered server for that
// exact item instead of guessing again, and the match is IDENTIFIED rather than
// a candidate.
//
// The store is device-level metadata, not viewing history: it holds provider
// ids, a display title and the confirming profile's id, never a token or a
// playback position.
#pragma once

#include <string>
#include <vector>

namespace confirmed_matches {

struct Match {
	std::string connection_id;
	std::string item_id;
	std::string type; // movie / series / episode
	int season = -1;
	int episode = -1;
	std::string title; // for the diagnostics and the owner's own confidence
	int year = 0;
	// The provenance the copy was confirmed with, so a later resolve re-checks
	// the same library and rating instead of trusting an episode's season id.
	std::string library_id;
	std::string rating;
	// The profile that confirmed it. A mapping is a profile's decision, not the
	// household's: another profile must not inherit it.
	std::string profile_id;
};

// Records (or replaces) the match for one meta id, one connection and the same
// episode slot. Playing another episode of the same show adds a second entry
// instead of overwriting the first.
bool remember(const std::string &meta_id, const Match &match);
// The remembered match for that request on that connection, or nullptr.
//
// A mapping answers only the thing it was confirmed for: an episode mapping
// answers that season and episode (1.8.5 — it used to answer every episode of
// the show, so picking S1E2 played the S1E8 copy), and a title-level mapping
// (a movie) answers only a request without a season.
const Match *find(const std::string &meta_id, const std::string &connection_id, int season = -1, int episode = -1);
// Every remembered match for one title (bounded by what was confirmed).
std::vector<Match> all(const std::string &meta_id);
// Forgets one title on one connection; the rest of the store is untouched.
bool forget(const std::string &meta_id, const std::string &connection_id);
// Number of titles with at least one confirmed match.
size_t size();

// Tests point the store at a scratch file; "" restores the data directory.
void set_store_path_for_tests(const std::string &path);

} // namespace confirmed_matches
