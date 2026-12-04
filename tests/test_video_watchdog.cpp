// The no-frame watchdog must fire for a playing stream that reports video but
// presents no frame, and must not fire for audio-only streams, pauses,
// buffering, or a normal first frame.
#include "../src/video/video_watchdog.h"
#include "test.h"

TEST(video_watchdog_ignores_audio_only_and_paused_playback) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(100.0, true, false, false)); // no video track: a real audio stream
	CHECK(!w.update(100.0, false, true, false)); // paused / buffering
	CHECK(!w.fired());
}

TEST(video_watchdog_requires_the_full_timeout_with_video_and_no_frame) {
	video::AudioOnlyWatchdog w;
	for (int i = 0; i < 31; i++) CHECK(!w.update(0.25, true, true, false)); // 7.75 s
	CHECK(!w.fired());
	CHECK(w.update(0.25, true, true, false)); // exactly 8 s
	CHECK(w.fired());
	// It reports the condition once, not every frame.
	CHECK(!w.update(100.0, true, true, false));
}

TEST(video_watchdog_resets_when_a_frame_arrives) {
	video::AudioOnlyWatchdog w;
	for (int i = 0; i < 28; i++) CHECK(!w.update(0.25, true, true, false)); // 7 s
	CHECK(!w.update(0.25, true, true, true)); // first visible frame
	CHECK_EQ(w.elapsed(), 0.0);
	for (int i = 0; i < 31; i++) CHECK(!w.update(0.25, true, true, false));
	CHECK(!w.fired());
	CHECK(w.update(0.25, true, true, false));
	CHECK(w.fired());
}

TEST(video_watchdog_caps_a_long_frame_delta_and_can_rearm) {
	video::AudioOnlyWatchdog w;
	CHECK(!w.update(100.0, true, true, false)); // capped to 0.5 s, not an instant failure
	CHECK_EQ(w.elapsed(), 0.5);
	w.reset();
	CHECK(!w.fired());
	CHECK_EQ(w.elapsed(), 0.0);
	for (int i = 0; i < 15; i++) CHECK(!w.update(0.5, true, true, false));
	CHECK(w.update(0.5, true, true, false)); // exactly 8 s
	CHECK(w.fired());
}
