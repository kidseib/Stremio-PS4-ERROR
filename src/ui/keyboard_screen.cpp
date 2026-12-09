#include "keyboard_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {
using theme::S;

const int COLS = 10;
const size_t MAX_TEXT = 200;
const char *ELLIPSIS = "\xE2\x80\xA6";

float margin_x() { return tabs::content_left(); }
float grid_w() { return std::max(S(760), tabs::content_right() - margin_x()); }
float key_gap() { return S(7); }
float key_w() { return (grid_w() - key_gap() * (COLS - 1)) / COLS; }
float field_top() { return S(196); }
float field_h() { return S(86); }
float field_pad() { return S(26); }
float keys_top() { return field_top() + field_h() + S(44); }
float hints_y() { return 1080 - S(46); }
// Six rows (five character rows plus the controls) must fit above the hints at
// every UI scale, including 130%.
float key_h() {
	const float bottom = hints_y() - S(38);
	const float per = (bottom - keys_top() - key_gap() * 5) / 6.0f;
	return std::max(S(38), std::min(S(58), per));
}
float key_pitch_x() { return key_w() + key_gap(); }
float key_pitch_y() { return key_h() + key_gap(); }

// A UTF-8 character's byte length, so measuring and slicing never cuts a
// multi-byte glyph in half (the password dots are three bytes each).
size_t utf8_length(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x6) return 2;
	if ((c >> 4) == 0xE) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}

// Steps over whole characters, never inside a multi-byte sequence.
size_t utf8_prev(const std::string &text, size_t pos) {
	if (pos == 0) return 0;
	pos--;
	while (pos > 0 && (((unsigned char)text[pos]) & 0xC0) == 0x80) pos--;
	return pos;
}

size_t utf8_next(const std::string &text, size_t pos) {
	if (pos >= text.size()) return text.size();
	return std::min(text.size(), pos + utf8_length((unsigned char)text[pos]));
}

void split_utf8(const std::string &text, std::vector<std::string> &out) {
	out.clear();
	for (size_t i = 0; i < text.size();) {
		const size_t length = std::min(utf8_length((unsigned char)text[i]), text.size() - i);
		out.push_back(text.substr(i, length));
		i += length;
	}
}

float glyph_width(Font &font, const std::string &one) { return font.measure(one); }
} // namespace

TextEntryScreen::TextEntryScreen(Fonts &fonts, Navigator &nav, std::string title, std::string prompt,
		std::string initial, bool password, Done done, bool submit_on_back)
	: fonts_(fonts), nav_(nav), title_(std::move(title)), prompt_(std::move(prompt)), text_(std::move(initial)),
	  password_(password), done_(std::move(done)), submit_on_back_(submit_on_back) {
	build_keys();
	caret_ = text_.size(); // typing continues after any text the caller supplied
}

#if !defined(STREMIO_PS4)
void TextEntryScreen::mouse_hover(int target) {
	if (target >= 0 && target < (int)keys_.size()) key_ = target;
}

bool TextEntryScreen::mouse_click(int target) {
	if (target < 0 || target >= (int)keys_.size()) return false;
	key_ = target;
	return true; // Select presses this key
}
#endif

// Builds the grid for the current mode and shift state. The focused key is
// kept by row/column when the layout allows it, so toggling shift or revealing
// a password does not move the selection.
void TextEntryScreen::build_keys() {
	int keep_row = -1, keep_col = -1;
	Action keep_action = Action::Insert;
	if (!keys_.empty() && key_ >= 0 && key_ < (int)keys_.size()) {
		keep_row = keys_[key_].row;
		keep_col = keys_[key_].col;
		keep_action = keys_[key_].action;
	}

	keys_.clear();
	auto row = [this](int r, int start_col, const char *chars) {
		int col = start_col;
		for (const char *c = chars; *c; ++c, ++col) {
			// Shift really types capitals: the key's label and the character it
			// inserts both change, so the layout is a real upper-case QWERTY.
			char shown = *c;
			if (shift_ && shown >= 'a' && shown <= 'z') shown = (char)(shown - 'a' + 'A');
			keys_.push_back({ std::string(1, shown), std::string(1, shown), col, r, 1, Action::Insert, 0.0f });
		}
	};

	if (mode_ == 0) {
		row(0, 0, "1234567890");
		row(1, 0, "qwertyuiop");
		row(2, 0, "asdfghjkl'");
		keys_.push_back({ shift_ ? "SHIFT" : "Shift", std::string(), 0, 3, 1, Action::Shift, 0.0f });
		row(3, 1, "zxcvbnm,.");
		row(4, 0, ":/-_@.");
		keys_.push_back({ "Space", " ", 6, 4, 4, Action::Space, 0.0f });
	} else {
		row(0, 0, "!@#$%^&*()");
		row(1, 0, "-_=+[]{};:");
		row(2, 0, "'\",./\\|<>?");
		row(3, 0, "~`-_=+;:'\"");
		keys_.push_back({ "Space", " ", 0, 4, COLS, Action::Space, 0.0f });
	}

	// The controls: two units each for the things used most, with a reveal key
	// only when there is a password to reveal.
	keys_.push_back({ "Delete", std::string(), 0, 5, 2, Action::Backspace, 0.0f });
	if (password_) {
		keys_.push_back({ "Clear", std::string(), 2, 5, 1, Action::Clear, 0.0f });
		keys_.push_back({ reveal_ ? "Hide" : "Show", std::string(), 3, 5, 1, Action::Reveal, 0.0f });
		keys_.push_back({ mode_ == 0 ? "Symbols" : "ABC", std::string(), 4, 5, 2, Action::Mode, 0.0f });
	} else {
		keys_.push_back({ "Clear", std::string(), 2, 5, 2, Action::Clear, 0.0f });
		keys_.push_back({ mode_ == 0 ? "Symbols" : "ABC", std::string(), 4, 5, 2, Action::Mode, 0.0f });
	}
	keys_.push_back({ "Done", std::string(), 6, 5, 2, Action::Done, 0.0f });
	keys_.push_back({ "Cancel", std::string(), 8, 5, 2, Action::Cancel, 0.0f });

	int start = -1;
	for (int i = 0; i < (int)keys_.size(); i++) {
		if (keys_[i].action != Action::Insert || keys_[i].text.size() != 1) continue;
		if (start < 0) start = i;
		if (keys_[i].label == "q" || keys_[i].label == "Q") { // letters start here
			start = i;
			break;
		}
	}
	key_ = start < 0 ? 0 : start;
	for (int i = 0; i < (int)keys_.size(); i++) {
		if (keys_[i].row == keep_row && keys_[i].col == keep_col && keys_[i].action == keep_action) {
			key_ = i;
			break;
		}
	}
}

int TextEntryScreen::key_at(int col, int row) const {
	for (int i = 0; i < (int)keys_.size(); i++) {
		const Key &k = keys_[i];
		if (k.row == row && col >= k.col && col < k.col + k.span) return i;
	}
	return -1;
}

// D-pad movement: left/right stay in the row, up/down choose the key in the
// next row whose centre is nearest, so off-centre rows (a shift key, a wide
// space bar) never trap the focus or skip a column.
void TextEntryScreen::move_focus(int dx, int dy) {
	if (keys_.empty()) return;
	const Key &k = keys_[key_];
	if (dx != 0) {
		const int target = dx < 0 ? k.col - 1 : k.col + k.span;
		if (target < 0 || target >= COLS) return;
		const int found = key_at(target, k.row);
		if (found >= 0) key_ = found;
		return;
	}
	if (dy == 0) return;
	const int row = k.row + dy;
	const float centre = k.col + k.span * 0.5f;
	int best = -1;
	float best_distance = 1e9f;
	for (int i = 0; i < (int)keys_.size(); i++) {
		const Key &candidate = keys_[i];
		if (candidate.row != row) continue;
		const float distance = std::fabs(candidate.col + candidate.span * 0.5f - centre);
		if (distance < best_distance - 0.001f ||
				(std::fabs(distance - best_distance) <= 0.001f && best >= 0 && candidate.col < keys_[best].col)) {
			best = i;
			best_distance = distance;
		}
	}
	if (best >= 0) key_ = best;
}

void TextEntryScreen::insert_text(const std::string &value) {
	if (value.empty() || text_.size() + value.size() > MAX_TEXT) return;
	text_.insert(std::min(caret_, text_.size()), value);
	caret_ = std::min(text_.size(), caret_ + value.size());
	cursor_time_ = 0;
}

void TextEntryScreen::backspace() {
	if (caret_ == 0 || text_.empty()) return; // Circle never leaves the screen
	const size_t start = utf8_prev(text_, caret_);
	text_.erase(start, caret_ - start);
	caret_ = start;
	cursor_time_ = 0;
}

void TextEntryScreen::move_caret(int delta) {
	if (delta < 0) caret_ = utf8_prev(text_, caret_);
	else if (delta > 0) caret_ = utf8_next(text_, caret_);
	cursor_time_ = 0;
}

void TextEntryScreen::set_mode(int mode) {
	mode_ = mode;
	build_keys();
}

void TextEntryScreen::press(const Key &key) {
	switch (key.action) {
		case Action::Insert:
			insert_text(key.text);
			break;
		case Action::Space:
			insert_text(" ");
			break;
		case Action::Backspace:
			backspace();
			break;
		case Action::Clear:
			text_.clear();
			caret_ = 0;
			cursor_time_ = 0;
			break;
		case Action::Shift:
			shift_ = !shift_;
			build_keys();
			break;
		case Action::Mode:
			set_mode(mode_ == 0 ? 1 : 0);
			break;
		case Action::Reveal:
			reveal_ = !reveal_;
			build_keys();
			break;
		case Action::Done:
			submit();
			break;
		case Action::Cancel:
			cancel();
			break;
	}
}

void TextEntryScreen::cancel() {
	nav_.pop();
	if (done_) done_(false, text_);
}

void TextEntryScreen::submit() {
	nav_.pop();
	const std::string text = text_;
	// The callback may push the next entry screen, so run it after this one is
	// removed from the stack.
	if (done_) done_(true, text);
}

void TextEntryScreen::update(double dt, uint32_t pressed) {
	cursor_time_ += (float)dt;
	// The main loop enabled text mode from wants_text_input() before this.
	std::string typed;
	while (platform::take_text_input(typed)) insert_text(typed);
#if defined(_WIN32)
	// Physical Backspace comes through its own queue, so it edits here instead
	// of also becoming the Circle/Back action.
	while (platform::take_text_backspace()) backspace();
#endif

	// Circle is backspace, always. An empty field does nothing; leaving is the
	// explicit Cancel key, so Back can never discard typed text by accident.
	if (pressed & platform::BUTTON_BACK) {
		if (submit_on_back_) { submit(); return; }
		backspace();
	}
	if (pressed & platform::BUTTON_L1) move_caret(-1);
	if (pressed & platform::BUTTON_R1) move_caret(1);
	if (pressed & platform::BUTTON_TRIANGLE) insert_text(" ");
	if ((pressed & platform::BUTTON_SQUARE) && mode_ == 0) {
		shift_ = !shift_;
		build_keys();
	}
	if (pressed & platform::BUTTON_OPTIONS) {
		submit();
		return;
	}
	if (pressed & platform::BUTTON_LEFT) move_focus(-1, 0);
	if (pressed & platform::BUTTON_RIGHT) move_focus(1, 0);
	if (pressed & platform::BUTTON_UP) move_focus(0, -1);
	if (pressed & platform::BUTTON_DOWN) move_focus(0, 1);
	if (pressed & platform::BUTTON_ACCEPT) {
		const Action action = keys_[key_].action;
		press(keys_[key_]);
		if (action == Action::Done || action == Action::Cancel) return;
	}
	for (int i = 0; i < (int)keys_.size(); i++) {
		keys_[i].focus = ui::approach(keys_[i].focus, i == key_ ? 1.0f : 0.0f, dt);
	}
}

std::string TextEntryScreen::shown_text() const {
	if (!password_ || reveal_) return text_;
	std::string dots;
	for (size_t i = 0; i < text_.size(); i++) dots += "\xE2\x80\xA2"; // one dot per character
	return dots;
}

// The part of the field that fits, with the caret kept visible: when the text
// is longer than the field, the shown slice starts late enough that the caret
// is on screen.
// `start` is a character index (UTF-8 aware), not a byte offset.
std::string TextEntryScreen::visible_text(size_t &start) {
	std::string full = shown_text();
	std::vector<std::string> chars;
	split_utf8(full, chars);
	// The caret is a byte offset into text_; count the characters before it.
	std::vector<std::string> typed;
	split_utf8(text_.substr(0, std::min(caret_, text_.size())), typed);
	const size_t caret_char = typed.size();
	const float room = grid_w() - field_pad() * 2;
	const float ellipsis_w = fonts_.card_title.measure(ELLIPSIS);
	start = 0;
	if (caret_char > 0) {
		float width = 0;
		for (size_t i = 0; i < caret_char && i < chars.size(); i++) width += glyph_width(fonts_.card_title, chars[i]);
		while (start < caret_char && width > room - (start > 0 ? ellipsis_w : 0.0f)) {
			width -= glyph_width(fonts_.card_title, chars[start]);
			start++;
		}
	}
	float used = start > 0 ? ellipsis_w : 0.0f;
	size_t end = start;
	while (end < chars.size()) {
		const float w = glyph_width(fonts_.card_title, chars[end]);
		if (used + w > room) break;
		used += w;
		end++;
	}
	std::string shown;
	for (size_t i = start; i < end; i++) shown += chars[i];
	return shown;
}

std::string TextEntryScreen::caret_prefix(size_t start) {
	std::vector<std::string> chars;
	split_utf8(shown_text(), chars);
	std::vector<std::string> typed;
	split_utf8(text_.substr(0, std::min(caret_, text_.size())), typed);
	std::string prefix;
	for (size_t i = start; i < typed.size() && i < chars.size(); i++) prefix += chars[i];
	return prefix;
}

void TextEntryScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, 1920, 1080, theme::BASE_100, 0.0f, 0.35f);
	r.text(fonts_.page_header, title_, margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.body, fonts_.body.ellipsize(prompt_, grid_w()), margin_x(), S(152), theme::BASE_CONTENT_MUTED);

	// The field: the text (or dots), with the caret drawn where the next
	// character will go.
	const float fx = margin_x(), fy = field_top(), fw = grid_w(), fh = field_h();
	r.rounded_rect(fx, fy, fw, fh, theme::radius_field(), theme::BASE_200);
	size_t start = 0;
	const std::string visible = visible_text(start);
	const float baseline = fy + fh / 2 + S(9);
	const float tx = fx + field_pad();
	float x = tx;
	if (start > 0) x += r.text(fonts_.card_title, ELLIPSIS, x, baseline, theme::BASE_CONTENT_MUTED);
	if (!visible.empty()) r.text(fonts_.card_title, visible, x, baseline, theme::BASE_CONTENT);
	const std::string prefix = caret_prefix(start);
	float caret_x = tx + (start > 0 ? fonts_.card_title.measure(ELLIPSIS) : 0.0f);
	if (!prefix.empty()) caret_x += fonts_.card_title.measure(prefix);
	if (fmod(cursor_time_, 1.0f) < 0.55f) {
		const float caret_h = fonts_.card_title.size() * 1.05f;
		r.rect(caret_x, baseline - fonts_.card_title.size() * 0.82f, S(3), caret_h, theme::PRIMARY);
	}

	for (const Key &k : keys_) {
		const float kx = margin_x() + k.col * key_pitch_x();
		const float ky = keys_top() + k.row * key_pitch_y();
		const float kw = k.span * key_pitch_x() - key_gap();
		const bool active = (k.action == Action::Shift && shift_) || (k.action == Action::Reveal && reveal_);
		ui::begin_focus(r, kx, ky, kw, key_h(), theme::radius_field(), k.focus, 1.02f);
		Color fill = k.focus > 0.4f ? mix(theme::BASE_200, theme::PRIMARY, 0.30f) : theme::BASE_200;
		if (active) fill = mix(fill, theme::PRIMARY, 0.26f);
		r.rounded_rect(kx, ky, kw, key_h(), theme::radius_field(), fill);

		Font &font = k.label.size() == 1 ? fonts_.card_title : fonts_.body;
		const std::string label = font.ellipsize(k.label, kw - S(16));
		const float lw = font.measure(label);
		const float base = ky + key_h() / 2 + (k.label.size() == 1 ? S(9) : S(7));
		r.text(font, label, kx + (kw - lw) / 2, base, active ? theme::PRIMARY : theme::BASE_CONTENT);
		ui::end_focus(r, kx, ky, kw, key_h(), theme::radius_field(), k.focus);
#if !defined(STREMIO_PS4)
		ui::mouse_target((int)(&k - keys_.data()), kx, ky, kw, key_h());
#endif
	}

	std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Type" },
		{ ui::Prompt::Back, submit_on_back_ ? "Done" : "Delete" }, { ui::Prompt::Triangle, "Space" } };
	if (mode_ == 0) hints.push_back({ ui::Prompt::Square, "Shift" });
	hints.push_back({ ui::Prompt::Shoulders, "Move" });
	hints.push_back({ ui::Prompt::Options, "Done" });
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y());
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
}
