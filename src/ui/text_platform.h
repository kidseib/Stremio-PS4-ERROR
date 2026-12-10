// The bridge between a focused UI text field and the Windows keyboard and
// clipboard. One function applies everything the platform queued since the last
// frame, so both the search box and the full-size field screen behave the same
// and a paste lands exactly once.
#pragma once

#if defined(_WIN32)

#include "../platform/platform.h"
#include "text_field.h"

namespace ui {

inline TextKey text_key_of(platform::EditKey key) {
	switch (key) {
		case platform::EditKey::Backspace: return TextKey::Backspace;
		case platform::EditKey::Delete: return TextKey::Delete;
		case platform::EditKey::Left: return TextKey::Left;
		case platform::EditKey::Right: return TextKey::Right;
		case platform::EditKey::WordLeft: return TextKey::WordLeft;
		case platform::EditKey::WordRight: return TextKey::WordRight;
		case platform::EditKey::Home: return TextKey::Home;
		case platform::EditKey::End: return TextKey::End;
		case platform::EditKey::SelectAll: return TextKey::SelectAll;
		case platform::EditKey::Copy: return TextKey::Copy;
		case platform::EditKey::Cut: return TextKey::Cut;
		case platform::EditKey::Paste: return TextKey::Paste;
	}
	return TextKey::Left;
}

// Applies typed characters and every editing key to `field`. Returns true when
// the text changed. Copied and cut text goes to the real system clipboard; a
// paste reads it once, so a held key cannot repeat a value.
inline bool pump_text_input(TextField &field) {
	bool changed = false;
	std::string typed;
	while (platform::take_text_input(typed)) {
		if (field.insert(typed)) changed = true;
	}
	platform::EditKeyEvent key;
	while (platform::take_edit_key(key)) {
		std::string clipboard;
		if (key.key == platform::EditKey::Paste) platform::read_text(clipboard);
		const TextResult result = field.handle(text_key_of(key.key), key.shift, clipboard);
		if (result.copied) platform::copy_text(result.clipboard);
		if (result.changed) changed = true;
	}
	return changed;
}

// True when the system clipboard holds text this field could paste.
inline bool clipboard_has_text() {
	std::string text;
	return platform::read_text(text);
}

} // namespace ui

#endif
