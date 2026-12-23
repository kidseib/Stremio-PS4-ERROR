#include "youtube_screen.h"

#include "../platform/platform.h"

#include "keyboard_screen.h"
#include "player_screen.h"
#include "theme.h"

#include <algorithm>

namespace {
using theme::S;

float margin_x() { return tabs::content_left(); }
float view_w() { return tabs::content_right() - margin_x(); }
float row_h() { return S(84); }
float row_gap() { return S(10); }
float list_top() { return S(214); }
int mouse_row_base() { return 2200; }
int mouse_search_row() { return 2201; }

// The referer and agent YouTube's media routes expect. They travel as request
// headers on the video request, never in the URL.
std::vector<std::string> playback_headers(const std::string &agent) {
	return { agent.empty() ? std::string("User-Agent: Mozilla/5.0") : "User-Agent: " + agent,
		"Referer: https://www.youtube.com/", "Origin: https://www.youtube.com" };
}
} // namespace

YouTubeScreen::YouTubeScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {}

void YouTubeScreen::set_status(const std::string &text, bool error) {
	status_ = text;
	status_is_error_ = error;
}

void YouTubeScreen::ask_query() {
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "YouTube search",
			"Type a video or channel title", query_, false,
			[this](bool accepted, const std::string &text) {
				if (!accepted) return;
				query_ = text;
				run_search();
			}));
}

void YouTubeScreen::run_search() {
	if (query_.empty()) {
		set_status("Type a title to search YouTube.");
		return;
	}
	const int gen = ++gen_;
	loading_ = true;
	videos_.clear();
	selected_ = 0;
	set_status("Searching YouTube\xE2\x80\xA6");
	std::weak_ptr<int> alive = alive_;
	youtube::search(query_, 20,
			[this, alive, gen](bool ok, std::vector<youtube::Video> &found, const std::string &error) {
				if (alive.expired() || gen != gen_) return; // a newer search owns the list
				loading_ = false;
				if (!ok) {
					set_status(error.empty() ? "YouTube did not answer" : error, true);
					return;
				}
				videos_ = found;
				selected_ = found.empty() ? 0 : 1;
				set_status(found.empty() ? "No YouTube matches." : std::string());
			});
}

void YouTubeScreen::play(int index) {
	if (index < 0 || index >= (int)videos_.size() || loading_) return;
	const youtube::Video video = videos_[index];
	loading_ = true;
	const int gen = ++gen_;
	set_status("Finding a playable copy\xE2\x80\xA6");
	std::weak_ptr<int> alive = alive_;
	youtube::resolve(video.id, 1080,
			[this, alive, gen, video](bool ok, youtube::Stream &stream, const std::string &error) {
				if (alive.expired() || gen != gen_) return;
				loading_ = false;
				if (!ok) {
					set_status(error.empty() ? "YouTube offered no playable copy." : error, true);
					return;
				}
				if (stream.needs_two_inputs()) {
					// This player opens one input; separate video and audio
					// tracks would need a mux step the Windows build does not
					// have yet. Say so instead of playing a silent picture.
					set_status("YouTube offered only separate video and audio tracks for this video. "
									   "Try another result.",
							true);
					return;
				}
				const std::string url = !stream.url.empty() ? stream.url : stream.hls;
				if (url.empty()) {
					set_status("YouTube offered no playable copy.", true);
					return;
				}
				set_status(std::string());
				PlayerScreen::Args args;
				args.stream.source = StreamItem::YOUTUBE;
				args.stream.url = url;
				args.stream.request_headers = playback_headers(stream.user_agent);
				args.stream.addon_name = "YouTube";
				args.stream.name = video.title;
				args.title = video.title;
				args.subtitle = stream.hls.empty() ? "YouTube" : "YouTube \xC2\xB7 HLS";
				args.type = "movie";
				nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
			});
}

void YouTubeScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	const int rows = (int)videos_.size() + 1; // the search row is always there
	if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
	if (pressed & platform::BUTTON_DOWN) selected_ = std::min(rows - 1, selected_ + 1);
	if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_TRIANGLE)) {
		if (selected_ == 0) ask_query();
		else play(selected_ - 1);
	}
}

#if !defined(STREMIO_PS4)
void YouTubeScreen::mouse_hover(int target) {
	if (target == mouse_search_row()) {
		selected_ = 0;
		hover_ = -1;
		return;
	}
	if (target >= mouse_row_base() && target < mouse_row_base() + (int)videos_.size()) {
		selected_ = target - mouse_row_base() + 1;
		hover_ = selected_;
	}
}

bool YouTubeScreen::mouse_click(int target) {
	if (target == mouse_search_row()) {
		ask_query();
		return false;
	}
	if (target >= mouse_row_base() && target < mouse_row_base() + (int)videos_.size()) {
		play(target - mouse_row_base());
		return false;
	}
	return false;
}

void YouTubeScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	const int rows = (int)videos_.size() + 1;
	selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, rows - 1);
}
#endif

void YouTubeScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100, 0.0f, 0.42f);
	r.text(fonts_.page_header, "YouTube", margin_x(), S(82), theme::BASE_CONTENT);
	const std::string line = query_.empty() ? "Search public videos and play them. No account is needed."
											: "Results for \"" + query_ + "\"";
	r.text(fonts_.small, fonts_.small.ellipsize(line, view_w()), margin_x(), S(122), theme::BASE_CONTENT_MUTED);
	if (!status_.empty()) {
		r.text(fonts_.body, fonts_.body.ellipsize(status_, view_w()), margin_x(), S(170),
				status_is_error_ ? theme::ERROR : theme::PRIMARY);
	}

	const int rows = (int)videos_.size() + 1;
	const float top = list_top();
	const int visible = std::max(1, (int)((tabs::content_bottom() - S(60) - top) / (row_h() + row_gap())));
	const int first = std::clamp(selected_ - visible + 1, 0, std::max(0, rows - visible));
	for (int i = first; i < rows && i < first + visible; i++) {
		const float y = top + (i - first) * (row_h() + row_gap());
		const bool focused = i == selected_;
		if (focused) ui::begin_focus(r, margin_x(), y, view_w(), row_h(), theme::radius_field(), 1.0f, 1.0f);
		r.rounded_rect(margin_x(), y, view_w(), row_h(), theme::radius_field(),
				focused ? theme::BASE_200.with_alpha(0.96f) : theme::BASE_200);
		if (i == 0) {
			r.text(fonts_.card_title, query_.empty() ? "Search YouTube\xE2\x80\xA6" : "Search again\xE2\x80\xA6",
					margin_x() + S(26), y + row_h() / 2 + S(9), theme::PRIMARY);
		} else {
			const youtube::Video &video = videos_[(size_t)i - 1];
			const float detail_w = video.duration.empty() ? 0.0f : fonts_.small.measure(video.duration) + S(24);
			r.text(fonts_.body, fonts_.body.ellipsize(video.title, view_w() - S(60) - detail_w),
					margin_x() + S(26), y + S(38), theme::BASE_CONTENT);
			std::string second = video.channel;
			if (!video.description.empty()) second += (second.empty() ? "" : "  \xC2\xB7  ") + video.description;
			if (!second.empty()) {
				r.text(fonts_.small, fonts_.small.ellipsize(second, view_w() - S(60) - detail_w),
						margin_x() + S(26), y + S(66), theme::BASE_CONTENT_MUTED);
			}
			if (!video.duration.empty()) {
				r.text(fonts_.small, video.duration, margin_x() + view_w() - S(26) - fonts_.small.measure(video.duration),
						y + row_h() / 2 + S(8), theme::BASE_CONTENT_MUTED);
			}
		}
		if (focused) ui::end_focus(r, margin_x(), y, view_w(), row_h(), theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(i == 0 ? mouse_search_row() : mouse_row_base() + (i - 1), margin_x(), y, view_w(), row_h());
#endif
	}

	const std::vector<ui::Hint> hints = { { ui::Prompt::Accept, selected_ == 0 ? "Search" : "Play" },
		{ ui::Prompt::Triangle, "New search" }, { ui::Prompt::Back, "Back" } };
	ui::hints(r, fonts_.small, hints, margin_x(), theme::canvas_h() - S(46));
	toast_.draw(r, fonts_.body, theme::canvas_w() / 2, theme::canvas_h() - S(120));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
}
