// Selective unification: which connections a profile includes, and how their
// continue-watching entries become one shelf.
//
// Default is independent browsing. Nothing here runs unless the profile's
// master switch is on and a connection was opted in. The rules are pure
// functions so the shelf's source selection can be tested without a server.
//
// Identity is (connection id, provider item id). Titles are not identity: two
// servers may hold the same film, two accounts may hold different editions, and
// a series' episode ids are local to their server. Merging on a title would
// silently drop one of them, so entries are only deduplicated when they name
// the same item on the same connection.
#pragma once

#include "../providers/connection_store.h"
#include "profile_controls.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace unified {

// True only when every condition holds: the profile switched unification on,
// this connection is enabled, still included, is not blocked for this profile,
// and its provider can take part.
bool included(const providers::Connection &connection, const profile_controls::Settings &settings);

// Included connections in rail order. Empty when the master switch is off.
std::vector<const providers::Connection *> selected(const providers::Store &store,
		const profile_controls::Settings &settings);

// One continue-watching entry as the shelf shows it. `image_url` is already a
// full artwork URL carrying that connection's scope, and the artwork request
// must use that connection's headers (`entry` never holds a token here).
struct Entry {
	std::string connection_id;
	std::string connection_label;
	std::string item_id;
	std::string title;
	std::string subtitle;
	std::string type;
	std::string image_url;
	float progress = 0;
	int64_t position_ticks = 0;
	int64_t runtime_ticks = 0;
};

// Interleaves the answers so the first entries of every selected source are
// visible without waiting for the slowest one, skips exact duplicates, and
// stops at `limit`. Per-source order is preserved.
std::vector<Entry> merge(const std::vector<std::vector<Entry>> &sources, std::size_t limit);

// A stable signature of what the shelf currently depends on, so Home refetches
// exactly when the selection changes (profile switch, opt-in, enable/block).
std::string signature(const std::vector<const providers::Connection *> &connections);

} // namespace unified
