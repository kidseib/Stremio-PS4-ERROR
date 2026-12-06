// Small decisions shared by the player and its tests.
#pragma once

#include <string>

namespace video {

// A container can carry a video track whose codec this build cannot open. That
// used to leave the audio playing over a black picture; the caller must fail
// the source instead so Play Best can try another copy.
inline bool video_route_missing(bool video_stream_present, bool video_decoder_open) {
        return video_stream_present && !video_decoder_open;
}

// Jellyfin and other servers put the HLS marker in the path, sometimes before a
// query string. Keeping the check here makes the route testable.
inline bool looks_like_hls(const std::string &url) {
        return url.find(".m3u8") != std::string::npos;
}

} // namespace video
