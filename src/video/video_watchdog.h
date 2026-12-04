// Detects the PS4 black-picture failure mode: the backend is PLAYING and the
// stream reports a video track, but no decoded frame reaches the screen while
// audio (or the clock) advances. This is deliberately a presentation check,
// not a codec check: a decoder can be open and still produce no frames.
#pragma once

#include <algorithm>

namespace video {

class AudioOnlyWatchdog {
public:
	// Long enough for a slow network/decoder start, short enough that the
	// owner does not sit on a black picture until the credits.
	static constexpr double NO_FRAME_SECONDS = 8.0;

	void reset() {
		elapsed_ = 0;
		fired_ = false;
	}

	// Call once per frame. Returns true exactly once when the timeout is
	// crossed. A visible frame, a pause, buffering, or a stream without a
	// video track clears the timer.
	bool update(double dt, bool playing, bool has_video_track, bool frame_present) {
		if (!playing || !has_video_track || frame_present || fired_) {
			elapsed_ = 0;
			return false;
		}
		if (dt > 0) elapsed_ += std::min(dt, 0.5); // a suspended app must not jump the gate
		if (elapsed_ < NO_FRAME_SECONDS) return false;
		fired_ = true;
		return true;
	}

	bool fired() const { return fired_; }
	double elapsed() const { return elapsed_; }

private:
	double elapsed_ = 0;
	bool fired_ = false;
};

} // namespace video
