// Per-profile saved titles across providers (1.8.4).
//
// Every collection is Prism's own, so a title from any
// source — a Stremio meta or a copy on one connected server — can be saved the
// same way. Entries keep the routing needed to open them again: the Stremio meta
// id when there is one, otherwise the provider and item id. Native provider
// progress stays on the server; this store never copies playback positions.
//
// The file is per profile (profile_controls' current id), written atomically,
// and holds display metadata only.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace collections {

// Prism-owned, provider-independent collections. Watched and HiddenProgress
// reuse the same per-profile store: "contains" means the title is watched, or
// hidden from Continue Watching, so one persistence path serves every action
// the universal quick menu offers.
enum class Kind { WatchLater, Favorites, Library, Watched, HiddenProgress };

struct Entry {
	std::string meta_id;     // Stremio meta id, when the title came from Stremio
	std::string provider_id; // empty for a Stremio entry
	std::string item_id;     // provider item id
	std::string type;        // movie / series / episode
	std::string title;
	int year = 0;
	std::string rating;      // certification captured when the entry was saved
	std::string poster;
	std::vector<std::string> poster_headers; // provider artwork needs the connection token
	int64_t added_at = 0;    // epoch seconds, for ordering
};

std::vector<Entry> list(Kind kind);
bool contains(Kind kind, const Entry &entry);
// Adds (or refreshes the metadata of) an entry; false when it was already there.
bool add(Kind kind, const Entry &entry);
bool remove(Kind kind, const Entry &entry);
// Changes when the store is rewritten, so screens can rebuild lazily.
int revision();
// Tests point the store at a scratch file; "" restores the data directory.
void set_store_path_for_tests(const std::string &path);
void set_profile_for_tests(const std::string &profile_id);
void clear_for_tests();

} // namespace collections
