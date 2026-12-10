// Shared artwork fallbacks and the picture cache on disk.
//
// One module serves every screen of both builds (PC and PS4), so a picture
// that is missing is resolved the same way everywhere:
//   1. the item's own poster, at the sizes the source offers (largest first);
//   2. its logo, then its background, when there is no usable poster;
//   3. the same id as another add-on answered it (remembered per id);
//   4. a saved picture file whose name matches the title;
//   5. nothing -> the screen draws artwork::tile_color()/tile_initials(),
//      a coloured tile with the title's initials, stable for that title.
//
// Every downloaded picture is also written to the app's data folder, keyed by
// its URL. It is then read from there, without a network request, on every
// later start and for every other card that uses the same URL. The folder is
// bounded by the start-up profile's art disk budget (Values::art_disk_mb).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace artwork {

// One title as a screen knows it. `posters`, `wide` and `logos` are URLs, best
// first; they may be empty.
struct Item {
	std::string id;    // "tt0111161", a Jellyfin item id, an add-on meta id
	std::string type;  // "movie", "series", ... (informational)
	std::string title;
	std::vector<std::string> posters;
	std::vector<std::string> wide;
	std::vector<std::string> logos;
};

// The whole fallback chain as URLs, in the order above. Empty when the title
// has nothing at all: the screen then draws the generated tile.
std::vector<std::string> chain(const Item &item);
// Convenience form for a screen that has URLs but no Item yet.
std::vector<std::string> chain(const std::string &id, const std::string &type, const std::string &title,
		const std::vector<std::string> &posters, const std::vector<std::string> &wide = {},
		const std::vector<std::string> &logos = {});
// Steps 3 and 4 only, appended to a list a screen built itself.
void append_fallbacks(const Item &item, std::vector<std::string> &urls);

// Files what a meta answer said about a title: its id, its best picture and
// its name. Called for every meta the app receives, so another add-on's poster
// for the same id can be used later. Cheap; it only marks the index dirty.
void remember(const Item &item);
// The best picture known for `id`, or "".
std::string known_poster(const std::string &id);

// Loads the disk index and trims it to the profile's budget. Call once, after
// platform::init() and the start-up profile. Never throws.
void init();
size_t limit_bytes();
size_t cached_count();
// Writes the index if anything changed. Main thread, at most once a second:
// downloading workers only mark it dirty.
void flush();

// The file already saved for this URL, or "". Main thread (memory index only);
// the file itself is read with read_cached() on a worker thread.
std::string cached_file(const std::string &url);
// Reads the bytes of a cached file, or of an "artfile:<key>" pseudo URL.
// Worker thread. False when the file is gone (the index entry is then dropped).
bool read_cached(const std::string &file, std::string &out);
// Saves one picture and trims the oldest files over the budget. Worker thread.
void store(const std::string &url, const std::string &title, const std::string &body);
// Drops a URL whose file was unreadable, so it can be downloaded again.
void forget(const std::string &url);

// "artfile:<key>" stands for a saved file in a card's candidate list; it keeps
// the image cache's URL key stable without looking like an HTTP address.
std::string file_url(const std::string &url);
bool is_file_url(const std::string &url);

// Stable colour and initials for the generated tile. Same title, same look,
// on every run and on every platform.
uint32_t tile_color(const std::string &title);
std::string tile_initials(const std::string &title);

} // namespace artwork
