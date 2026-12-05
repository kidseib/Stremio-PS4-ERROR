#pragma once

#include <string>

namespace diagnostics {

// Only fixed event names and numeric data. Never pass request or response text.
// VideoFormat fields: codec id (1 H.264, 2 HEVC, 3 AV1, 4 VP9, 5 other),
// height, backend (0 FFmpeg, 1 AvPlayer).
// VideoNoFrame fields: wait seconds, presented frames, position in tenths.
enum class Event { Board, UserHttp, AddonsHttp, ProfileHttp, StreamHttp, StreamResult, RangeProbe,
	RangeFailure, PlaybackStart, PlaybackState, PlaybackEnd, ImageCache, VideoUpload, VideoFormat, VideoNoFrame, FrameTiming };
void record(Event event, int first = 0, int second = 0, int third = 0);
// One sanitized stream/playback attempt (1.8.2): where it failed, the HTTP
// status and the transport code, attributed to a sanitized source label. The
// label is reduced to letters, digits, space, dot, dash and underscore (max 24)
// so a URL, token or add-on payload can never be written out.
void record_attempt(const std::string &source_label, int stage, int http_status, int transport_code);
std::string snapshot();
void clear();

} // namespace diagnostics
