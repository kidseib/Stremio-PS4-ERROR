// Confirmed cross-provider mappings (1.8.4): remembered decisions survive a
// reload, replace cleanly, and never leak one service's copy to another.
#include "../src/core/confirmed_matches.h"
#include "../src/core/media_resolver.h"
#include "test.h"

#include <cstdio>

namespace {

confirmed_matches::Match match(const std::string &connection, const std::string &item, const std::string &title) {
	confirmed_matches::Match m;
	m.connection_id = connection;
	m.item_id = item;
	m.type = "movie";
	m.title = title;
	m.year = 1984;
	return m;
}

} // namespace

TEST(confirmed_matches_survive_a_reload) {
	const std::string path = "/tmp/prism-confirmed-test.json";
	std::remove(path.c_str());
	confirmed_matches::set_store_path_for_tests(path);
	CHECK(confirmed_matches::remember("tt-custom-1", match("srv-a", "jf-42", "A Film")));
	CHECK(confirmed_matches::size() == 1);
	const confirmed_matches::Match *found = confirmed_matches::find("tt-custom-1", "srv-a");
	CHECK(found != nullptr);
	CHECK(found && found->item_id == "jf-42");

	// A fresh process (simulated by clearing the cache) reads the same answer.
	confirmed_matches::set_store_path_for_tests(path);
	found = confirmed_matches::find("tt-custom-1", "srv-a");
	CHECK(found != nullptr && found->item_id == "jf-42");

	// One service's choice never answers for another.
	CHECK(confirmed_matches::find("tt-custom-1", "srv-b") == nullptr);
	CHECK(confirmed_matches::find("tt-other", "srv-a") == nullptr);
}

TEST(confirmed_matches_replace_and_forget_one_service_only) {
	const std::string path = "/tmp/prism-confirmed-test2.json";
	std::remove(path.c_str());
	confirmed_matches::set_store_path_for_tests(path);
	CHECK(confirmed_matches::remember("tt-custom-2", match("srv-a", "jf-1", "A Film")));
	CHECK(confirmed_matches::remember("tt-custom-2", match("srv-b", "jf-2", "A Film")));
	CHECK(confirmed_matches::remember("tt-custom-2", match("srv-a", "jf-9", "A Film")));
	CHECK(confirmed_matches::all("tt-custom-2").size() == 2);
	const confirmed_matches::Match *a = confirmed_matches::find("tt-custom-2", "srv-a");
	CHECK(a && a->item_id == "jf-9");
	CHECK(confirmed_matches::forget("tt-custom-2", "srv-a"));
	CHECK(confirmed_matches::find("tt-custom-2", "srv-a") == nullptr);
	CHECK(confirmed_matches::find("tt-custom-2", "srv-b") != nullptr);
}

TEST(resolver_describes_candidates_as_needing_confirmation) {
	media_resolver::Outcome outcome;
	media_resolver::Source s;
	s.label = "Living room";
	s.confidence = media_resolver::Confidence::CANDIDATE;
	outcome.sources.push_back(s);
	CHECK(media_resolver::describe(outcome).find("to confirm") != std::string::npos);
	// Candidates never count as identified, so Play Best keeps asking.
	CHECK(!outcome.any_identified());
}
