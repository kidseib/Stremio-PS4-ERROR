// Per-profile eligibility (1.8.7): service access, library allowlists and age
// ratings, with unknown ratings failing closed once a profile has a limit. The
// rules are pure so every screen and the resolver can share one answer.
#pragma once

#include "profile_controls.h"

#include <string>

namespace access_policy {

// Age of a certification ("G", "PG-13", "R", "TV-MA", "12", "FSK 16"), or -1
// when it is not one this app understands. An empty certification is unknown.
int rating_age(const std::string &certification);

// True when a profile with `max_age` may see/play something rated
// `certification`. With no limit everything passes. With a limit, an unknown
// rating passes only when the profile explicitly allows unrated content.
bool rating_allowed(const profile_controls::Settings &settings, const std::string &certification);

// A library is allowed unless the profile disabled that exact library.
bool library_allowed(const profile_controls::Settings &settings, const std::string &library_key);
// True when the profile has at least one library restriction.
bool any_library_restricted(const profile_controls::Settings &settings);
// A shared path that cannot name the library ("" from a server-wide resume or
// latest query) is allowed only while no library is restricted, so an unlisted
// item cannot slip through while a child profile uses allowlists.
bool library_id_allowed(const profile_controls::Settings &settings, const std::string &connection_id,
		const std::string &library_id);
std::string library_key(const std::string &connection_id, const std::string &library_id);
void set_library_allowed(profile_controls::Settings &settings, const std::string &connection_id,
		const std::string &library_id, bool allowed);

// Stremio is a service like any other: BLOCKED removes it everywhere, HIDDEN
// only removes its shortcuts.
bool stremio_allowed(const profile_controls::Settings &settings);
bool stremio_visible(const profile_controls::Settings &settings);
inline bool youtube_visible(const profile_controls::Settings &s) {
    return s.youtube_enabled && rating_allowed(s, "");
}
inline bool youtube_account_allowed(const profile_controls::Settings &s) {
    return youtube_visible(s) && !s.age_limit;
}

// Stremio's library items often carry no certification even when the title's
// meta does, which made a restricted profile hide titles it had already
// fetched. These remember the certification seen for a meta id this session,
// bounded so a huge catalog cannot grow the map without limit.
void remember_certification(const std::string &meta_id, const std::string &certification);
std::string cached_certification(const std::string &meta_id);
// The title's own value when it has one, otherwise the remembered one.
std::string effective_certification(const std::string &meta_id, const std::string &certification);
void clear_certification_cache();

// A compact, deterministic signature of every rule a cached screen depends on.
// Screens compare it once in a while and rebuild when a profile edit lands, so
// visible rows cannot outlive their permission.
std::string fingerprint(const profile_controls::Settings &settings);

} // namespace access_policy
