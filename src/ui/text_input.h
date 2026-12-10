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

// The byte starts of the previous and next whole UTF-8 character.
inline size_t text_prev(const std::string &text, size_t pos) {
	if (pos == 0 || text.empty()) return 0;
	if (pos > text.size()) pos = text.size();
	pos--;
	while (pos > 0 && (((unsigned char)text[pos]) & 0xC0) == 0x80) pos--;
	return pos;
}

inline size_t text_next(const std::string &text, size_t pos) {
	if (pos >= text.size()) return text.size();
	const unsigned char c = (unsigned char)text[pos];
	size_t length = 1;
	if ((c >> 5) == 0x6) length = 2;
	else if ((c >> 4) == 0xE) length = 3;
	else if ((c >> 3) == 0x1E) length = 4;
	return pos + length <= text.size() ? pos + length : text.size();
}

inline void text_clear_selection(std::string &text, size_t &caret, size_t &anchor) {
	const size_t start = caret < anchor ? caret : anchor;
	const size_t end = caret < anchor ? anchor : caret;
	if (end > start) text.erase(start, end - start);
	caret = start;
	anchor = start;
}

// Inserts at the caret, replacing the selection. The caret and anchor stay
// after the inserted text so typing continues in the right place.
inline void text_insert(std::string &text, size_t &caret, size_t &anchor, const std::string &typed,
		size_t max_bytes = 200) {
	text_clear_selection(text, caret, anchor);
	if (typed.empty() || text.size() >= max_bytes) return;
	size_t take = typed.size();
	if (take > max_bytes - text.size()) take = max_bytes - text.size();
	while (take > 0 && take < typed.size() && (((unsigned char)typed[take]) & 0xC0) == 0x80) take--;
	if (take == 0) return;
	text.insert(caret, typed, 0, take);
	caret += take;
	anchor = caret;
}

// Backspace: deletes the selection, or the whole character before the caret.
inline void text_backspace_at(std::string &text, size_t &caret, size_t &anchor) {
	if (caret != anchor) {
		text_clear_selection(text, caret, anchor);
		return;
	}
	if (caret == 0 || text.empty()) return;
	const size_t start = text_prev(text, caret);
	text.erase(start, caret - start);
	caret = start;
	anchor = start;
}

} // namespace ui
