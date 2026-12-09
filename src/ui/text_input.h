// Small UTF-8-safe text editing helpers, shared by the Windows direct-typing
// path and the headless tests. Header-only so a test can exercise the exact
// code the screens run without linking the renderer.
#pragma once

#include <cstddef>
#include <string>

namespace ui {

// Appends typed text without exceeding `max_bytes` or cutting a UTF-8
// sequence in half. SDL_TEXTINPUT already delivers complete characters; the
// boundary matters when a field reaches its length limit.
inline void text_append(std::string &text, const std::string &typed, size_t max_bytes = 200) {
	if (typed.empty() || text.size() >= max_bytes) return;
	size_t take = typed.size();
	if (take > max_bytes - text.size()) take = max_bytes - text.size();
	while (take > 0 && take < typed.size() && (((unsigned char)typed[take]) & 0xC0) == 0x80) take--;
	text.append(typed, 0, take);
}

// Removes the last whole character (not one byte of a multi-byte glyph).
inline void text_backspace(std::string &text) {
	if (text.empty()) return;
	size_t at = text.size() - 1;
	while (at > 0 && (((unsigned char)text[at]) & 0xC0) == 0x80) at--;
	text.erase(at);
}

} // namespace ui
