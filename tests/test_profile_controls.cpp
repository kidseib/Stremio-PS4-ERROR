// Per-profile controls: visibility vs enforcement, the parent PIN, and the
// promise that one profile's rules never become another profile's defaults.
#include "../src/core/profile_controls.h"
#include "test.h"

TEST(profile_controls_default_to_shown) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	CHECK(settings.destination("search") == profile_controls::Access::SHOWN);
	CHECK(settings.service("server-1") == profile_controls::Access::SHOWN);
	CHECK(settings.can_open_destination("search"));
	CHECK(settings.can_open_service("server-1"));
	CHECK(!settings.has_parent_pin());
}

TEST(profile_controls_states_round_trip_and_stay_separate) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	profile_controls::set_destination(settings, "search", profile_controls::Access::HIDDEN);
	profile_controls::set_destination(settings, "discover", profile_controls::Access::BLOCKED);
	profile_controls::set_service(settings, "server-1", profile_controls::Access::BLOCKED);
	const std::string json = profile_controls::to_json(settings);
	CHECK(json.find("\"discover\":\"blocked\"") != std::string::npos);
	CHECK(json.find("server-1") != std::string::npos);

	profile_controls::Settings back;
	back.profile_id = "p1";
	CHECK(profile_controls::from_json(json, back));
	CHECK(back.destination("search") == profile_controls::Access::HIDDEN);
	CHECK(back.destination("discover") == profile_controls::Access::BLOCKED);
	CHECK(back.service("server-1") == profile_controls::Access::BLOCKED);
	CHECK(!back.can_open_service("server-1"));
	CHECK(back.destination("library") == profile_controls::Access::SHOWN);

	// A second profile reading the same file gets its own defaults, never p1's
	// restrictions.
	profile_controls::Settings other;
	other.profile_id = "p2";
	CHECK(profile_controls::from_json(json, other));
	CHECK(other.destination("discover") == profile_controls::Access::SHOWN);
	CHECK(other.can_open_service("server-1"));
}

TEST(profile_controls_parent_pin_is_hashed_and_salted) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	profile_controls::set_parent_pin(settings, "2468");
	CHECK(settings.has_parent_pin());
	CHECK(profile_controls::pin_matches(settings, "2468"));
	CHECK(!profile_controls::pin_matches(settings, "2469"));
	CHECK(!profile_controls::pin_matches(settings, "246")); // not four digits
	CHECK(!profile_controls::valid_pin("12a4"));
	CHECK(profile_controls::valid_pin("0000"));
	// The digits are never stored, and the same PIN under another profile id
	// produces a different fingerprint.
	CHECK(profile_controls::to_json(settings).find("2468") == std::string::npos);
	CHECK(profile_controls::hash_pin("p1", "2468") != profile_controls::hash_pin("p2", "2468"));
	profile_controls::set_parent_pin(settings, "");
	CHECK(!settings.has_parent_pin());
	CHECK(profile_controls::pin_matches(settings, "anything")); // no lock: nothing to ask
}
