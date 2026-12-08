#pragma once

#include <string>

namespace diagnostics {

// Only fixed event names and numeric data. Never pass request or response text.
// VideoFormat fields: codec id (1 H.264, 2 HEVC, 3 AV1, 4 VP9, 5 other),
// height, backend (0 FFmpeg, 1 AvPlayer).
// VideoNoFrame fields: wait seconds, presented frames, position in tenths.
// NativeRoute fields: original source width, height, route (1 direct, 2 remux, 3 transcode).
// ProviderAttempt fields: provider kind, route, backend.
enum class Event { Board, UserHttp, AddonsHttp, ProfileHttp, StreamHttp, StreamResult, RangeProbe,
	RangeFailure, PlaybackStart, PlaybackState, PlaybackEnd, ImageCache, VideoUpload, VideoFormat, VideoNoFrame, FrameTiming, NativeRoute, ProviderAttempt };
void record(Event event, int first = 0, int second = 0, int third = 0);
// Only fixed category names. User-configured server names and add-on labels
// can contain secrets even if punctuation is removed; never export them.
enum class SourceKind { ADDON, JELLYFIN, EMBY, PLEX, OTHER };
void record_attempt(SourceKind source, int stage, int http_status, int transport_code);
std::string snapshot();
void clear();

} // namespace diagnostics
