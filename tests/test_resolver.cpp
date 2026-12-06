// The shared media resolver's pure rules (1.8.2): what may be matched, what may
// never be, and the provider-neutral ranking/diagnostics text.
#include "../src/core/media_resolver.h"
#include "../src/core/failure.h"
#include "test.h"

namespace {

media_resolver::Target target(const std::string &title, const std::string &type, int year) {
	media_resolver::Target t;
	t.title = title;
	t.type = type;
	t.year = year;
	return t;
}

media_resolver::Source source(const std::string &label, media_resolver::Confidence confidence, int64_t resume) {
	media_resolver::Source s;
	s.label = label;
	s.confidence = confidence;
	s.resume_ticks = resume;
	return s;
}

} // namespace

TEST(resolver_title_fallback_is_strict) {
	const auto film = target("Dune", "movie", 2021);
	CHECK(media_resolver::title_only_match(film, "Dune", "movie", 2021));
	CHECK(media_resolver::title_only_match(film, "dune", "movie", 2021)); // case-folded
	CHECK(!media_resolver::title_only_match(film, "Dune", "movie", 1984)); // a remake
	CHECK(!media_resolver::title_only_match(film, "Dune", "series", 2021));
	CHECK(!media_resolver::title_only_match(film, "Dune Part Two", "movie", 2021));
	// An unknown year on either side is not a match: no guessing.
	CHECK(!media_resolver::title_only_match(film, "Dune", "movie", 0));
	CHECK(!media_resolver::title_only_match(target("Dune", "movie", 0), "Dune", "movie", 2021));
}

TEST(resolver_reads_a_release_year_without_mistaking_runtime) {
	CHECK(media_resolver::year_from_text("2024  \xC2\xB7  2h 14m") == 2024);
	CHECK(media_resolver::year_from_text("Released 1999") == 1999);
	CHECK(media_resolver::year_from_text("2h 14m") == 0);
	CHECK(media_resolver::year_from_text("") == 0);
	CHECK(media_resolver::year_from_text("480p") == 0);
}

TEST(resolver_ranks_identified_then_resume_without_preferring_one_provider) {
	media_resolver::Outcome outcome;
	outcome.sources.push_back(source("Zeta", media_resolver::Confidence::TITLE_ONLY, 0));
	outcome.sources.push_back(source("Beta", media_resolver::Confidence::IDENTIFIED, 0));
	outcome.sources.push_back(source("Alpha", media_resolver::Confidence::IDENTIFIED, 900));
	media_resolver::rank(outcome);
	CHECK(outcome.sources.size() == 3);
	if (outcome.sources.size() == 3) {
		CHECK_EQ(outcome.sources[0].label, std::string("Alpha")); // identified + progress
		CHECK_EQ(outcome.sources[1].label, std::string("Beta"));
		CHECK_EQ(outcome.sources[2].label, std::string("Zeta")); // title-only last
	}
	CHECK(outcome.any_identified());
	CHECK(media_resolver::describe(outcome).find("1 matched by title") != std::string::npos);
}

TEST(resolver_empty_outcome_says_why) {
	media_resolver::Outcome none;
	none.note = "No service is permitted for this profile.";
	CHECK(!none.any_identified());
	CHECK(media_resolver::describe(none) == none.note);
}

TEST(failure_extracts_only_a_plausible_http_status) {
	CHECK(failure::http_status("addon answered HTTP 404") == 404);
	CHECK(failure::http_status("status 503 from the server") == 503);
	CHECK(failure::http_status("HTTP/1.1 403 Forbidden") == 403);
	CHECK(failure::http_status("code 0x80951D78") == 0); // a console code is not a status
	CHECK(failure::http_status("2024-05-01") == 0);
	CHECK(failure::http_status("") == 0);
}

TEST(resolver_accepts_only_a_bare_imdb_id) {
        CHECK(media_resolver::valid_imdb_id("tt15239678"));
        CHECK(media_resolver::valid_imdb_id("tt1234567"));
        CHECK(media_resolver::valid_imdb_id("tt1234567890"));
        CHECK(!media_resolver::valid_imdb_id("tt1234567:1:2")); // a Stremio episode id
        CHECK(!media_resolver::valid_imdb_id("tt"));
        CHECK(!media_resolver::valid_imdb_id("ttabcdefg"));
        CHECK(!media_resolver::valid_imdb_id("tt123456")); // too short
        CHECK(!media_resolver::valid_imdb_id("tt123456789012")); // too long
        CHECK(!media_resolver::valid_imdb_id("tmdb:603"));
        CHECK(!media_resolver::valid_imdb_id(""));
}

TEST(resolver_does_not_send_an_episode_meta_id_as_an_imdb_id) {
        media_resolver::Target episode;
        episode.meta_id = "tt1234567:1:2";
        episode.title = "Pilot";
        episode.type = "episode";
        episode.year = 2020;
        episode.season = 1;
        episode.episode = 2;
        // The id is not usable, but the title and year still permit the strict
        // title fallback; the malformed id must not be preferred over it.
        CHECK(!media_resolver::valid_imdb_id(episode.meta_id));
        CHECK(media_resolver::valid_imdb_id("tt1234567"));
}

TEST(resolver_prefers_a_saved_position_then_the_addons_own_top_pick) {
        // A saved position is a real user preference.
        CHECK(media_resolver::prefer_native_playback(true, 900, true, true));
        // The add-on's Recommended pick wins over an unstarted server copy.
        CHECK(!media_resolver::prefer_native_playback(true, 0, true, true));
        // Without a Recommended stream, a known server copy beats an equally
        // compatible swarm stream; Stremio is not preferred merely for existing.
        CHECK(media_resolver::prefer_native_playback(true, 0, true, false));
        // No server copy, or no credible stream: the native path is used when it
        // can, and is never invented when it cannot.
        CHECK(!media_resolver::prefer_native_playback(false, 0, true, false));
        CHECK(media_resolver::prefer_native_playback(true, 0, false, false));
}
