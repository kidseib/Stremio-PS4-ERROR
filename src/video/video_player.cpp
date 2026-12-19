// Picks the video backend. FFmpeg plays everything (MKV, HEVC...) in
// software; on PS4, Settings can switch to the hardware decoder (MP4/H.264).
#include "video_player.h"

#include "../platform/platform.h"

#if defined(_WIN32)
std::unique_ptr<VideoPlayer> create_windows_player();
#endif
std::unique_ptr<VideoPlayer> create_ffmpeg_player();
#if defined(STREMIO_PS4)
std::unique_ptr<VideoPlayer> create_avplayer_player();
#endif
#if defined(PRISM_SWITCH)
std::unique_ptr<VideoPlayer> create_switch_player();
#endif

namespace {
const char *PLAYER_CFG = "player.cfg";
}

bool VideoPlayer::hardware_selected() {
	std::string cfg;
	return platform::read_file(platform::data_dir() + PLAYER_CFG, cfg) && cfg.find("backend=avplayer") != std::string::npos;
}

void VideoPlayer::select_hardware(bool hardware) {
	const std::string path = platform::data_dir() + PLAYER_CFG;
	if (hardware) {
		platform::write_file(path, "backend=avplayer\n");
	} else {
		platform::remove_file(path);
	}
}

std::unique_ptr<VideoPlayer> VideoPlayer::create() {
#if defined(_WIN32) && !defined(PRISM_WINDOWS_FFMPEG)
	platform::log("player: Windows backend not ready (build with -DPRISM_WINDOWS_FFMPEG=ON for FFmpeg)");
	return create_windows_player();
#elif defined(STREMIO_PS4)
	if (hardware_selected()) {
		platform::log("player: AvPlayer backend");
		return create_avplayer_player();
	}
	platform::log("player: FFmpeg backend");
	return create_ffmpeg_player();
#elif defined(PRISM_SWITCH)
	// Phase 1 of the Switch port: no decoder yet (see video_player_switch.cpp).
	platform::log("player: Switch backend not ready (phase 2)");
	return create_switch_player();
#else
	platform::log("player: FFmpeg backend");
	return create_ffmpeg_player();
#endif
}
