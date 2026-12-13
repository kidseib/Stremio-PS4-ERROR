// Switch video seam for phase 1 of the port: the platform, the screens and the
// data all work, but the decoder is not here yet. Phase 2 replaces this file
// with the FFmpeg player and its hardware (NVDEC) path.
//
// The stub exists so every screen that opens a player fails with one plain
// sentence instead of pretending to play or crashing.

#include "video_player.h"

namespace {

class SwitchNotReadyPlayer : public VideoPlayer {
public:
	void open(const std::string &, const std::vector<std::string> &, double) override {
		error_ = "Video playback is not ready on Switch yet.";
		state_ = FAILED;
	}
	void play() override {}
	void pause() override {}
	void seek(double) override {}
	void update() override {}
	State state() const override { return state_; }
	double position() const override { return 0; }
	double duration() const override { return 0; }
	std::string error() const override { return error_; }
	const Texture &frame() const override { return frame_; }

private:
	State state_ = IDLE;
	std::string error_;
	Texture frame_;
};

} // namespace

std::unique_ptr<VideoPlayer> create_switch_player() {
	return std::unique_ptr<VideoPlayer>(new SwitchNotReadyPlayer());
}
