// Per-profile collections (1.8.4): any provider's title can be saved, entries
// survive a reload, and one profile never sees another's saved titles.
#include "../src/core/collections.h"
#include "test.h"

#include <cstdio>

namespace {

collections::Entry entry(const std::string &meta, const std::string &provider, const std::string &item) {
	collections::Entry e;
	e.meta_id = meta;
	e.provider_id = provider;
	e.item_id = item;
	e.title = "A Film";
	e.type = "movie";
	e.year = 2024;
	return e;
}

void use_profile(const std::string &id) { collections::set_profile_for_tests(id); }

} // namespace

TEST(collections_save_any_provider_and_reload) {
	const std::string path = "/tmp/prism-collections-test.json";
	std::remove(path.c_str());
	collections::set_store_path_for_tests(path);
	use_profile("owner");
	CHECK(collections::add(collections::Kind::WatchLater, entry("tt1", "", "")));
	CHECK(collections::add(collections::Kind::WatchLater, entry("", "srv-a", "jf-7")));
	CHECK(collections::add(collections::Kind::Favorites, entry("tt1", "", "")));
	CHECK(collections::list(collections::Kind::WatchLater).size() == 2);
	CHECK(collections::contains(collections::Kind::Favorites, entry("tt1", "", "")));
	// Reload from disk.
	collections::set_store_path_for_tests(path);
	CHECK(collections::list(collections::Kind::WatchLater).size() == 2);
	CHECK(collections::contains(collections::Kind::WatchLater, entry("", "srv-a", "jf-7")));
	CHECK(!collections::contains(collections::Kind::WatchLater, entry("", "srv-b", "jf-7")));
}

TEST(collections_remain_reachable_after_sign_out) {
	const std::string path = "/tmp/prism-collections-test3.json";
	std::remove(path.c_str());
	collections::set_store_path_for_tests(path);
	use_profile("owner");
	collections::add(collections::Kind::WatchLater, entry("", "srv-a", "jf-7"));
	// Signing out switches to the local profile. Its first visit inherits the
	// last signed-in store instead of showing an empty shelf.
	use_profile("local");
	CHECK(collections::list(collections::Kind::WatchLater).size() == 1);
	// A local edit becomes authoritative; removing the inherited title must
	// not resurrect it on the next load.
	collections::remove(collections::Kind::WatchLater, entry("", "srv-a", "jf-7"));
	CHECK(collections::list(collections::Kind::WatchLater).empty());
	collections::clear_for_tests();
	CHECK(collections::list(collections::Kind::WatchLater).empty());
}

TEST(collections_are_per_profile) {
	const std::string path = "/tmp/prism-collections-test2.json";
	std::remove(path.c_str());
	collections::set_store_path_for_tests(path);
	use_profile("owner");
	collections::add(collections::Kind::Favorites, entry("tt2", "", ""));
	use_profile("guest");
	CHECK(collections::list(collections::Kind::Favorites).empty());
	use_profile("owner");
	CHECK(collections::list(collections::Kind::Favorites).size() == 1);
}

TEST(collections_library_watched_and_hidden_are_independent) {
        const std::string path = "/tmp/prism-collections-test4.json";
        std::remove(path.c_str());
        collections::set_store_path_for_tests(path);
        use_profile("owner");
        const collections::Entry movie = entry("tt9", "", "");
        CHECK(collections::add(collections::Kind::Library, movie));
        CHECK(collections::add(collections::Kind::Watched, movie));
        CHECK(collections::add(collections::Kind::HiddenProgress, movie));
        CHECK(collections::contains(collections::Kind::Library, movie));
        CHECK(collections::contains(collections::Kind::Watched, movie));
        CHECK(collections::contains(collections::Kind::HiddenProgress, movie));
        CHECK(!collections::contains(collections::Kind::WatchLater, movie));
        CHECK(!collections::contains(collections::Kind::Favorites, movie));
        // Unwatching removes only that state; the library copy stays.
        CHECK(collections::remove(collections::Kind::Watched, movie));
        CHECK(!collections::contains(collections::Kind::Watched, movie));
        CHECK(collections::contains(collections::Kind::Library, movie));
        // Reload from disk: all three lists survive independently.
        collections::clear_for_tests();
        CHECK(collections::contains(collections::Kind::Library, movie));
        CHECK(collections::contains(collections::Kind::HiddenProgress, movie));
        CHECK(!collections::contains(collections::Kind::Watched, movie));
        // Another profile sees none of it.
        use_profile("guest");
        CHECK(collections::list(collections::Kind::Library).empty());
        CHECK(collections::list(collections::Kind::Watched).empty());
        CHECK(collections::list(collections::Kind::HiddenProgress).empty());
}
