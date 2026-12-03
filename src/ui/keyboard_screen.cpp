#include "keyboard_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {
using theme::S;

const int COLS = 6;
float margin_x() { return tabs::content_left(); }
float field_top() { return S(196); }
float field_h() { return S(88); }
float keys_top() { return field_top() + field_h() + S(48); }
float key_gap() { return S(6); }
float key_w() { return S(150); }
float key_h() { return S(56); }
float key_pitch_x() { return key_w() + key_gap(); }
float key_pitch_y() { return key_h() + key_gap(); }
} // namespace

TextEntryScreen::TextEntryScreen(Fonts &fonts, Navigator &nav, std::string title, std::string prompt,
		std::string initial, bool password, Done done)
	: fonts_(fonts), nav_(nav), title_(std::move(title)), prompt_(std::move(prompt)), text_(std::move(initial)),
	  password_(password), done_(std::move(done)) {
	build_keys();
}

void TextEntryScreen::build_keys() {
	const std::string chars = "abcdefghijklmnopqrstuvwxyz0123456789./:-_@";
	for (int i = 0; i < (int)chars.size(); i++) {
		const std::string c(1, chars[i]);
		keys_.push_back({ c, c, i % COLS, i / COLS, 1 });
	}
	const int last = (int)chars.size() / COLS;
	keys_.push_back({ "Space", " ", 0, last, 2 });
	keys_.push_back({ "Delete", "", 2, last, 2 });
	keys_.push_back({ "Clear", "", 4, last, 2 });
	keys_.push_back({ "Done", "", 0, last + 1, COLS });
	key_ = (int)keys_.size() - 1; // start on Done: a short address is often typed
}

int TextEntryScreen::key_at(int col, int row) const {
	for (int i = 0; i < (int)keys_.size(); i++) {
		const Key &k = keys_[i];
		if (k.row == row && col >= k.col && col < k.col + k.span) return i;
	}
	return -1;
}

void TextEntryScreen::press(const Key &k) {
	if (k.label == "Done") {
		submit();
	} else if (k.label == "Delete") {
		if (!text_.empty()) text_.pop_back();
	} else if (k.label == "Clear") {
		text_.clear();
	} else if (text_.size() < 200) {
		text_ += k.text;
	}
	cursor_time_ = 0;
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
	if (pressed & platform::BUTTON_BACK) {
		if (!text_.empty()) {
			text_.pop_back();
		} else {
			cancel();
			return;
		}
	}
	const Key &k = keys_[key_];
	if (pressed & platform::BUTTON_LEFT) {
		const int col = k.col - 1;
		if (col >= 0) {
			const int i = key_at(col, k.row);
			if (i >= 0) key_ = i;
		}
	}
	if (pressed & platform::BUTTON_RIGHT) {
		const int col = k.col + k.span;
		if (col < COLS) {
			const int i = key_at(col, k.row);
			if (i >= 0) key_ = i;
		}
	}
	if (pressed & platform::BUTTON_UP) {
		const int i = key_at(k.col, k.row - 1);
		if (i >= 0) key_ = i;
	}
	if (pressed & platform::BUTTON_DOWN) {
		const int i = key_at(k.col, k.row + 1);
		if (i >= 0) key_ = i;
	}
	if (pressed & platform::BUTTON_ACCEPT) press(keys_[key_]);
	for (int i = 0; i < (int)keys_.size(); i++) {
		keys_[i].focus = ui::approach(keys_[i].focus, i == key_ ? 1.0f : 0.0f, dt);
	}
}

void TextEntryScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, 1920, 1080, theme::BASE_100, 0.0f, 0.35f);
	r.text(fonts_.page_header, title_, margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.body, fonts_.body.ellipsize(prompt_, 1400), margin_x(), S(152), theme::BASE_CONTENT_MUTED);

	// The field: the text (or dots), a caret while empty.
	const float w = std::min(1420.0f, (float)(COLS * key_pitch_x()) - key_gap());
	r.rounded_rect(margin_x(), field_top(), w, field_h(), theme::radius_field(), theme::BASE_200);
	const float tx = margin_x() + S(28), ty = field_top() + field_h() / 2 + S(9);
	std::string shown = text_;
	if (password_) {
		shown.clear();
		for (size_t i = 0; i < text_.size(); i++) shown += "\xE2\x80\xA2"; // one dot per character
	}
	if (shown.empty()) {
		if (fmod(cursor_time_, 1.0f) < 0.55f) r.rect(tx, ty - fonts_.card_title.size() * 0.82f, S(3), fonts_.card_title.size() * 1.05f, theme::PRIMARY);
	} else {
		r.text(fonts_.card_title, fonts_.card_title.ellipsize(shown, w - S(56)), tx, ty, theme::BASE_CONTENT);
	}

	for (const Key &k : keys_) {
		const float x = margin_x() + k.col * key_pitch_x();
		const float y = keys_top() + k.row * key_pitch_y();
		const float kw = k.span * key_pitch_x() - key_gap();
		ui::begin_focus(r, x, y, kw, key_h(), theme::radius_field(), k.focus, 1.02f);
		r.rounded_rect(x, y, kw, key_h(), theme::radius_field(),
				k.focus > 0.4f ? mix(theme::BASE_200, theme::PRIMARY, 0.30f) : theme::BASE_200);
		const bool wide = k.span > 1;
		const std::string label = k.span > 1 || k.label.size() > 1 ? k.label : std::string();
		if (!label.empty()) {
			const float lw = fonts_.body.measure(label);
			r.text(fonts_.body, label, x + (kw - lw) / 2, y + key_h() / 2 + S(7), theme::BASE_CONTENT);
		} else {
			const float lw = fonts_.card_title.measure(k.label);
			r.text(fonts_.card_title, k.label, x + (kw - lw) / 2, y + key_h() / 2 + S(9), theme::BASE_CONTENT);
		}
		(void)wide;
		ui::end_focus(r, x, y, kw, key_h(), theme::radius_field(), k.focus);
	}

	const std::vector<ui::Hint> hints = { { "\xC3\x97", "Type" }, { "\xE2\x97\x8B", "Delete" },
		{ "\xE2\x97\x8B", "Cancel (empty)" } };
	ui::hints(r, fonts_.small, hints, margin_x(), 1080 - S(46));
}
