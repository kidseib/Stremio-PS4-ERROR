// Windows video seam used when PRISM_WINDOWS_FFMPEG is OFF (no FFmpeg).
// The opt-in build replaces it with the shared FFmpeg player; this stub stays
// so a build without FFmpeg fails with a clear message instead of pretending
// to play.

#include "video_player.h"

namespace {

class WindowsNotReadyPlayer : public VideoPlayer {
public:
	void open(const std::string &, const std::vector<std::string> &, double) override {
		error_ = "Video playback is not ready on Windows yet.";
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

std::unique_ptr<VideoPlayer> create_windows_player() {
	return std::unique_ptr<VideoPlayer>(new WindowsNotReadyPlayer());
}
