// Screensaver defaults, labels and the activation policy (1.8.6, hardened in
// 1.9.1): every mode, timeout boundary, splash gate and playback state is
// decided by one pure function, so a console-only regression can be reproduced
// on the desktop.
#include "../src/ui/screensaver.h"
#include "test.h"

namespace {
screensaver::Settings settings_with(screensaver::Mode mode) {
	screensaver::Settings s;
	s.mode = mode;
	return s;
}
} // namespace

TEST(screensaver_defaults_match_the_owner_brief) {
	screensaver::Settings s;
	CHECK(s.mode == screensaver::Mode::Shuffle);
	CHECK(s.timeout_minutes == 10);
	CHECK(s.brightness == 25);
	CHECK(s.clock);
	CHECK(s.on_pause);
}

TEST(screensaver_offers_every_mode) {
	CHECK(screensaver::mode_count() == 7);
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::PosterDrift)) == "Poster Drift");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Cinema)) == "Cinema");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Minimal)) == "Minimal");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Shuffle)) == "Shuffle");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Dim)) == "Simple dimming");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Black)) == "Black screen");
	CHECK(std::string(screensaver::mode_name(screensaver::Mode::Disabled)) == "Disabled");
}

TEST(screensaver_idle_time_is_wall_clock_not_frame_time) {
	// Ten minutes of real time is ten minutes even if frames stalled.
	screensaver::Settings s;
	CHECK_EQ(screensaver::idle_seconds(1600.0, 1000.0), 600.0);
	CHECK_EQ(screensaver::idle_seconds(1000.0, 1000.0), 0.0);
	CHECK_EQ(screensaver::idle_seconds(200.0, 1000.0), 0.0); // clock went backwards
	CHECK_EQ(screensaver::idle_seconds(200.0, 0.0), 0.0);    // no anchor yet
	// A wake at t=610 restarts the full timeout.
	CHECK(!screensaver::should_activate(screensaver::idle_seconds(1209.9, 610.0), 600.0,
			s, true, false, false));
	CHECK(screensaver::should_activate(screensaver::idle_seconds(1210.0, 610.0), 600.0,
			s, true, false, false));
}

TEST(screensaver_activates_in_every_enabled_mode_after_the_timeout) {
	const screensaver::Mode modes[] = { screensaver::Mode::PosterDrift, screensaver::Mode::Cinema,
		screensaver::Mode::Minimal, screensaver::Mode::Shuffle, screensaver::Mode::Dim, screensaver::Mode::Black };
	for (screensaver::Mode mode : modes) {
		const screensaver::Settings s = settings_with(mode);
		CHECK(screensaver::should_activate(599.9, 600.0, s, true, false, false) == false);
		CHECK(screensaver::should_activate(600.0, 600.0, s, true, false, false) == true);
		// The desktop harness uses an accelerated wait; the rule is identical.
		CHECK(screensaver::should_activate(0.5, 0.5, s, true, false, false) == true);
	}
}

TEST(screensaver_respects_disabled_splash_and_playback) {
	screensaver::Settings s = settings_with(screensaver::Mode::Disabled);
	CHECK(!screensaver::should_activate(9999.0, 600.0, s, true, false, false));
	s.mode = screensaver::Mode::Shuffle;
	CHECK(!screensaver::should_activate(9999.0, 600.0, s, false, false, false)); // launch splash
	CHECK(!screensaver::should_activate(9999.0, 600.0, s, true, true, false));   // playing video
	CHECK(screensaver::should_activate(9999.0, 600.0, s, true, true, true));     // paused, allowed
	// The owner turned "While paused" off: a paused player still blocks it.
	s.on_pause = false;
	CHECK(!screensaver::should_activate(9999.0, 600.0, s, true, true, true));
	// And a live player still blocks it even after a long pause.
	s.on_pause = true;
	CHECK(!screensaver::should_activate(600.0, 600.0, s, true, true, false));
}

TEST(screensaver_does_not_count_video_or_autoplay_handoff_as_idle) {
	using namespace screensaver;
	Settings s;
	IdleTracker tracker;
	tracker.observe(100, Activity::Browse);
	tracker.observe(110, Activity::Busy);
	tracker.observe(4000, Activity::Busy); // a long episode
	CHECK_EQ(tracker.seconds(4000), 0.0);
	CHECK(!allows_idle(Activity::Busy, s)); // resolving the next episode too
	tracker.observe(4015, Activity::Busy);
	tracker.observe(4020, Activity::Browse); // no next episode / exhausted sources
	CHECK_EQ(tracker.seconds(4020), 0.0);
	CHECK(!should_activate(tracker.seconds(4619), 600, s, true, false, false));
	CHECK(should_activate(tracker.seconds(4620), 600, s, true, false, false));
}

TEST(screensaver_starts_a_fresh_timer_when_paused_and_resumed) {
	using namespace screensaver;
	IdleTracker tracker;
	Settings s;
	tracker.observe(100, Activity::Busy);
	tracker.observe(2000, Activity::Paused);
	CHECK_EQ(tracker.seconds(2000), 0.0);
	CHECK(allows_idle(Activity::Paused, s));
	CHECK_EQ(tracker.seconds(2600), 600.0);
	s.on_pause = false;
	CHECK(!allows_idle(Activity::Paused, s));
	tracker.observe(2601, Activity::Busy);
	CHECK_EQ(tracker.seconds(2601), 0.0);
	CHECK(!allows_idle(Activity::Busy, s));
}

TEST(screensaver_wake_consumes_held_button_until_release) {
	screensaver::WakeInput wake;
	CHECK(wake.consume(true, true, true));
	CHECK(wake.consume(false, true, false));
	CHECK(wake.consume(false, true, true)); // controller repeat
	CHECK(wake.consume(false, false, false)); // release frame
	CHECK(!wake.consume(false, true, true)); // new intentional input
}

#include "../src/ui/playback_intent.h"

TEST(autoplay_requested_episode_wins_over_saved_progress) {
	using namespace playback_intent;
	CHECK_EQ(initial_video("tt1234567:2:4", "tt1234567:2:3", "series", "tt1234567"),
			std::string("tt1234567:2:4"));
	CHECK_EQ(initial_video("", "tt1234567:2:3", "series", "tt1234567"),
			std::string("tt1234567:2:3"));
	CHECK(initial_video("", "", "series", "tt1234567").empty());
	CHECK_EQ(initial_video("", "", "movie", "tt1234567"), std::string("tt1234567"));
	CHECK_EQ(episode_part("custom:provider:show:2:4", 1), 2);
	CHECK_EQ(episode_part("custom:provider:show:2:4", 2), 4);
	CHECK_EQ(episode_part("tt1234567", 1), -1);
	CHECK_EQ(episode_part("tt1234567:999999999999:4", 1), -1);
}

TEST(autoplay_waits_for_every_source_resolution_path) {
	using playback_intent::autoplay_ready;
	// Without an early add-on source, every path must finish first.
	auto ready = [](bool meta, bool native, bool direct, bool episodes, bool streams_done, bool no_video) {
		return autoplay_ready(meta, native, direct, episodes, streams_done, false, no_video);
	};
	CHECK(!ready(true, false, false, false, true, false));
	CHECK(!ready(false, true, false, false, true, false));
	CHECK(!ready(false, false, true, false, true, false));
	CHECK(!ready(false, false, false, true, true, false));
	CHECK(!ready(false, false, false, false, false, false));
	CHECK(ready(false, false, false, false, true, false));
	// A series with no episode and no sources must conclude rather than hang.
	CHECK(ready(false, false, false, false, false, true));
}

TEST(autoplay_does_not_use_an_early_addon_source_while_a_server_copy_loads) {
	using playback_intent::autoplay_ready;
	// An add-on stream that arrived early must not let Play Best run while the
	// card's server item, the server lookup, the Stremio meta or the episode
	// list is still loading.
	CHECK(!autoplay_ready(true, false, false, false, false, true, false));
	CHECK(!autoplay_ready(false, true, false, false, false, true, false));
	CHECK(!autoplay_ready(false, false, true, false, false, true, false));
	CHECK(!autoplay_ready(false, false, false, true, false, true, false));
	// Once those have settled, one arrived source is enough: a stalled add-on
	// cannot hold Play Best.
	CHECK(autoplay_ready(false, false, false, false, false, true, false));
	CHECK(autoplay_ready(false, false, false, false, true, false, false));
	// No source yet and the add-ons still loading: keep waiting.
	CHECK(!autoplay_ready(false, false, false, false, false, false, false));
	CHECK(autoplay_ready(false, false, false, false, false, false, true));
}

TEST(source_row_stays_on_its_addon_when_server_copies_arrive_late) {
	using playback_intent::row_after_native_change;
	// The user moved onto add-on row 2 when no server copy was listed yet.
	// One server copy arrives above it: the highlight moves down with the row.
	CHECK_EQ(row_after_native_change(0, 1, 2, true), 3);
	CHECK_EQ(row_after_native_change(1, 2, 3, true), 4);
	// A highlight on a server row stays on a server row.
	CHECK_EQ(row_after_native_change(1, 2, 0, true), 0);
	CHECK_EQ(row_after_native_change(2, 1, 1, true), 0);
	// The list is rebuilt without server rows: row 3 becomes add-on row 1.
	CHECK_EQ(row_after_native_change(2, 0, 3, true), 1);
	CHECK_EQ(row_after_native_change(2, 0, 1, true), 0);
	// A selection the user never moved is left at the top of the list.
	CHECK_EQ(row_after_native_change(0, 2, 0, false), 0);
	CHECK_EQ(row_after_native_change(2, 0, 3, false), 3);
	// With no server rows yet, row 0 is the first add-on row: it moves to 1.
	CHECK_EQ(row_after_native_change(0, 1, 0, true), 1);
}

TEST(autoplay_replaces_prior_details_instead_of_growing_the_stack) {
	using playback_intent::autoplay_pop_count;
	int depth = 3; // home, details, player
	for (int episode = 0; episode < 40; ++episode) {
		depth -= autoplay_pop_count(true, depth > 2);
		depth += 2; // new details and new player
		CHECK_EQ(depth, 3);
	}
	CHECK_EQ(autoplay_pop_count(false, true), 1); // preserve a source picker or Home
	CHECK_EQ(autoplay_pop_count(true, false), 1); // cannot remove root
}
