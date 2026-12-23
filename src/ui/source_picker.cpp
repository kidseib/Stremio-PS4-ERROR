#include "source_picker.h"

#include "../platform/platform.h"
#include "components.h"
#include "tab_bar.h"
#include "provider_play.h"
#include "theme.h"

#include <algorithm>
#include <cstdio>

namespace {

using theme::S;

float margin_x() { return tabs::content_left(); }
float item_w() { return S(980); }
float item_h() { return S(78); }
float item_gap() { return S(12); }
float items_top() { return S(232); }

std::string type_label(const CardSource &source) {
	if (source.provider_id.empty()) return "Stremio \xC2\xB7 your library";
	return source.type == "episode" ? "Episode" : "Movie or show";
}

// The resume marker belongs to this exact source: merging titles must not make
// one server's position look like another's.
std::string resume_label(const CardSource &source) {
	if (source.resume_ticks <= 0) return "";
	const int64_t seconds = source.resume_ticks / 10000000;
	const int64_t h = seconds / 3600, m = seconds / 60 % 60;
	char text[48];
	if (h > 0) snprintf(text, sizeof text, "Resume %lld:%02lld:%02lld", (long long)h, (long long)m, (long long)(seconds % 60));
	else snprintf(text, sizeof text, "Resume %lld:%02lld", (long long)m, (long long)(seconds % 60));
	return text;
}

} // namespace

SourcePickerScreen::SourcePickerScreen(Fonts &fonts, Navigator &nav, std::string title, Card card,
		std::vector<CardSource> sources, std::function<void(const CardSource &)> chosen)
	: fonts_(fonts), nav_(nav), title_(std::move(title)), card_(std::move(card)), sources_(std::move(sources)),
	  chosen_(std::move(chosen)) {
	focus_.assign(sources_.size(), 0.0f);
}

#if !defined(STREMIO_PS4)
void SourcePickerScreen::mouse_hover(int target) {
	if (target >= 0 && target < (int)sources_.size()) selected_ = target;
}

bool SourcePickerScreen::mouse_click(int target) {
	if (target < 0 || target >= (int)sources_.size() || playing_) return false;
	selected_ = target;
	return true; // Select plays this source
}

void SourcePickerScreen::mouse_wheel(float delta) {
	if (delta == 0 || sources_.empty()) return;
	selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, (int)sources_.size() - 1);
}
#endif

void SourcePickerScreen::update(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (sources_.empty()) return;
	if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
	if (pressed & platform::BUTTON_DOWN) selected_ = std::min((int)sources_.size() - 1, selected_ + 1);
	if (pressed & platform::BUTTON_ACCEPT) {
		if (playing_) return; // a request is already out
		playing_ = true;
		const CardSource source = sources_[selected_];
		// An explicit choice is the owner's decision: remember it before playing.
		if (chosen_ && !source.provider_id.empty()) chosen_(source);
		status_.clear();
		provider_play::open(fonts_, nav_, card_, source, [this](const std::string &error) {
			playing_ = false;
			status_ = error;
			status_error_ = true;
		}, alive_);
	}
	for (size_t i = 0; i < focus_.size(); i++) {
		focus_[i] = ui::approach(focus_[i], i == (size_t)selected_ ? 1.0f : 0.0f, dt);
	}
}

void SourcePickerScreen::draw(Renderer &r) {
	r.text(fonts_.page_header, "Play from", margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.body, fonts_.body.ellipsize(title_, S(1100)), margin_x(), S(150), theme::BASE_CONTENT_MUTED);
	r.text(fonts_.small, "These sources have the same title. Progress is saved to the one you choose.",
			margin_x(), S(186), theme::BASE_CONTENT_MUTED);

	const float pitch = item_h() + item_gap();
	for (int i = 0; i < (int)sources_.size(); i++) {
		const CardSource &source = sources_[i];
		const float y = items_top() + i * pitch;
		ui::begin_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i], 1.02f, theme::PRIMARY);
		r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), theme::BASE_200);
		r.text(fonts_.card_title, source.label, margin_x() + S(26), y + item_h() / 2 + S(8), theme::BASE_CONTENT);
		std::string right = type_label(source);
		const std::string resume = resume_label(source);
		if (!resume.empty()) right += "  \xC2\xB7  " + resume;
		r.text(fonts_.small, right, margin_x() + item_w() - S(26) - fonts_.small.measure(right),
				y + item_h() / 2 + S(8), theme::BASE_CONTENT_MUTED);
		ui::end_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i]);
#if !defined(STREMIO_PS4)
		ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
	}

	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, item_w()), margin_x(), items_top() + sources_.size() * pitch + S(16),
				status_error_ ? theme::ERROR : theme::ACCENT);
	}
	ui::hints(r, fonts_.small, { { ui::Prompt::Accept, "Play" }, { ui::Prompt::Back, "Back" } },
			margin_x(), theme::canvas_h() - S(46));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
}
