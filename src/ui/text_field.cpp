#include "text_field.h"

#include <algorithm>

namespace ui {

namespace {

// One dot per character, so a masked field hides even the length hints a
// proportional font would give away.
const char *DOT = "\xE2\x80\xA2";

bool control(unsigned char c) { return c < 0x20 || c == 0x7F; }

// Replaces line breaks and tabs with one space and drops other control bytes,
// so a pasted block of text becomes one field value.
std::string one_line(const std::string &text) {
	std::string out;
	out.reserve(text.size());
	bool last_space = false;
	for (unsigned char c : text) {
		if (c == '\r' || c == '\n' || c == '\t') {
			if (!last_space) out.push_back(' ');
			last_space = true;
			continue;
		}
		if (control(c)) continue;
		out.push_back((char)c);
		last_space = c == ' ';
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	return out;
}

} // namespace

void TextField::set_text(const std::string &text) {
	text_ = text;
	if (text_.size() > max_) {
		while (text_.size() > max_) text_backspace(text_);
	}
	caret_ = anchor_ = text_.size();
}

std::string TextField::selection() const {
	const size_t start = std::min(caret_, anchor_), end = std::max(caret_, anchor_);
	return text_.substr(start, end - start);
}

void TextField::set_caret(size_t at) {
	caret_ = std::min(at, text_.size());
	anchor_ = caret_;
}

void TextField::move_to(size_t at, bool extend) {
	caret_ = std::min(at, text_.size());
	if (!extend) anchor_ = caret_;
}

void TextField::select_all() {
	anchor_ = 0;
	caret_ = text_.size();
}

void TextField::deselect() { anchor_ = caret_; }

void TextField::delete_selection() {
	text_clear_selection(text_, caret_, anchor_);
}

bool TextField::insert(const std::string &typed) {
	if (typed.empty()) return false;
	const std::string clean = one_line(typed);
	if (clean.empty()) {
		// A paste of only line breaks still replaces a selection, as Windows does.
		if (has_selection()) {
			delete_selection();
			return true;
		}
		return false;
	}
	// A value that does not fit whole is refused, not cut: a half-pasted server
	// address would fail sign-in for no visible reason.
	const size_t selected = has_selection() ? std::max(caret_, anchor_) - std::min(caret_, anchor_) : 0;
	const size_t room = max_ > text_.size() - selected ? max_ - (text_.size() - selected) : 0;
	if (clean.size() > room) return false;
	const std::string before = text_;
	text_insert(text_, caret_, anchor_, clean, max_);
	return text_ != before;
}

bool TextField::word_byte(unsigned char c) const {
	// Letters, digits, underscore and any non-ASCII byte (a UTF-8 letter) hold a
	// word together; punctuation is a boundary, so Ctrl+Left steps out of one
	// part of a URL at a time.
	return c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

size_t TextField::word_left(size_t at) const {
	at = std::min(at, text_.size());
	if (at == 0) return 0;
	at = text_prev(text_, at);
	while (at > 0 && !word_byte((unsigned char)text_[at])) at = text_prev(text_, at);
	while (at > 0) {
		const size_t prev = text_prev(text_, at);
		if (!word_byte((unsigned char)text_[prev])) break;
		at = prev;
	}
	return at;
}

size_t TextField::word_right(size_t at) const {
	at = std::min(at, text_.size());
	while (at < text_.size() && !word_byte((unsigned char)text_[at])) at = text_next(text_, at);
	while (at < text_.size() && word_byte((unsigned char)text_[at])) at = text_next(text_, at);
	return at;
}

void TextField::select_word(size_t at) {
	at = std::min(at, text_.size());
	if (text_.empty()) {
		anchor_ = caret_ = 0;
		return;
	}
	size_t start = at;
	// A double-click on the space between words takes the word after it.
	if (start < text_.size() && !word_byte((unsigned char)text_[start])) {
		const size_t after = word_right(start);
		if (after > start) {
			caret_ = after;
			anchor_ = start;
			return;
		}
	}
	while (start > 0) {
		const size_t prev = text_prev(text_, start);
		if (!word_byte((unsigned char)text_[prev])) break;
		start = prev;
	}
	anchor_ = start;
	caret_ = word_right(start);
	if (caret_ == anchor_ && at > 0) { // clicked past the last word
		anchor_ = word_left(at);
		caret_ = at;
	}
}

size_t TextField::caret_at(float x) const {
	if (text_.empty() || !measure_) return text_.size();
	float left = 0;
	size_t pos = 0;
	while (pos < text_.size()) {
		const size_t next = text_next(text_, pos);
		const float right = measure_(text_.substr(0, next));
		if (x < (left + right) * 0.5f) return pos;
		if (x <= right) return next;
		left = right;
		pos = next;
	}
	return text_.size();
}

std::string TextField::shown() const {
	if (!masked_) return text_;
	// One dot per character, so a non-ASCII password does not look longer.
	std::string dots;
	for (size_t at = 0; at < text_.size(); at = text_next(text_, at)) dots += DOT;
	return dots;
}

TextResult TextField::handle(TextKey key, bool shift, const std::string &clipboard) {
	TextResult result;
	switch (key) {
		case TextKey::Backspace:
			if (has_selection()) {
				delete_selection();
				result.changed = true;
				break;
			}
			if (caret_ > 0) {
				text_backspace_at(text_, caret_, anchor_);
				result.changed = true;
			}
			break;
		case TextKey::Delete:
			if (has_selection()) {
				delete_selection();
				result.changed = true;
				break;
			}
			if (caret_ < text_.size()) {
				const size_t next = text_next(text_, caret_);
				text_.erase(caret_, next - caret_);
				anchor_ = caret_;
				result.changed = true;
			}
			break;
		case TextKey::Left:
			if (has_selection() && !shift) move_to(std::min(caret_, anchor_), false);
			else move_to(text_prev(text_, caret_), shift);
			break;
		case TextKey::Right:
			if (has_selection() && !shift) move_to(std::max(caret_, anchor_), false);
			else move_to(text_next(text_, caret_), shift);
			break;
		case TextKey::WordLeft:
			move_to(word_left(has_selection() && !shift ? std::min(caret_, anchor_) : caret_), shift);
			break;
		case TextKey::WordRight:
			move_to(word_right(has_selection() && !shift ? std::max(caret_, anchor_) : caret_), shift);
			break;
		case TextKey::Home:
			move_to(0, shift);
			break;
		case TextKey::End:
			move_to(text_.size(), shift);
			break;
		case TextKey::SelectAll:
			select_all();
			break;
		case TextKey::Copy:
			// A password never leaves the field, masked or not.
			if (has_selection() && !password_) {
				result.copied = true;
				result.clipboard = selection();
			}
			break;
		case TextKey::Cut:
			if (has_selection() && !password_) {
				result.copied = true;
				result.clipboard = selection();
				delete_selection();
				result.changed = true;
			}
			break;
		case TextKey::Paste:
			result.changed = insert(clipboard);
			break;
	}
	return result;
}

} // namespace ui
