// 1.8.7 eligibility: one answer for every screen and the resolver.
#include "../src/core/access_policy.h"
#include "../src/core/unified.h"
#include "test.h"

TEST(ratings_are_understood_across_systems) {
	CHECK(access_policy::rating_age("G") == 0);
	CHECK(access_policy::rating_age("TV-Y7") == 7);
	CHECK(access_policy::rating_age("PG") == 7);
	CHECK(access_policy::rating_age("PG-13") == 13);
	CHECK(access_policy::rating_age("TV-MA") == 17);
	CHECK(access_policy::rating_age("R") == 17);
	CHECK(access_policy::rating_age("FSK 16") == 16);
	CHECK(access_policy::rating_age("not-a-rating") == -1);
}

TEST(all_ages_certifications_are_zero_not_unknown) {
	// These are real values from Jellyfin libraries and add-ons. Treating them
	// as unknown hid every all-ages title from a restricted profile.
	CHECK(access_policy::rating_age("All") == 0);
	CHECK(access_policy::rating_age("All Ages") == 0);
	CHECK(access_policy::rating_age("ALL AGES") == 0);
	CHECK(access_policy::rating_age("Everyone") == 0);
	CHECK(access_policy::rating_age("E") == 0);
	CHECK(access_policy::rating_age("EC") == 0);
	CHECK(access_policy::rating_age("General") == 0);
	CHECK(access_policy::rating_age("Kids") == 0);
	CHECK(access_policy::rating_age("Suitable for all ages") == 0);
	CHECK(access_policy::rating_age("TV-G") == 0);
	CHECK(access_policy::rating_age("U") == 0); // BBFC universal
	CHECK(access_policy::rating_age("Approved") == 0); // legacy US all-ages mark
}

TEST(named_labels_beat_digit_extraction) {
	// "NC-17" contains 17 but is an adults-only rating: reading the digits
	// alone let a 17-year-old profile through.
	CHECK(access_policy::rating_age("NC-17") == 18);
	CHECK(access_policy::rating_age("NC17") == 18);
	CHECK(access_policy::rating_age("X") == 18);
	CHECK(access_policy::rating_age("Rated PG-13") == 13);
	CHECK(access_policy::rating_age("Rating: TV-14") == 14);
	CHECK(access_policy::rating_age("TV-Y7-FV") == 7);
	CHECK(access_policy::rating_age("M") == 15);
}

TEST(rated_prefix_uses_esrb_ages) {
	// "Rated M" is ESRB Mature (17+); bare "M" is Australia's M (15).
	CHECK(access_policy::rating_age("Rated M") == 17);
	CHECK(access_policy::rating_age("RATED M") == 17);
	CHECK(access_policy::rating_age("Rated T") == 13);
	CHECK(access_policy::rating_age("Rated E") == 0);
	CHECK(access_policy::rating_age("Rated AO") == 18);
	CHECK(access_policy::rating_age("M") == 15);
}

TEST(national_ratings_with_a_slash_are_one_value) {
	// Portugal writes M/12, M/14, M/16 and M/18. Splitting on the slash would
	// read the "M" (15) and ignore the number.
	CHECK(access_policy::rating_age("M/12") == 12);
	CHECK(access_policy::rating_age("M/14") == 14);
	CHECK(access_policy::rating_age("M/16") == 16);
	CHECK(access_policy::rating_age("M/18") == 18);
	// Between two numbers the slash still separates values.
	CHECK(access_policy::rating_age("12/16") == 16);
}

TEST(multi_value_certifications_take_the_strictest) {
	// A source that lists several certifications must not be able to hide the
	// stricter one behind the first or the lowest.
	CHECK(access_policy::rating_age("TV-14, TV-MA") == 17);
	CHECK(access_policy::rating_age("TV-MA; TV-14") == 17);
	CHECK(access_policy::rating_age("FSK 12/16") == 16);
	CHECK(access_policy::rating_age("PG-13 | TV-MA") == 17);
	CHECK(access_policy::rating_age("All, TV-MA") == 17);
}

TEST(hostile_and_missing_certifications_never_throw) {
	// Add-on metadata is untrusted. An overlong numeric field used to reach
	// std::stoi, which throws std::out_of_range inside every filter path.
	CHECK(access_policy::rating_age("999999999999999999999999") == -1);
	CHECK(access_policy::rating_age("123456789012345678901234567890") == -1);
	CHECK(access_policy::rating_age("2024") == -1); // a year is not an age
	CHECK(access_policy::rating_age("99") == -1);
	CHECK(access_policy::rating_age("") == -1);
	CHECK(access_policy::rating_age("   ") == -1);
	CHECK(access_policy::rating_age("Not Rated") == -1);
	CHECK(access_policy::rating_age("NR") == -1);
	CHECK(access_policy::rating_age("Unrated") == -1);
}

TEST(no_limit_allows_everything) {
	profile_controls::Settings s;
	CHECK(access_policy::rating_allowed(s, ""));
	CHECK(access_policy::rating_allowed(s, "NC-17"));
}

TEST(restricted_profiles_fail_closed_on_unknown_ratings) {
	profile_controls::Settings s;
	s.age_limit = true;
	s.max_age = 12;
	s.allow_unrated = false;
	CHECK(access_policy::rating_allowed(s, "PG"));
	CHECK(!access_policy::rating_allowed(s, "PG-13")); // 13 is above the 12 limit
	CHECK(!access_policy::rating_allowed(s, ""));
	CHECK(!access_policy::rating_allowed(s, "Some new system"));
	s.allow_unrated = true;
	CHECK(access_policy::rating_allowed(s, ""));
	CHECK(access_policy::rating_allowed(s, "Some new system"));
	CHECK(!access_policy::rating_allowed(s, "R"));
}

TEST(stremio_is_a_service_with_the_same_states) {
	profile_controls::Settings s;
	CHECK(access_policy::stremio_allowed(s));
	CHECK(access_policy::stremio_visible(s));
	s.stremio = profile_controls::Access::HIDDEN;
	CHECK(access_policy::stremio_allowed(s));
	CHECK(!access_policy::stremio_visible(s));
	s.stremio = profile_controls::Access::BLOCKED;
	CHECK(!access_policy::stremio_allowed(s));
	CHECK(!access_policy::stremio_visible(s));
}

TEST(library_allowlists_default_to_allowed) {
	profile_controls::Settings s;
	CHECK(access_policy::library_allowed(s, access_policy::library_key("server", "movies")));
	access_policy::set_library_allowed(s, "server", "movies", false);
	CHECK(!access_policy::library_allowed(s, access_policy::library_key("server", "movies")));
	CHECK(access_policy::library_allowed(s, access_policy::library_key("server", "shows")));
	access_policy::set_library_allowed(s, "server", "movies", true);
	CHECK(access_policy::library_allowed(s, access_policy::library_key("server", "movies")));
}

TEST(policy_fields_survive_the_settings_file) {
	profile_controls::Settings s;
	s.profile_id = "kid";
	s.stremio = profile_controls::Access::BLOCKED;
	s.age_limit = true;
	s.max_age = 13;
	s.allow_unrated = true;
	access_policy::set_library_allowed(s, "srv", "lib-movies", false);
	profile_controls::Settings back;
	back.profile_id = "kid";
	CHECK(profile_controls::from_json(profile_controls::to_json(s), back));
	CHECK(back.stremio == profile_controls::Access::BLOCKED);
	CHECK(back.age_limit);
	CHECK(back.max_age == 13);
	CHECK(back.allow_unrated);
	CHECK(!access_policy::library_allowed(back, access_policy::library_key("srv", "lib-movies")));
}

TEST(policy_fingerprint_changes_when_a_rule_changes) {
	profile_controls::Settings s;
	const std::string baseline = access_policy::fingerprint(s);
	s.age_limit = true;
	CHECK(access_policy::fingerprint(s) != baseline);
	const std::string aged = access_policy::fingerprint(s);
	s.stremio = profile_controls::Access::HIDDEN;
	CHECK(access_policy::fingerprint(s) != aged);
	const std::string hidden = access_policy::fingerprint(s);
	s.stremio = profile_controls::Access::BLOCKED;
	CHECK(access_policy::fingerprint(s) != hidden);
	access_policy::set_library_allowed(s, "srv", "kids", false);
	CHECK(access_policy::fingerprint(s) != hidden);
}

TEST(certification_cache_is_bounded_and_prefers_the_titles_own_rating) {
	access_policy::clear_certification_cache();
	CHECK(access_policy::cached_certification("tt1").empty());
	CHECK(access_policy::effective_certification("tt1", "R") == "R");
	access_policy::remember_certification("tt1", "PG-13");
	CHECK(access_policy::cached_certification("tt1") == "PG-13");
	CHECK(access_policy::effective_certification("tt1", "") == "PG-13");
	// A fresh value from the title always wins over the remembered one.
	CHECK(access_policy::effective_certification("tt1", "TV-MA") == "TV-MA");
	access_policy::remember_certification("tt1", "R");
	CHECK(access_policy::cached_certification("tt1") == "R");
	access_policy::remember_certification("", "R");
	access_policy::remember_certification("tt2", "");
	CHECK(access_policy::cached_certification("").empty());
	CHECK(access_policy::cached_certification("tt2").empty());
	// Bounded: the oldest entry is evicted instead of growing without limit.
	for (int i = 0; i < 300; i++) access_policy::remember_certification("c" + std::to_string(i), "G");
	CHECK(access_policy::cached_certification("tt1").empty());
	CHECK(access_policy::cached_certification("c299") == "G");
	access_policy::clear_certification_cache();
	CHECK(access_policy::cached_certification("c299").empty());
}

TEST(library_allowlists_fail_closed_when_the_library_is_unknown) {
	profile_controls::Settings s;
	CHECK(access_policy::library_id_allowed(s, "srv", "")); // no restrictions: anything goes
	access_policy::set_library_allowed(s, "srv", "lib-movies", false);
	CHECK(access_policy::any_library_restricted(s));
	CHECK(!access_policy::library_id_allowed(s, "srv", "")); // cannot prove the library
	CHECK(!access_policy::library_id_allowed(s, "srv", "lib-movies"));
	CHECK(access_policy::library_id_allowed(s, "srv", "lib-shows"));
	CHECK(access_policy::library_id_allowed(s, "other", "lib-shows")); // a block on one server does not touch another
}

TEST(youtube_hub_respects_unrated_and_account_profile_permissions) {
    profile_controls::Settings s;
    CHECK(access_policy::youtube_visible(s));
    CHECK(access_policy::youtube_account_allowed(s));
    s.age_limit = true; s.allow_unrated = false;
    CHECK(!access_policy::youtube_visible(s));
    CHECK(!access_policy::youtube_account_allowed(s));
    s.allow_unrated = true;
    CHECK(access_policy::youtube_visible(s));
    CHECK(!access_policy::youtube_account_allowed(s));
    s.youtube_enabled = false;
    CHECK(!access_policy::youtube_visible(s));
    CHECK(!access_policy::youtube_account_allowed(s));
}
