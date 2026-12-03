#pragma once

#include <string>

namespace diagnostics {

// Only fixed event names and numeric data. Never pass request or response text.
enum class Event { Board, UserHttp, AddonsHttp, ProfileHttp, StreamHttp, StreamResult, RangeProbe,
	RangeFailure, PlaybackStart, PlaybackState, PlaybackEnd };
void record(Event event, int first = 0, int second = 0, int third = 0);
std::string snapshot();
void clear();

} // namespace diagnostics
