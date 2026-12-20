// Pure decisions shared by Details and its regression tests.
#pragma once

#include <string>

namespace playback_intent {

// Explicit episode (including autoplay) always wins over persisted progress.
inline std::string initial_video(const std::string &requested, const std::string &resume,
		const std::string &type, const std::string &meta_id) {
	if (!requested.empty()) return requested;
	if (!resume.empty()) return resume;
	return type == "series" ? std::string() : meta_id;
}

// Namespaced add-on IDs may contain colons themselves. Only the last two
// components are episode coordinates; reject malformed or overflowing values.
inline int episode_part(const std::string &id, int index) {
	const size_t last = id.rfind(':');
	if (last == std::string::npos || last == 0) return -1;
	const size_t prior = id.rfind(':', last - 1);
	if (prior == std::string::npos) return -1;
	const std::string piece = index == 1 ? id.substr(prior + 1, last - prior - 1) : id.substr(last + 1);
	if (piece.empty() || piece.size() > 8) return -1;
	int result = 0;
	for (char c : piece) {
		if (c < '0' || c > '9') return -1;
		result = result * 10 + c - '0';
	}
	return result;
}

// Play Best waits for every local/server path to settle, because that is where
// the card's own copy comes from. The add-ons are the only path that can stall
// for ever, so an add-on source that has already arrived is enough: the 2.0.6
// shortcut must not wait for a stuck add-on. It must not run before the native
// paths settle either: it once started an add-on stream in place of the card's
// server copy, or did nothing because the server copy was still loading.
inline bool autoplay_ready(bool meta_pending, bool native_pending, bool direct_pending,
		bool episodes_pending, bool streams_done, bool source_arrived, bool no_video) {
	return !meta_pending && !native_pending && !direct_pending && !episodes_pending &&
		(streams_done || source_arrived || no_video);
}

inline bool sources_ready(bool meta_pending, bool native_pending, bool direct_pending,
		bool episodes_pending, bool streams_done, bool no_video) {
	return autoplay_ready(meta_pending, native_pending, direct_pending, episodes_pending,
			streams_done, false, no_video);
}

// streams_list_.selected counts the whole source list: the server copies first,
// then the add-on rows. When the server copies change after the list is drawn
// (a slow lookup answers late, or the list is rebuilt), a highlight the user
// moved must stay on the same source.
inline int row_after_native_change(int old_rows, int new_rows, int selected, bool moved) {
	if (!moved || selected < 0) return selected;
	if (selected >= old_rows) return selected - old_rows + new_rows; // add-on row
	return new_rows > 0 ? (selected < new_rows ? selected : new_rows - 1) : 0; // server row
}
// Drop the previous player's Details page too when it is directly below the
// player, so episode transitions retain one Details page instead of a chain.
inline int autoplay_pop_count(bool has_underlying_details, bool has_parent_below_details) {
	return has_underlying_details && has_parent_below_details ? 2 : 1;
}
} // namespace playback_intent
