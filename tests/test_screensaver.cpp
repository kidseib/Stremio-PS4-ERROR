// Screensaver defaults and labels (1.8.6): the owner gets Shuffle, 10 minutes,
// 25% brightness and slow-to-normal motion without configuring anything.
#include "../src/ui/screensaver.h"
#include "test.h"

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
