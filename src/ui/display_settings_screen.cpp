#include "display_settings_screen.h"

#include "../core/profile_controls.h"
#include "../platform/platform.h"
#include "components.h"
#include "tab_bar.h"
#include "screensaver.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {
using theme::S;

const char *labels[] = { "Mode", "Timeout", "Brightness", "Animation speed", "Clock", "While paused" };
const int SCREENSAVER_ROWS = 6;

float row_h() { return S(72); }
float row_gap() { return S(10); }
// The scale block: a label and value line, the track, then its own key hint.
float block_h() { return S(184); }
// The body (the scale block and the screensaver rows) scrolls between the
// header and the footer, so a large scale in a short window moves the rows
// instead of drawing them over the footer.
float body_top() { return S(196); }
float footer_y() { return theme::canvas_h() - S(46); }
float body_bottom() { return footer_y() - S(28); }
float body_view_h() { return std::max(S(80), body_bottom() - body_top()); }
float body_content_h() { return block_h() + S(18) + SCREENSAVER_ROWS * (row_h() + row_gap()) - row_gap(); }
// A fixed 900-unit column is narrowed, never pushed past the right edge, so a
// large interface scale cannot put the value or the track off the window.
float column_w(float x) {
	return std::max(S(240), std::min(S(900), theme::canvas_w() - x - S(52)));
}

// The value is drawn where the number beside the slider lives.
std::string percent_text(int percent) {
	return percent == theme::UI_SCALE_AUTO ? std::string("Auto") : std::to_string(percent) + "%";
}

} // namespace

DisplaySettingsScreen::DisplaySettingsScreen(Fonts &fonts, Navigator &nav)
	: fonts_(fonts), nav_(nav), settings_(screensaver::load()) {
	focus_.assign(ROWS, 0.0f);
}

std::string DisplaySettingsScreen::value(int row) const {
	switch (row) {
		case SCALE: return scale_text();
		case MODE: return screensaver::mode_name(settings_.mode);
		case TIMEOUT: return std::to_string(settings_.timeout_minutes) + " minutes";
		case BRIGHTNESS: return std::to_string(settings_.brightness) + "%";
		case SPEED: return settings_.speed <= 0 ? "Slow" : settings_.speed >= 2 ? "Fast" : "Normal";
		case CLOCK: return settings_.clock ? "On" : "Off";
		case ON_PAUSE: return settings_.on_pause ? "On" : "Off";
	}
	return std::string();
}

std::string DisplaySettingsScreen::scale_text() const {
	return percent_text(theme::ui_scale_chosen());
}

// Saves the choice in this profile, with the profile's other settings. The
// live size is already applied; a write failure only costs the restart value.
void DisplaySettingsScreen::save_scale() {
	profile_controls::Settings settings = profile_controls::current();
	settings.ui_scale = theme::ui_scale_chosen();
	if (!profile_controls::save(settings)) status_ = "Could not save the interface scale for this profile.";
	else if (theme::ui_scale_chosen() == theme::UI_SCALE_AUTO) status_ = "Interface scale: Auto (fits the window)";
	else status_ = "Interface scale: " + std::to_string(theme::ui_scale_chosen()) + "%";
}

void DisplaySettingsScreen::apply_scale(int percent, bool persist) {
	const int before = theme::ui_scale_chosen();
	theme::set_ui_scale(percent);
	if (theme::ui_scale_chosen() == before) return;
	// One call rebuilds every font at the new pixel size, so text is drawn at
	// the new size (crisp) instead of being stretched from the old atlas.
	fonts_.resize();
	if (persist) {
		save_pending_ = false;
		save_scale();
	} else {
		// While the pointer is dragging, the profile write waits for mouse_up:
		// one save per drag instead of one per 5% step.
		save_pending_ = true;
		status_ = theme::ui_scale_chosen() == theme::UI_SCALE_AUTO
				? std::string("Interface scale: Auto (fits the window)")
				: "Interface scale: " + std::to_string(theme::ui_scale_chosen()) + "%";
	}
}

void DisplaySettingsScreen::step_scale(int steps) {
	const int position = theme::ui_scale_position(theme::ui_scale_chosen());
	const int next = std::clamp(position + steps, 0, theme::UI_SCALE_POSITIONS - 1);
	apply_scale(theme::ui_scale_at_position(next));
}

int DisplaySettingsScreen::percent_at(float x) const {
	const float width = dragging_ ? drag_w_ : track_w_;
	const float left = dragging_ ? drag_x_ : track_x_;
	const float fraction = std::clamp((x - left) / std::max(1.0f, width), 0.0f, 1.0f);
	const int steps = theme::UI_SCALE_POSITIONS - 2; // 75..200, without the Auto position
	const int index = 1 + (int)std::lround(fraction * steps);
	return theme::ui_scale_at_position(index);
}

void DisplaySettingsScreen::change(int direction) {
	switch (selected_) {
		case SCALE: step_scale(direction > 0 ? 1 : -1); return;
		case MODE: {
			const int next = ((int)settings_.mode + direction + screensaver::mode_count()) % screensaver::mode_count();
			settings_.mode = (screensaver::Mode)next;
			break;
		}
		case TIMEOUT: {
			const int options[] = { 5, 10, 15, 30 };
			int index = 0;
			for (int i = 0; i < 4; i++) {
				if (options[i] == settings_.timeout_minutes) index = i;
			}
			index = (index + (direction > 0 ? 1 : 3)) % 4;
			settings_.timeout_minutes = options[index];
			break;
		}
		case BRIGHTNESS:
			settings_.brightness = std::clamp(settings_.brightness + direction * 5, 10, 60);
			break;
		case SPEED:
			settings_.speed = std::clamp(settings_.speed + (direction > 0 ? 1 : -1), 0, 2);
			break;
		case CLOCK: settings_.clock = !settings_.clock; break;
		case ON_PAUSE: settings_.on_pause = !settings_.on_pause; break;
	}
	screensaver::save(settings_);
	status_ = std::string(labels[selected_ - 1]) + ": " + value(selected_);
}

#if !defined(STREMIO_PS4)
void DisplaySettingsScreen::mouse_hover(int target) {
	if (target >= 0 && target < ROWS) selected_ = target;
}

bool DisplaySettingsScreen::mouse_click(int target) {
	if (target == TARGET_AUTO) {
		const int before = theme::ui_scale_chosen();
		apply_scale(before == theme::UI_SCALE_AUTO ? 100 : theme::UI_SCALE_AUTO);
		selected_ = SCALE;
		return false;
	}
	if (target < 0 || target >= ROWS) return false;
	selected_ = target;
	if (target == SCALE) return false; // the click already set the value
	return true; // Select changes the value
}

void DisplaySettingsScreen::mouse_down(int target, float x, float y) {
	(void)y;
	// Only the slider drags. A press on a row is a click, so moving the pointer
	// afterwards must not change the interface scale.
	if (target != SCALE) return;
	selected_ = SCALE;
	// Freeze the track for the drag: the layout grows as the value changes, and
	// a moving track under a held pointer would make the value run away.
	dragging_ = true;
	drag_x_ = track_x_;
	drag_w_ = track_w_;
	apply_scale(percent_at(x), false);
}

void DisplaySettingsScreen::mouse_drag(int target, float x, float y) {
	(void)target;
	(void)y;
	if (dragging_) apply_scale(percent_at(x), false);
}

void DisplaySettingsScreen::mouse_up(int target, float x, float y) {
	(void)target;
	(void)x;
	(void)y;
	if (dragging_) {
		if (save_pending_) {
			save_pending_ = false;
			save_scale();
		} else {
			status_ = "Interface scale: " + scale_text();
		}
	}
	dragging_ = false;
}

void DisplaySettingsScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	// 2.0.1: the wheel moves the view, not the selected row, and the view then
	// stays where the wheel put it for a moment instead of easing back.
	scroll_ -= delta * S(70);
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, body_content_h() - body_view_h()));
	wheel_hold_ = 1.5f;
}
#endif

void DisplaySettingsScreen::update(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
	if (pressed & platform::BUTTON_DOWN) selected_ = std::min((int)ROWS - 1, selected_ + 1);
	// The d-pad, the left stick and the keyboard arrows all arrive as LEFT and
	// RIGHT, so one handler serves the PC and the console.
	if (pressed & platform::BUTTON_LEFT) change(-1);
	if (pressed & platform::BUTTON_RIGHT) change(1);
	if (pressed & platform::BUTTON_ACCEPT) {
		if (selected_ == SCALE) {
			// Cross on the slider returns to Auto in one press.
			apply_scale(theme::ui_scale_chosen() == theme::UI_SCALE_AUTO ? 100 : theme::UI_SCALE_AUTO);
		} else {
			change(1);
		}
	}
	if (pressed & platform::BUTTON_TRIANGLE) {
		// Preview the chosen mode over this screen; the saver returns here.
		screensaver::save(settings_);
		screensaver::request_preview();
		nav_.pop();
		return;
	}
	for (int i = 0; i < (int)focus_.size(); i++) focus_[i] = ui::approach(focus_[i], i == selected_ ? 1.0f : 0.0f, dt);
	// Keep the focused row in the body: the block for the slider, the row for
	// everything else. Nothing is ever drawn past the footer.
	const float step = row_h() + row_gap();
	const float start = selected_ == SCALE ? 0.0f : block_h() + S(18) + (selected_ - 1) * step;
	const float size = selected_ == SCALE ? block_h() : row_h();
	// The wheel owns the view for a moment; otherwise the view follows the row
	// the keys or the pointer selected, as before.
	if (wheel_hold_ > 0) wheel_hold_ -= (float)dt;
	else scroll_ = ui::follow(scroll_, start, size, body_view_h(), dt);
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, body_content_h() - body_view_h()));
}

void DisplaySettingsScreen::draw(Renderer &r) {
	r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
#if defined(STREMIO_PS4)
	const float x = S(96);
#else
	const float x = std::max(S(96), tabs::rail_width() + S(20));
#endif
	const float w = column_w(x);

	// --- Interface scale -----------------------------------------------------
	{
		const float y = body_top() - scroll_;
		const float f = focus_[SCALE];
		const float R = theme::radius_field();
		ui::begin_focus(r, x, y, w, block_h(), R, f, 1.0f);
		r.rounded_rect(x, y, w, block_h(), R, mix(theme::BASE_200, theme::BASE_300, f * 0.8f));
		r.text(fonts_.card_title, "Interface scale", x + S(28), y + S(44), theme::BASE_CONTENT);
		const std::string shown = scale_text();
		r.text(fonts_.body, shown, x + w - S(28) - fonts_.body.measure(shown), y + S(44),
				theme::PRIMARY.with_alpha(0.72f + 0.28f * f));

		// The Auto position sits at the left end of the track, as a chip.
		const std::string auto_label = "Auto";
		const float chip_w = fonts_.small.measure(auto_label) + S(40), chip_h = S(40);
		const float chip_x = x + S(28), chip_y = y + S(72) - chip_h / 2;
		const bool auto_on = theme::ui_scale_chosen() == theme::UI_SCALE_AUTO;
		r.rounded_rect(chip_x, chip_y, chip_w, chip_h, theme::radius_selector(),
				auto_on ? theme::PRIMARY : mix(theme::BASE_200, theme::BASE_300, 0.6f + 0.4f * f));
		r.text(fonts_.small, auto_label, chip_x + (chip_w - fonts_.small.measure(auto_label)) / 2,
				chip_y + chip_h / 2 + fonts_.small.size() * 0.36f,
				auto_on ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);

		track_x_ = chip_x + chip_w + S(20);
		track_w_ = std::max(S(120), x + w - S(28) - track_x_);
		track_y_ = y + S(72);
		const float th = S(8);
		r.rounded_rect(track_x_, track_y_ - th / 2, track_w_, th, th / 2, theme::BASE_300);
		// Ticks at every step make the 5% steps visible without a grid.
		const int steps = theme::UI_SCALE_POSITIONS - 2;
		for (int i = 0; i <= steps; i++) {
			const float tx = track_x_ + track_w_ * (float)i / (float)steps;
			r.rect(tx - S(0.5f), track_y_ - S(14), S(1), S(6), theme::BASE_CONTENT_MUTED.with_alpha(0.35f));
		}
		const int chosen = theme::ui_scale_chosen();
		if (chosen != theme::UI_SCALE_AUTO) {
			// 2.0.10: the handle sits on the step its value selects. Position 1 is
			// 75% (the left end of the track) and the last position is 200% (the
			// right end); the old / (count - 1) divided by one step too many, so a
			// click on the handle selected a value up to 5% away from the one drawn.
			const float fraction = (float)(theme::ui_scale_position(chosen) - 1) /
					(float)(theme::UI_SCALE_POSITIONS - 2);
			const float hx = track_x_ + track_w_ * fraction;
			r.rounded_rect(track_x_, track_y_ - th / 2, std::max(th, hx - track_x_), th, th / 2, theme::PRIMARY);
			r.rounded_rect(hx - S(11), track_y_ - S(11), S(22), S(22), S(11), theme::PRIMARY);
			r.rounded_rect(hx - S(6), track_y_ - S(6), S(12), S(12), S(6), theme::HIGHLIGHT);
		}
		r.text(fonts_.small, "75%", track_x_, track_y_ + S(34), theme::BASE_CONTENT_MUTED);
		r.text(fonts_.small, "200%", track_x_ + track_w_ - fonts_.small.measure("200%"), track_y_ + S(34),
				theme::BASE_CONTENT_MUTED);
		// The key hint belongs with the slider, not only in the footer.
		ui::hints(r, fonts_.small, { { ui::Prompt::LeftRight, "Change" }, { ui::Prompt::Accept, "Auto" } },
				x + S(28), y + block_h() - S(22));
		ui::end_focus(r, x, y, w, block_h(), R, f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(SCALE, track_x_, y + S(72) - S(30), track_w_, S(60));
		ui::mouse_target(TARGET_AUTO, chip_x, chip_y, chip_w, chip_h);
#endif
	}

	// --- Screensaver rows ----------------------------------------------------
	const float top = body_top() - scroll_ + block_h() + S(18);
	const float step = row_h() + row_gap();
	for (int i = 0; i < SCREENSAVER_ROWS; i++) {
		const int row = i + 1;
		const float y = top + i * step;
		// Only what the body can show is drawn and clickable.
		if (y + row_h() < body_top() || y > body_bottom()) continue;
		const float f = focus_[row];
		ui::begin_focus(r, x, y, w, row_h(), theme::radius_field(), f, 1.0f);
		r.rounded_rect(x, y, w, row_h(), theme::radius_field(),
				mix(theme::BASE_200, theme::BASE_300, f * 0.8f));
		r.text(fonts_.body, labels[i], x + S(28), y + row_h() / 2 + S(9), theme::BASE_CONTENT);
		const std::string v = value(row);
		r.text(fonts_.body, v, x + w - S(28) - fonts_.body.measure(v), y + row_h() / 2 + S(9),
				theme::PRIMARY.with_alpha(0.72f + 0.28f * f));
		ui::end_focus(r, x, y, w, row_h(), theme::radius_field(), f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(row, x, y, w, row_h());
#endif
	}

	// Opaque bands over the scrolled body: nothing shows above the header or
	// under the footer, whatever the scale.
	r.rect(0, 0, theme::canvas_w(), body_top(), theme::BASE_100);
	r.rect(0, body_bottom(), theme::canvas_w(), theme::canvas_h() - body_bottom(), theme::BASE_100);
	r.text(fonts_.page_header, "Display & Screensaver", x, S(112), theme::BASE_CONTENT);
	r.text(fonts_.body, "Prism's screensaver never interrupts playback, stays silent, and uses only cached posters.",
			x, S(158), theme::BASE_CONTENT_MUTED);
	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, std::max(S(200), w)), x, footer_y() - S(26),
				theme::BASE_CONTENT_MUTED);
	}
	ui::hints(r, fonts_.small,
			{ { ui::Prompt::Accept, selected_ == SCALE ? "Auto" : "Change" }, { ui::Prompt::Triangle, "Preview" },
				{ ui::Prompt::Back, "Back" } }, x, footer_y());
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(x);
#endif
}
