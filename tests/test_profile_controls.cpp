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
	CHECK(settings.youtube_enabled);
}

TEST(profile_controls_states_round_trip_and_stay_separate) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	profile_controls::set_destination(settings, "search", profile_controls::Access::HIDDEN);
	profile_controls::set_destination(settings, "discover", profile_controls::Access::BLOCKED);
	profile_controls::set_service(settings, "server-1", profile_controls::Access::BLOCKED);
	settings.youtube_enabled = false;
	const std::string json = profile_controls::to_json(settings);
	CHECK(json.find("\"youtube\":false") != std::string::npos);
	CHECK(json.find("\"discover\":\"blocked\"") != std::string::npos);
	CHECK(json.find("server-1") != std::string::npos);

	profile_controls::Settings back;
	back.profile_id = "p1";
	CHECK(profile_controls::from_json(json, back));
	CHECK(back.destination("search") == profile_controls::Access::HIDDEN);
	CHECK(back.destination("discover") == profile_controls::Access::BLOCKED);
	CHECK(back.service("server-1") == profile_controls::Access::BLOCKED);
	CHECK(!back.can_open_service("server-1"));
	CHECK(!back.youtube_enabled);
	CHECK(back.destination("library") == profile_controls::Access::SHOWN);

	// A second profile reading the same file gets its own defaults, never p1's
	// restrictions.
	profile_controls::Settings other;
	other.profile_id = "p2";
	CHECK(profile_controls::from_json(json, other));
	CHECK(other.destination("discover") == profile_controls::Access::SHOWN);
	CHECK(other.can_open_service("server-1"));
	CHECK(other.youtube_enabled);
}

TEST(profile_controls_sign_out_merges_the_stricter_rules) {
	profile_controls::Settings local;
	local.profile_id = "local";
	local.allow_unrated = true;
	profile_controls::Settings child;
	child.profile_id = "child";
	profile_controls::set_destination(child, "search", profile_controls::Access::BLOCKED);
	profile_controls::set_service(child, "server-1", profile_controls::Access::HIDDEN);
	child.age_limit = true;
	child.max_age = 12;
	child.allow_unrated = false;
	child.youtube_enabled = false;
	profile_controls::set_parent_pin(child, "2468");
	profile_controls::merge_stricter(local, child);
	CHECK(local.destination("search") == profile_controls::Access::BLOCKED);
	CHECK(local.service("server-1") == profile_controls::Access::HIDDEN);
	CHECK(local.age_limit);
	CHECK_EQ(local.max_age, 12);
	CHECK(!local.allow_unrated);
	CHECK(!local.youtube_enabled);
	CHECK(local.has_parent_pin());
	CHECK(profile_controls::pin_matches(local, "2468"));

	// An already stricter local profile keeps its lower age limit and PIN.
	profile_controls::Settings strict_local;
	strict_local.profile_id = "local";
	strict_local.age_limit = true;
	strict_local.max_age = 7;
	profile_controls::set_parent_pin(strict_local, "1357");
	profile_controls::merge_stricter(strict_local, child);
	CHECK_EQ(strict_local.max_age, 7);
	CHECK(profile_controls::pin_matches(strict_local, "1357"));
}

TEST(profile_controls_parent_pin_uses_pbkdf2_and_upgrades_a_1_7_record) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	profile_controls::set_parent_pin(settings, "2468");
	CHECK(profile_controls::pin_record_is_current(settings.parent_pin));
	CHECK(settings.parent_pin.find("pbkdf2-sha256$60000$") == 0);
	CHECK(settings.parent_pin.find("2468") == std::string::npos);

	profile_controls::Settings second;
	second.profile_id = "p2";
	profile_controls::set_parent_pin(second, "2468");
	CHECK(second.parent_pin != settings.parent_pin); // random salt per record

	// A 1.7 FNV fingerprint still unlocks, and is replaced on success.
	profile_controls::Settings old;
	old.profile_id = "p1";
	old.parent_pin = profile_controls::hash_pin("p1", "2468");
	CHECK(!profile_controls::pin_record_is_current(old.parent_pin));
	CHECK(profile_controls::pin_matches(old, "2468"));
	CHECK(profile_controls::pin_check(old, "2468", 1000) == profile_controls::PinResult::Ok);
	CHECK(profile_controls::pin_record_is_current(old.parent_pin));
	CHECK(profile_controls::pin_matches(old, "2468"));
	CHECK(!profile_controls::pin_matches(old, "2469"));
}

TEST(profile_controls_pin_guesses_are_throttled_and_persisted) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	profile_controls::set_parent_pin(settings, "2468");
	for (int i = 0; i < 5; i++) {
		CHECK(profile_controls::pin_check(settings, "1111", 1000) == profile_controls::PinResult::Wrong);
	}
	CHECK(settings.pin_failures == 5);
	CHECK(profile_controls::pin_retry_after(settings, 1000) > 0);
	// While locked, even the right PIN is not checked.
	CHECK(profile_controls::pin_check(settings, "2468", 1000) == profile_controls::PinResult::Throttled);
	CHECK(profile_controls::pin_retry_after(settings, 5000) == 0);
	CHECK(profile_controls::pin_check(settings, "2468", 5000) == profile_controls::PinResult::Ok);
	CHECK(settings.pin_failures == 0);
	CHECK(settings.pin_lock_until == 0);
	// The counters survive a save/load, so a relaunch does not reset them.
	settings.pin_failures = 4;
	profile_controls::Settings back;
	back.profile_id = "p1";
	CHECK(profile_controls::from_json(profile_controls::to_json(settings), back));
	CHECK(back.pin_failures == 4);
}

TEST(profile_controls_unified_home_is_opt_in_and_never_inferred) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	CHECK(!settings.unified_home);
	// A 1.7 file stored "unified": true while nothing consumed it; reading it
	// must not silently switch a household into aggregation.
	profile_controls::Settings back;
	back.profile_id = "p1";
	const std::string legacy = "{\"version\":1,\"profiles\":{\"p1\":{\"unified\":true}}}";
	CHECK(profile_controls::from_json(legacy, back));
	CHECK(!back.unified_home);
	settings.unified_home = true;
	CHECK(profile_controls::to_json(settings).find("\"unified_home\":true") != std::string::npos);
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

TEST(profile_controls_home_rows_are_per_profile_and_default_shown) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	CHECK(settings.home_row_enabled("continue-watching"));
	CHECK(settings.home_row_enabled("favorites"));
	settings.home_rows["favorites"] = true; // only disabled rows are stored
	const std::string json = profile_controls::to_json(settings);
	CHECK(json.find("\"favorites\":true") != std::string::npos);
	CHECK(json.find("continue-watching") == std::string::npos);
	profile_controls::Settings back;
	back.profile_id = "p1";
	CHECK(profile_controls::from_json(json, back));
	CHECK(!back.home_row_enabled("favorites"));
	CHECK(back.home_row_enabled("watch-later"));
}

// 1.9.13: the interface scale is stored with the profile's other settings, so
// it survives a restart and each profile keeps its own size.
TEST(profile_controls_interface_scale_is_per_profile) {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	CHECK_EQ(settings.ui_scale, 0); // Auto
	settings.ui_scale = 165;
	const std::string json = profile_controls::to_json(settings);
	CHECK(json.find("\"ui_scale\":165") != std::string::npos);
	profile_controls::Settings back;
	back.profile_id = "p1";
	CHECK(profile_controls::from_json(json, back));
	CHECK_EQ(back.ui_scale, 165);
	// Another profile reading the same file keeps its own Auto default.
	profile_controls::Settings other;
	other.profile_id = "p2";
	CHECK(profile_controls::from_json(json, other));
	CHECK_EQ(other.ui_scale, 0);
	// A hand-edited value outside the slider range means Auto, not a broken size.
	profile_controls::Settings wild;
	wild.profile_id = "p1";
	CHECK(profile_controls::from_json("{\"version\":2,\"profiles\":{\"p1\":{\"ui_scale\":900}}}", wild));
	CHECK_EQ(wild.ui_scale, 0);
	// Signing out merges restrictions, never appearance.
	profile_controls::Settings local;
	local.profile_id = "local";
	profile_controls::merge_stricter(local, settings);
	CHECK_EQ(local.ui_scale, 0);
}
