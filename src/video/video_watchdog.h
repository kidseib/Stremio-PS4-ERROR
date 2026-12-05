// Detects the PS4 black-picture failure mode: the backend is PLAYING and the
// stream reports a video track, but no decoded frame reaches the screen while
// the clock (normally audio) advances. This is deliberately a presentation
// check, not a codec check: a decoder can be open and still produce no frames.
#pragma once

#include <algorithm>
#include <cstdint>

namespace video {

class AudioOnlyWatchdog {
public:
	// Long enough for a slow network/decoder start, short enough that the
	// owner does not sit on a black picture until the credits. Counting starts
	// only after the clock has advanced by PROGRESS_SECONDS, so a slow first
	// frame is not mistaken for an audio-only stream.
	static constexpr double NO_FRAME_SECONDS = 8.0;
	static constexpr double PROGRESS_SECONDS = 0.5;
	static constexpr double STALLED_CLOCK_SECONDS = 1.0;

	void reset() {
		clear_gate();
		fired_ = false;
	}

	// Call once per displayed frame. `presented_frames` must increase when a
	// new frame reaches the renderer; `position` is the media clock. Returns
	// true exactly once when the timeout is crossed. A new frame, a pause, a
	// seek, a stream without a video track, or a clock that is not advancing
	// clears the gate.
	bool update(double dt, bool playing, bool has_video_track, uint64_t presented_frames, double position) {
		if (!playing || !has_video_track) {
			clear_gate();
			return false;
		}
		if (fired_) return false;
		if (!have_previous_) {
			have_previous_ = true;
			presented_ = presented_frames;
			last_position_ = position;
			reference_position_ = position;
			return false;
		}
		if (presented_frames != presented_) {
			clear_gate();
			have_previous_ = true;
			presented_ = presented_frames;
			last_position_ = position;
			reference_position_ = position;
			return false;
		}
		// A backward jump or a large forward jump is a seek, not a stalled
		// picture: start a fresh window at the new position.
		if (position < last_position_ - 0.5 || position > last_position_ + 2.0) {
			elapsed_ = 0;
			counting_ = false;
			presented_ = presented_frames;
			last_position_ = position;
			reference_position_ = position;
			stalled_clock_ = 0;
			return false;
		}
		if (position > last_position_ + 0.01) {
			stalled_clock_ = 0;
			if (position > reference_position_ + PROGRESS_SECONDS) counting_ = true;
		} else {
			// A real buffering pause must not look like audio-only playback.
			stalled_clock_ += std::max(0.0, std::min(dt, 0.5));
			if (stalled_clock_ > STALLED_CLOCK_SECONDS) {
				elapsed_ = 0;
				counting_ = false;
				reference_position_ = position;
			}
		}
		last_position_ = position;
		if (counting_ && dt > 0) elapsed_ += std::min(dt, 0.5); // a suspended app must not jump the gate
		if (!counting_ || elapsed_ < NO_FRAME_SECONDS) return false;
		fired_ = true;
		return true;
	}

	bool fired() const { return fired_; }
	double elapsed() const { return elapsed_; }

private:
	void clear_gate() {
		elapsed_ = 0;
		have_previous_ = false;
		counting_ = false;
		presented_ = 0;
		last_position_ = 0;
		reference_position_ = 0;
		stalled_clock_ = 0;
	}

	double elapsed_ = 0;
	bool fired_ = false;
	bool have_previous_ = false;
	bool counting_ = false;
	uint64_t presented_ = 0;
	double last_position_ = 0;
	double reference_position_ = 0;
	double stalled_clock_ = 0;
};

} // namespace video
