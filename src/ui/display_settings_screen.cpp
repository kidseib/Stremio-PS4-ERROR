#include "display_settings_screen.h"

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

float row_h() { return S(72); }
float row_gap() { return S(10); }
float list_top() { return S(190); }

} // namespace

DisplaySettingsScreen::DisplaySettingsScreen(Fonts &fonts, Navigator &nav)
	: fonts_(fonts), nav_(nav), settings_(screensaver::load()) {
	focus_.assign(ROWS, 0.0f);
}

std::string DisplaySettingsScreen::value(int row) const {
	switch (row) {
		case MODE: return screensaver::mode_name(settings_.mode);
		case TIMEOUT: return std::to_string(settings_.timeout_minutes) + " minutes";
		case BRIGHTNESS: return std::to_string(settings_.brightness) + "%";
		case SPEED: return settings_.speed <= 0 ? "Slow" : settings_.speed >= 2 ? "Fast" : "Normal";
		case CLOCK: return settings_.clock ? "On" : "Off";
		case ON_PAUSE: return settings_.on_pause ? "On" : "Off";
	}
	return std::string();
}

void DisplaySettingsScreen::change(int direction) {
	switch (selected_) {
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
	status_ = std::string(labels[selected_]) + ": " + value(selected_);
}

#if !defined(STREMIO_PS4)
void DisplaySettingsScreen::mouse_hover(int target) {
	if (target >= 0 && target < ROWS) selected_ = target;
}

bool DisplaySettingsScreen::mouse_click(int target) {
	if (target < 0 || target >= ROWS) return false;
	selected_ = target;
	return true; // Select changes the value
}

void DisplaySettingsScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, (int)ROWS - 1);
}
#endif

void DisplaySettingsScreen::update(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
	if (pressed & platform::BUTTON_DOWN) selected_ = std::min((int)ROWS - 1, selected_ + 1);
	if (pressed & platform::BUTTON_LEFT) change(-1);
	if (pressed & platform::BUTTON_RIGHT) change(1);
	if (pressed & platform::BUTTON_ACCEPT) change(1);
	if (pressed & platform::BUTTON_TRIANGLE) {
		// Preview the chosen mode over this screen; the saver returns here.
		screensaver::save(settings_);
		screensaver::request_preview();
		nav_.pop();
		return;
	}
	for (int i = 0; i < (int)focus_.size(); i++) focus_[i] = ui::approach(focus_[i], i == selected_ ? 1.0f : 0.0f, dt);
}

void DisplaySettingsScreen::draw(Renderer &r) {
	r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
#if defined(STREMIO_PS4)
	const float x = S(96), w = S(900);
#else
	const float x = std::max(S(96), tabs::rail_width() + S(20)), w = S(900);
#endif
	r.text(fonts_.page_header, "Display & Screensaver", x, S(112), theme::BASE_CONTENT);
	r.text(fonts_.body, "Prism's screensaver never interrupts playback, stays silent, and uses only cached posters.",
			x, S(158), theme::BASE_CONTENT_MUTED);
	for (int i = 0; i < (int)ROWS; i++) {
		const float y = list_top() + i * (row_h() + row_gap());
		const float f = focus_[i];
		ui::begin_focus(r, x, y, w, row_h(), theme::radius_field(), f, 1.0f);
		r.rounded_rect(x, y, w, row_h(), theme::radius_field(),
				mix(theme::BASE_200, theme::BASE_300, f * 0.8f));
		r.text(fonts_.body, labels[i], x + S(28), y + row_h() / 2 + S(9), theme::BASE_CONTENT);
		const std::string v = value(i);
		r.text(fonts_.body, v, x + w - S(28) - fonts_.body.measure(v), y + row_h() / 2 + S(9),
				theme::PRIMARY.with_alpha(0.72f + 0.28f * f));
		ui::end_focus(r, x, y, w, row_h(), theme::radius_field(), f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(i, x, y, w, row_h());
#endif
	}

	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, S(760)), x, S(880), theme::BASE_CONTENT_MUTED);
	}
	ui::hints(r, fonts_.small,
			{ { ui::Prompt::Accept, "Change" }, { ui::Prompt::Triangle, "Preview" },
				{ ui::Prompt::Back, "Back" } }, x, S(1036));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(x);
#endif
}
