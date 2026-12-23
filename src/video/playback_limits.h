#pragma once
// The PS4 video path is budgeted for 1080p. Allow the ordinary 1088
// line H.264 coded padding, but not UHD or cropped UHD (which may report
// a surprisingly short height). Zero dimensions are unknown, not proof.
namespace video {
inline bool ps4_dimensions_supported(int width, int height) {
    return width <= 1920 && height <= 1088;
}
// 2.0.10: the dimensions this build's player can show. The PS4 is bounded to
// 1080p; the Windows/desktop FFmpeg build shows 4K, so Play Best must not use
// the console limit there and reject every UHD source as "May Stutter".
inline bool dimensions_supported(int width, int height) {
#if defined(STREMIO_PS4)
    return ps4_dimensions_supported(width, height);
#else
    return width <= 3840 && height <= 2160;
#endif
}
inline int streaming_height(int preferred) {
    return preferred > 0 && preferred <= 480 ? 480 : preferred > 0 && preferred <= 720 ? 720 : 1080;
}
inline int streaming_width(int preferred) {
    return streaming_height(preferred) == 480 ? 854 : streaming_height(preferred) == 720 ? 1280 : 1920;
}
inline int streaming_bitrate(int preferred) {
    return streaming_height(preferred) == 480 ? 2500000 : streaming_height(preferred) == 720 ? 5000000 : 12000000;
}
} // namespace video
