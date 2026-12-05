// Where the audio clock advances to for one decoded audio frame.
//
// The audio clock (the end timestamp of the audio written so far minus what is
// still queued) is the playback master clock. Two decoder realities used to
// move it backwards: a frame with no timestamp, and a container whose
// timestamps restart mid-file. Either makes video wait for a position that has
// already passed, which looks like a frozen picture or a jump to the start.
#pragma once

namespace video {

struct AudioAdvance {
	double end = 0;       // where the audio clock should advance to
	bool dropped = false; // the frame lies entirely before the seek target
};

// `samples` are output samples at `rate`; `previous_end` is the clock before
// this frame; `skip_until` is the seek target (0 during normal playback).
inline AudioAdvance advance_audio_clock(double pts, int samples, int rate, double previous_end, double skip_until) {
	AudioAdvance out;
	const double duration = rate > 0 && samples > 0 ? samples / static_cast<double>(rate) : 0.0;
	if (pts < 0) {
		// No timestamp: continue the clock from where it was rather than from a
		// negative position.
		out.end = previous_end + duration;
	} else {
		out.end = pts + duration;
		// A jump back of more than half a second is a timestamp discontinuity,
		// not a resampler delay. A forward jump of more than ten seconds is a
		// discontinuity too, not a real gap: taking either would let video wait
		// for (or skip to) a position the queued audio never reaches. The
		// previous_end > 0 guard keeps a container that honestly starts at an
		// offset (previous_end is 0 before the first frame) on its own clock.
		if (out.end < previous_end - 0.5 || (previous_end > 0 && out.end > previous_end + 10.0)) {
			out.end = previous_end + duration;
		}
	}
	out.dropped = pts >= 0 && out.end < skip_until;
	return out;
}

} // namespace video
