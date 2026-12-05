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
	// Frames from a keyframe before the seek target are not a timestamp
	// discontinuity: drop them before the clamp below can push them forward
	// into the queue, where they would throttle the decoder to real time while
	// the picture is still waiting for the target.
	if (pts >= 0 && pts + duration <= skip_until) {
		out.end = previous_end;
		out.dropped = true;
		return out;
	}
	if (pts < 0) {
		// No timestamp: continue the clock from where it was rather than from a
		// negative position.
		out.end = previous_end + duration;
	} else {
		out.end = pts + duration;
		// A jump back of more than half a second is a timestamp discontinuity,
		// not a resampler delay: keep the clock moving forward. A forward jump is
		// followed: it is a gap in the delivered media (a splice or dropped
		// packets), and holding the clock back without rebasing the video
		// timeline would leave every picture queued until media time caught up.
		if (out.end < previous_end - 0.5) out.end = previous_end + duration;
	}
			out.dropped = false;
		return out;
}

} // namespace video
