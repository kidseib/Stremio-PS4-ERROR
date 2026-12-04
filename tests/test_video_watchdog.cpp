// The no-frame watchdog must fire when the media clock advances but no new
// frame reaches the renderer, including after a first frame. It must not fire
// for audio-only streams, pauses, buffering with a stopped clock, or seeks.
#include "../src/video/video_watchdog.h"
#include "test.h"

TEST(video_watchdog_ignores_audio_only_paused_and_seeking_playback) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(100.0, true, false, 0, 0)); // no video track: a real audio stream
	CHECK(!w.update(100.0, false, true, 0, 0)); // paused
	CHECK(!w.update(0.25, true, true, 0, 0));   // first PLAYING observation
	CHECK(!w.update(0.25, true, true, 0, 30));  // seek: fresh window, not a failure
	CHECK(!w.fired());
}

TEST(video_watchdog_requires_the_full_timeout_after_clock_progress) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(0.25, true, true, 0, 0)); // gate at position 0
	CHECK(!w.update(0.25, true, true, 0, 0.3));
	CHECK(!w.update(0.25, true, true, 0, 0.6)); // clock has progressed 0.5 s
	for (int i = 1; i <= 30; i++) CHECK(!w.update(0.25, true, true, 0, 0.6 + i * 0.25));
	CHECK(w.update(0.25, true, true, 0, 8.1)); // exactly 8 s of counting
	CHECK(w.fired());
	CHECK(!w.update(100.0, true, true, 0, 9.0)); // reports once, stays fired
	CHECK(w.fired());
	CHECK(!w.update(0.25, false, true, 0, 9.0)); // a pause does not clear the fired state
	CHECK(w.fired());
	w.reset();
	CHECK(!w.fired());
}

TEST(video_watchdog_detects_a_stall_after_the_first_frame) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(0.25, true, true, 1, 0)); // one valid frame is on screen
	for (int i = 1; i <= 33; i++) CHECK(!w.update(0.25, true, true, 1, i * 0.25));
	CHECK(!w.fired());
	CHECK(w.update(0.25, true, true, 1, 9.0));
	CHECK(w.fired());
}

TEST(video_watchdog_a_new_frame_resets_the_gate) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(0.25, true, true, 1, 0));
	for (int i = 1; i <= 28; i++) CHECK(!w.update(0.25, true, true, 1, i * 0.25)); // 7 s
	CHECK(!w.update(0.25, true, true, 2, 7.0)); // next decoded frame
	CHECK_EQ(w.elapsed(), 0.0);
	for (int i = 1; i <= 33; i++) CHECK(!w.update(0.25, true, true, 2, 7.0 + i * 0.25));
	CHECK(!w.fired());
	CHECK(w.update(0.25, true, true, 2, 16.0));
	CHECK(w.fired());
}

TEST(video_watchdog_does_not_fire_while_the_clock_is_stopped) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(0.25, true, true, 0, 0));
	for (int i = 0; i < 8; i++) CHECK(!w.update(0.25, true, true, 0, 0.6)); // buffering, position frozen
	CHECK(!w.fired());
	// Once the clock moves again, the full timeout is required.
	for (int i = 1; i <= 33; i++) CHECK(!w.update(0.25, true, true, 0, 0.6 + i * 0.25));
	CHECK(!w.fired());
	CHECK(w.update(0.25, true, true, 0, 9.0));
	CHECK(w.fired());
}

TEST(video_watchdog_caps_a_long_frame_delta_and_can_rearm) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(0.1, true, true, 0, 0));
	CHECK(!w.update(0.1, true, true, 0, 0.6));
	CHECK(!w.update(100.0, true, true, 0, 1.0)); // capped to 0.5 s, not an instant failure
	CHECK_EQ(w.elapsed(), 0.6); // 0.1 s already counted + the capped 0.5 s
	w.reset();
	CHECK(!w.fired());
	CHECK_EQ(w.elapsed(), 0.0);
	CHECK(!w.update(0.1, true, true, 0, 1.0));
	for (int i = 0; i < 16; i++) CHECK(!w.update(0.5, true, true, 0, 1.0 + (i + 1) * 0.5));
	CHECK(w.update(0.5, true, true, 0, 10.0)); // exactly 8 s
	CHECK(w.fired());
}
