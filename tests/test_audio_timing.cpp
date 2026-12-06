// The audio master clock must only move backwards on a seek (which resets it
// explicitly), never because a frame had no timestamp or a container restarted
// its timestamps.
#include "../src/video/audio_timing.h"
#include "../src/video/playback_route.h"
#include "test.h"

TEST(audio_clock_advances_by_the_written_samples) {
	const auto a = video::advance_audio_clock(10.0, 480, 48000, 10.0, 0);
	CHECK(a.end > 10.009 && a.end < 10.011);
	CHECK(!a.dropped);
}

TEST(audio_clock_without_a_timestamp_continues_instead_of_jumping_back) {
	// pts < 0 used to produce end = -1 + duration, which pulled the master
	// clock (and therefore position()) back to zero.
	const auto a = video::advance_audio_clock(-1.0, 480, 48000, 42.0, 0);
	CHECK(a.end > 42.009 && a.end < 42.011);
	CHECK(!a.dropped);
}

TEST(audio_clock_ignores_a_timestamp_restart) {
	const auto a = video::advance_audio_clock(0.5, 480, 48000, 120.0, 0);
	CHECK(a.end > 120.009 && a.end < 120.011);
}

TEST(audio_clock_follows_a_forward_gap) {
	// A forward jump is a gap in the delivered media; holding the clock back
	// would queue every picture until media time caught up, so it is followed.
	const auto gap = video::advance_audio_clock(100.0, 480, 48000, 30.0, 0);
	CHECK(gap.end > 100.009 && gap.end < 100.011);
	// A container that starts at an offset is accepted as-is.
	const auto first = video::advance_audio_clock(3600.0, 480, 48000, 0.0, 0);
	CHECK(first.end > 3600.009 && first.end < 3600.011);
}

TEST(audio_clock_accepts_a_small_backward_delay) {
	// Resampler delay can make a timestamp a few milliseconds early; that is
	// not a discontinuity and must not stretch the clock.
	const auto a = video::advance_audio_clock(9.98, 480, 48000, 10.0, 0);
	CHECK(a.end > 9.989 && a.end < 9.991);
}

TEST(audio_frames_before_the_seek_target_are_dropped) {
	const auto before = video::advance_audio_clock(5.0, 480, 48000, 5.0, 30.0);
	CHECK(before.dropped);
	const auto at = video::advance_audio_clock(30.5, 480, 48000, 30.5, 30.0);
	CHECK(!at.dropped);
}

TEST(audio_before_a_seek_target_is_not_clamped_into_the_queue) {
	// The seek lands on a keyframe before the target. This frame must stay
	// dropped: clamping it to the previous clock (the target) would write it,
	// and the 1 s audio queue would then throttle demuxing to real time while
	// the picture is still dropping everything before the target.
	const auto a = video::advance_audio_clock(8.02, 480, 48000, 15.0, 15.0);
	CHECK(a.dropped);
	CHECK(a.end == 15.0);
}

TEST(audio_clock_survives_a_zero_length_frame) {
	const auto a = video::advance_audio_clock(7.0, 0, 48000, 7.0, 0);
	CHECK(a.end == 7.0);
	CHECK(!a.dropped);
}

TEST(video_route_missing_marks_a_video_track_without_a_decoder) {
  CHECK(video::video_route_missing(true, false));
  CHECK(!video::video_route_missing(true, true));
  CHECK(!video::video_route_missing(false, false)); // audio-only is not a black picture
}

TEST(hls_route_is_detected_in_a_path_or_query) {
  CHECK(video::looks_like_hls("https://server/videos/i1/master.m3u8"));
  CHECK(video::looks_like_hls("https://server/videos/i1/master.m3u8?api_key=x"));
  CHECK(!video::looks_like_hls("https://server/Videos/i1/stream?static=true"));
}

TEST(resume_minutes_use_jellyfin_ticks) {
  CHECK_EQ(video::resume_minutes(45600000000LL), 76);
  CHECK_EQ(video::resume_minutes(0), 0);
  CHECK_EQ(video::resume_minutes(-1), 0);
}
