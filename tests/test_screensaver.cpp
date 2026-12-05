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
