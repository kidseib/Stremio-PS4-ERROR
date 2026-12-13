#include "keyboard_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "tab_bar.h"
#include "text_platform.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {
using theme::S;

const int COLS = 10;
const size_t MAX_TEXT = 200;
// Hit id of the value field itself (above every key and every menu id).
#if !defined(PRISM_CONSOLE)
const int MOUSE_FIELD_ID = 951000;
#endif

float margin_x() { return tabs::content_left(); }
float grid_w() { return std::max(S(760), tabs::content_right() - margin_x()); }
float key_gap() { return S(7); }
float key_w() { return (grid_w() - key_gap() * (COLS - 1)) / COLS; }
float field_top() { return S(196); }
float field_h() { return S(86); }
float field_pad() { return S(26); }
float keys_top() { return field_top() + field_h() + S(44); }
float hints_y() { return theme::canvas_h() - S(46); }
// Six rows (five character rows plus the controls) must fit above the hints at
// every UI scale, including 130%.
float key_h() {
	const float bottom = hints_y() - S(38);
	const float per = (bottom - keys_top() - key_gap() * 5) / 6.0f;
	return std::max(S(38), std::min(S(58), per));
}
float key_pitch_x() { return key_w() + key_gap(); }
float key_pitch_y() { return key_h() + key_gap(); }

} // namespace

TextEntryScreen::TextEntryScreen(Fonts &fonts, Navigator &nav, std::string title, std::string prompt,
		std::string initial, bool password, Done done, bool submit_on_back)
	: fonts_(fonts), nav_(nav), title_(std::move(title)), prompt_(std::move(prompt)),
	  done_(std::move(done)), submit_on_back_(submit_on_back) {
	field_.set_measure([this](const std::string &text) { return fonts_.card_title.measure(text); });
	field_.set_max_bytes(MAX_TEXT);
	field_.set_password(password);
	field_.set_text(initial); // typing continues after any text the caller supplied
	build_keys();
}

#if !defined(PRISM_CONSOLE)
void TextEntryScreen::mouse_hover(int target) {
	if (menu_.is_open()) {
		menu_hover_ = ui::TextMenu::owns(target) ? (int)ui::TextMenu::action_of(target) : -1;
		if (target >= 0 && !ui::TextMenu::owns(target) && target != MOUSE_FIELD_ID) menu_.close();
	}
	if (dragging_text_) return; // keep selecting while the pointer leaves the field
	if (target >= 0 && target < (int)keys_.size()) key_ = target;
}

bool TextEntryScreen::mouse_click(int target) {
	if (ui::TextMenu::owns(target)) {
		apply_menu((int)ui::TextMenu::action_of(target));
		return false;
	}
	if (target == MOUSE_FIELD_ID) return false; // a click in the field only places the caret
	if (target < 0 || target >= (int)keys_.size()) return false;
	key_ = target;
	return true; // Select presses this key
}

void TextEntryScreen::mouse_down(int target, float x, float y) {
	(void)y;
	if (!ui::TextMenu::owns(target)) menu_.close();
	if (target != MOUSE_FIELD_ID) return;
	dragging_text_ = true;
	const size_t at = field_.caret_at(x - (margin_x() + field_pad()) + field_scroll_);
	if (ui::mouse_clicks() >= 2) field_.select_word(at);
	else if (ui::mouse_shift()) field_.move_to(at, true);
	else field_.move_to(at, false);
	cursor_time_ = 0;
}

void TextEntryScreen::mouse_drag(int target, float x, float y) {
	(void)target;
	(void)y;
	if (!dragging_text_) return;
	field_.move_to(field_.caret_at(x - (margin_x() + field_pad()) + field_scroll_), true);
	cursor_time_ = 0;
}

void TextEntryScreen::mouse_up(int, float, float) { dragging_text_ = false; }

void TextEntryScreen::mouse_right_click(int target, float x, float y) {
	if (target != MOUSE_FIELD_ID) {
		menu_.close();
		return;
	}
	menu_hover_ = -1;
	// The system clipboard exists on Windows only; elsewhere Paste is not
	// offered, so the menu never promises something it cannot do.
	bool clipboard = false;
#if defined(_WIN32)
	clipboard = ui::clipboard_has_text();
#endif
	menu_.open(x, y, field_.has_selection(), field_.password(), clipboard);
}

void TextEntryScreen::apply_menu(int action) {
	menu_.close();
	ui::TextResult result;
	switch ((ui::TextMenu::Action)action) {
		case ui::TextMenu::ACT_CUT: result = field_.handle(ui::TextKey::Cut, false); break;
		case ui::TextMenu::ACT_COPY: result = field_.handle(ui::TextKey::Copy, false); break;
		case ui::TextMenu::ACT_PASTE: {
			std::string clip;
#if defined(_WIN32)
			platform::read_text(clip);
#endif
			result = field_.handle(ui::TextKey::Paste, false, clip);
			break;
		}
		case ui::TextMenu::ACT_SELECT_ALL: field_.select_all(); break;
		default: return;
	}
	if (result.copied) platform::copy_text(result.clipboard);
	cursor_time_ = 0;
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
	if (field_.password()) {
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
	field_.insert(value);
	cursor_time_ = 0;
}

void TextEntryScreen::backspace() {
	field_.handle(ui::TextKey::Backspace, false); // an empty field does nothing
	cursor_time_ = 0;
}

void TextEntryScreen::move_caret(int delta) {
	field_.handle(delta < 0 ? ui::TextKey::Left : ui::TextKey::Right, false);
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
			field_.set_text(std::string());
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
			field_.set_masked(!reveal_);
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
	if (done_) done_(false, field_.text());
}

void TextEntryScreen::submit() {
	nav_.pop();
	const std::string text = field_.text();
	// The callback may push the next entry screen, so run it after this one is
	// removed from the stack.
	if (done_) done_(true, text);
}

void TextEntryScreen::update(double dt, uint32_t pressed) {
	cursor_time_ += (float)dt;
#if !defined(PRISM_CONSOLE)
	if (menu_.is_open()) {
		// The menu owns the keys while it is open, as on a PC.
		if (pressed & platform::BUTTON_BACK) {
			menu_.close(); // Escape closes the menu, not the field
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			menu_.move(-1);
			return;
		}
		if (pressed & platform::BUTTON_DOWN) {
			menu_.move(1);
			return;
		}
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_OPTIONS)) {
			apply_menu((int)menu_.action());
			return;
		}
	}
#endif
	// The main loop enabled text mode from wants_text_input() before this.
#if defined(_WIN32)
	// Typed characters, Backspace, Delete, Home/End, word motion, Select all,
	// copy, cut and paste all arrive through the field's own queue.
	ui::pump_text_input(field_);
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

void TextEntryScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100, 0.0f, 0.35f);
	r.text(fonts_.page_header, title_, margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.body, fonts_.body.ellipsize(prompt_, grid_w()), margin_x(), S(152), theme::BASE_CONTENT_MUTED);

	// The value field. One widget for the whole app: click to place the caret,
	// drag or Shift+arrows to select, Ctrl+V to paste, right-click for the menu.
	ui::TextFieldPaint paint;
	paint.focused = true;
	paint.time = cursor_time_;
	paint.placeholder = "Type here, or paste with Ctrl+V";
	ui::text_field(r, fonts_.card_title, field_, field_scroll_, margin_x(), field_top(), grid_w(), field_h(),
			field_pad(), paint);
#if !defined(PRISM_CONSOLE)
	ui::mouse_target_text(MOUSE_FIELD_ID, margin_x(), field_top(), grid_w(), field_h());
#endif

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
#if !defined(PRISM_CONSOLE)
		ui::mouse_target((int)(&k - keys_.data()), kx, ky, kw, key_h());
#endif
	}

	std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Type" },
		{ ui::Prompt::Back, submit_on_back_ ? "Done" : "Delete" }, { ui::Prompt::Triangle, "Space" } };
	if (mode_ == 0) hints.push_back({ ui::Prompt::Square, "Shift" });
	hints.push_back({ ui::Prompt::Shoulders, "Move" });
	hints.push_back({ ui::Prompt::Options, "Done" });
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y());
#if defined(_WIN32)
	// A PC user needs the clipboard shortcuts stated once, here.
	r.text(fonts_.small, "Ctrl+V pastes \xE2\x80\xA2 Ctrl+A selects all \xE2\x80\xA2 Ctrl+C copies \xE2\x80\xA2 Ctrl+X cuts", margin_x(),
			hints_y() + S(26), theme::BASE_CONTENT_MUTED);
#endif
#if !defined(PRISM_CONSOLE)
	ui::mouse_back_edge(margin_x());
	menu_.draw(r, fonts_.body, menu_hover_);
#endif
}
