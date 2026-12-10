// One editable text field for the whole app: a UTF-8 string, a caret, a
// selection anchor, password masking and the PC editing keys. Every place that
// takes typed text uses this, so copy, paste, selection and word motion behave
// the same on the search box, the Jellyfin sign-in fields and the settings.
//
// The model holds no window, font or renderer: the caller supplies a measure
// function for the pixels, and the clipboard text for a paste. That keeps the
// editing rules testable headlessly, and one implementation of the rules.
#pragma once

#include "text_input.h"

#include <cstddef>
#include <functional>
#include <string>

namespace ui {

// A key the platform decoded for a focused field. The characters themselves
// arrive through insert(); these are the editing keys a PC user expects.
enum class TextKey {
	Backspace,
	Delete,
	Left,
	Right,
	WordLeft,
	WordRight,
	Home,
	End,
	SelectAll,
	Copy,
	Cut,
	Paste,
};

// What a key did. `copied` tells the caller to put `clipboard` on the system
// clipboard; `changed` tells it the text must be re-read (a search, a filter).
struct TextResult {
	bool changed = false;
	bool copied = false;
	std::string clipboard;
};

class TextField {
public:
	// Width of a piece of text in pixels; the screen passes its own font, so
	// click positions and the drawn caret agree.
	using Measure = std::function<float(const std::string &)>;

	// A password field shows dots, never copies or cuts, and still accepts a
	// paste (once). `set_masked` only changes what is drawn, for the Show button.
	void set_password(bool on) { password_ = on; masked_ = on; }
	bool password() const { return password_; }
	void set_masked(bool on) { masked_ = on; }
	bool masked() const { return masked_; }
	void set_max_bytes(size_t bytes) { max_ = bytes; }
	size_t max_bytes() const { return max_; }
	void set_measure(Measure measure) { measure_ = std::move(measure); }

	// Replaces the text and puts the caret at its end, as a fresh field does.
	void set_text(const std::string &text);
	const std::string &text() const { return text_; }
	bool empty() const { return text_.empty(); }

	size_t caret() const { return caret_; }
	size_t anchor() const { return anchor_; }
	bool has_selection() const { return caret_ != anchor_; }
	std::string selection() const;

	void set_caret(size_t at);               // caret only, selection cleared
	void move_to(size_t at, bool extend);    // shift extends, else collapses
	void select_all();
	void deselect();

	// Typed or pasted text, at the caret, replacing the selection. Returns true
	// when the text changed. Newlines and tabs become spaces: a field holds one
	// value, and a pasted URL must not gain a line break.
	bool insert(const std::string &typed);

	// Applies one editing key. `shift` extends the selection for the movement
	// keys. `clipboard` is the system clipboard, read by the caller only when
	// the key is Paste.
	TextResult handle(TextKey key, bool shift, const std::string &clipboard = std::string());

	// Mouse: a click at `x` pixels from the start of the text (the caller adds
	// its scroll offset). Returns the byte offset nearest the pointer.
	size_t caret_at(float x) const;
	// The whole word (or URL part) around a byte offset, for a double-click.
	void select_word(size_t at);
	size_t word_left(size_t at) const;
	size_t word_right(size_t at) const;

	// The field as drawn: dots for a password, otherwise the text.
	std::string shown() const;

private:
	bool word_byte(unsigned char c) const;
	void delete_selection();

	std::string text_;
	size_t caret_ = 0;
	size_t anchor_ = 0;
	size_t max_ = 200;
	bool password_ = false;
	bool masked_ = false;
	Measure measure_;
};

} // namespace ui
