// Artwork fallbacks and the picture cache: the order a missing picture is
// resolved in, the id memory, the on-disk cache and the generated tile.
#include "../src/net/artwork.h"

#include "test.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace {

bool has(const std::vector<std::string> &urls, const std::string &url) {
	return std::find(urls.begin(), urls.end(), url) != urls.end();
}

} // namespace

TEST(artwork_chain_order) {
	artwork::Item item;
	item.id = "art-test-1";
	item.type = "movie";
	item.title = "The Quiet Test";
	item.posters = { "http://p/960.jpg", "http://p/480.jpg" };
	item.logos = { "http://p/logo.png" };
	item.wide = { "http://p/wide.jpg", "http://p/480.jpg" }; // the second is a duplicate
	const std::vector<std::string> urls = artwork::chain(item);
	// Own poster sizes first (largest first, as the caller offers them), then
	// the logo, then the background; duplicates are dropped.
	CHECK_EQ(urls.size(), (size_t)4);
	CHECK_EQ(urls[0], "http://p/960.jpg");
	CHECK_EQ(urls[1], "http://p/480.jpg");
	CHECK_EQ(urls[2], "http://p/logo.png");
	CHECK_EQ(urls[3], "http://p/wide.jpg");
}

TEST(artwork_chain_keeps_id_lookup_for_another_addon) {
	// Add-on B answered this id with a poster; the title only exists in add-on
	// A's answer, which had none.
	artwork::remember(artwork::Item{ "art-test-2", "movie", "Answer From B", { "http://b/poster.jpg" }, {}, {} });
	artwork::Item bare;
	bare.id = "art-test-2";
	bare.type = "movie";
	bare.title = "Answer From B";
	const std::vector<std::string> urls = artwork::chain(bare);
	CHECK(has(urls, "http://b/poster.jpg"));
}

TEST(artwork_disk_cache_and_name_match) {
	const std::string png = "\x89PNG\r\n\x1a\n fake-but-identified bytes";
	artwork::store("http://cache.example/poster.png", "Disk Title", png);
	const std::string file = artwork::cached_file("http://cache.example/poster.png");
	CHECK(!file.empty()); // the URL is on disk, so it is never requested again
	std::string read;
	CHECK(artwork::read_cached(file, read));
	CHECK_EQ(read, png);
	// A different id, no art of its own, same title: the saved file is found by
	// name and offered through an "artfile:" candidate.
	artwork::Item bare;
	bare.title = "Disk Title";
	const std::vector<std::string> urls = artwork::chain(bare);
	CHECK(!urls.empty());
	CHECK(artwork::is_file_url(urls.back()));
	std::string data;
	CHECK(artwork::read_cached(urls.back(), data));
	CHECK_EQ(data, png);
	// Forgetting drops both the file reference and the name match.
	artwork::forget(urls.back());
	CHECK(artwork::cached_file("http://cache.example/poster.png").empty());
}

TEST(artwork_disk_cache_replaces_one_url) {
	const std::string first = "\x89PNG\r\n\x1a\n first";
	const std::string second = "\xFF\xD8\xFF second";
	artwork::store("http://replace.example/p.png", "Replace One", first);
	artwork::store("http://replace.example/p.png", "Replace One", second);
	const std::string file = artwork::cached_file("http://replace.example/p.png");
	std::string data;
	CHECK(artwork::read_cached(file, data));
	CHECK_EQ(data, second); // one entry per URL, not two
	artwork::forget("http://replace.example/p.png");
	CHECK(artwork::cached_file("http://replace.example/p.png").empty());
}

TEST(artwork_tile_is_stable_and_differs) {
	CHECK_EQ(artwork::tile_color("Dune: Part Two"), artwork::tile_color("Dune: Part Two"));
	CHECK_EQ(artwork::tile_initials("The Bear"), "TB"); // the article is skipped
	CHECK_EQ(artwork::tile_initials("View all"), "VA");
	CHECK_EQ(artwork::tile_initials("Dune"), "D");
	CHECK_EQ(artwork::tile_initials(""), "");
	// Different titles mostly get different colours (the hash picks the hue).
	std::set<uint32_t> colours;
	for (const char *title : { "Dune", "The Bear", "Arrival", "Sicario", "Heat", "Up", "Alien", "Rocky" }) {
		colours.insert(artwork::tile_color(title));
	}
	CHECK(colours.size() >= 7);
}
