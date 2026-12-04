// Selective unification: which sources a profile includes, and how their
// entries become one shelf.
//
// Default is independent browsing. Nothing here runs unless the profile's
// master switch is on and a source was opted in. The rules are pure functions
// so selection and matching can be tested without a server.
//
// 1.8.1 makes Stremio a routable source beside each Jellyfin connection: a
// merged title can carry several playback sources, and each keeps the
// connection it belongs to. Identity is the conservative part:
//   * IMDb or TMDb id (plus media type, and season/episode for an episode) is
//     a confident match;
//   * an id on one side and none on the other is NOT a match;
//   * two different ids are NOT a match, even with the same title;
//   * without any id, only an exact title (case-folded) with the same year and
//     the same media type matches. Everything else stays separate.
#pragma once

#include "../providers/connection_store.h"
#include "profile_controls.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace unified {

// True only when the profile switched unification on, this connection is
// enabled, still included, is not blocked for this profile, and its provider
// can take part.
bool included(const providers::Connection &connection, const profile_controls::Settings &settings);

// Included connections in rail order. Empty when the master switch is off.
std::vector<const providers::Connection *> selected(const providers::Store &store,
		const profile_controls::Settings &settings);

enum class Kind { STREMIO, CONNECTION };

// One entry as one source reported it, before matching.
struct Item {
	Kind kind = Kind::CONNECTION;
	std::string connection_id;    // empty for Stremio
	std::string connection_label; // shown under a card
	std::string item_id;          // provider item id, or Stremio library/meta id
	std::string meta_id, video_id; // Stremio routing (details/episodes)
	std::string title, subtitle;   // subtitle is already an episode label
	std::string type;              // "movie", "series", "episode" (lower case)
	std::string imdb_id, tmdb_id, series_imdb_id;
	int year = 0;
	int season = -1, episode = -1;
	std::string image_url;
	// 1.9.0: wide artwork and synopsis travel with the entry so a native card
	// has a cinematic hero without asking Stremio's metadata service. Empty
	// when the source did not report one; never invented.
	std::string backdrop_url;
	std::string overview;
	std::string age_rating; // certification when the source reported one
	float progress = 0;
	int64_t position_ticks = 0;
	// The source's real addition time (epoch seconds), 0 when unknown. Home's
	// Recently Added sorts on this and never substitutes the current time.
	int64_t added_at = 0;
};

// A merged title and every source that confidently belongs to it. `primary`
// supplies the card's title, artwork and progress; `sources` is never empty
// and keeps the first occurrence first.
struct Group {
	Item primary;
	std::vector<Item> sources;
};

std::string identity_of(const Item &item); // "" when the identity is not confident
// The conservative rule above. Never merges on a bare title.
bool same_title(const Item &a, const Item &b);
// Groups in first-seen order and stops after `limit` groups.
std::vector<Group> group(const std::vector<Item> &items, std::size_t limit);

// A stable signature of what the shelf currently depends on, so Home refetches
// exactly when the selection changes (profile switch, opt-in, enable/block).
std::string signature(const std::vector<const providers::Connection *> &connections, bool stremio);

} // namespace unified
