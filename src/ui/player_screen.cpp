#include "player_screen.h"

#include "../core/diagnostics.h"
#include "../core/access_policy.h"

#include "../core/charset.h"
#include "../core/languages.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../net/http.h"
#include "../net/images.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "details_screen.h"
#include "nav_policy.h"
#include "provider_play.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace {

using theme::S;

// Layout is computed for the canvas the app is drawing into (the window's own
// pixel size), not a fixed 1920x1080, so the page fills the window at any size.
#define W (theme::canvas_w())
#define H (theme::canvas_h())
const double SEEK_STEP = 10.0;
const double SEEK_APPLY_DELAY = 0.6; // wait for more presses before seeking
const double OVERLAY_HIDE = 4.0;
const double REPORT_EVERY = 1.0;
const double PROGRESS_STALL = 15.0; // seconds of a frozen clock before a source is called stalled
const double OPENING_TIMEOUT = 20.0; // seconds before a source that never opens is abandoned

#if !defined(STREMIO_PS4)
// Pointer targets in the player: the Audio & subtitles panel, the stats
// overlay and the HUD hint chips. They sit between the rail ids (900000) and
// the text menu ids (940000), like the quick menu (920000).
const int MOUSE_MENU_SUB_BASE = 930000;
const int MOUSE_MENU_AUDIO_BASE = 931000;
const int MOUSE_MENU_TAB_BASE = 932000;
const int MOUSE_MENU_CLOSE = 932999;
const int MOUSE_STATS_CLOSE = 933000;
const int MOUSE_STATS_PREV = 933001;
const int MOUSE_STATS_NEXT = 933002;
const int MOUSE_HUD_HINT_BASE = 934000;
#endif

// Numeric codec identity for the sanitized export: 1 H.264, 2 HEVC, 3 AV1,
// 4 VP9, 5 other. The human-readable codec stays in the platform log.
int codec_id(const std::string &codec) {
	if (codec == "h264" || codec == "avc1") return 1;
	if (codec == "hevc" || codec == "h265") return 2;
	if (codec == "av1") return 3;
	if (codec == "vp9") return 4;
	return 5;
}

// Panel layout (right side).
float panel_w() { return S(900); }
float panel_x() { return W - panel_w(); }
float col_sub_x() { return panel_x() + S(48); }
float col_sub_w() { return S(470); }
float col_audio_x() { return col_sub_x() + col_sub_w() + S(36); }
float col_audio_w() { return W - S(48) - (col_sub_x() + col_sub_w() + S(36)); }
float list_top() { return S(170); }
float row_h() { return S(70); }
float row_gap() { return S(8); }
float list_bottom() { return H - S(110); }
// Language tabs in a box over the subtitles column (like the tab bar's
// daisyUI "tabs-box"); the column starts below it.
float lang_tab_h() { return S(44); }
float lang_tab_gap() { return S(6); }
float lang_box_pad() { return S(6); }
float lang_box_h() { return lang_tab_h() + 2 * lang_box_pad(); }
float lang_tabs_w() { return col_sub_w() - 2 * lang_box_pad(); }
float sub_list_top() { return list_top() + lang_box_h() + S(16); }

const char *PREF_SUB = "subtitle_language.txt";
const char *PREF_AUDIO = "audio_language.txt";
const char *PREF_ASPECT = "aspect_ratio.txt";

// Aspect ratio modes, cycled with Triangle. Fit and Fill keep the video's own
// shape (Fill crops it to fill the screen); 16:9, 4:3 and 21:9 force that
// shape on videos whose aspect information is wrong.
struct AspectMode {
	const char *name;
	float ratio; // forced width / height, or 0
};
const AspectMode ASPECTS[] = { { "Fit", 0 }, { "Fill", 0 }, { "Stretch", 0 }, { "16:9", 16.0f / 9 }, { "4:3", 4.0f / 3 },
	{ "21:9", 21.0f / 9 } };
const int FILL = 1, STRETCH = 2, ASPECT_COUNT = sizeof(ASPECTS) / sizeof(ASPECTS[0]);

// Where the picture goes on screen in aspect mode `mode`.
void picture_rect(int mode, const Texture &frame, float &x, float &y, float &w, float &h) {
	if (mode == STRETCH) {
		x = y = 0;
		w = W;
		h = H;
		return;
	}
	const float aspect = ASPECTS[mode].ratio > 0 ? ASPECTS[mode].ratio : (float)frame.picture_width() / frame.height;
	w = W;
	h = W / aspect;
	if ((h > H) != (mode == FILL)) { // Fill covers the screen, the others fit in it
		h = H;
		w = H * aspect;
	}
	x = (W - w) / 2;
	y = (H - h) / 2;
}

std::string format_time(double seconds) {
	const int s = (int)std::max(0.0, seconds);
	char buf[32];
	if (s >= 3600) {
		snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
	} else {
		snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
	}
	return buf;
}

std::string read_pref(const char *name) {
	std::string v;
	if (!platform::read_file(platform::data_dir() + name, v)) return "";
	while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
	return v;
}

void write_pref(const char *name, const std::string &value) {
	platform::write_file(platform::data_dir() + name, value + "\n");
}

// Two codes for the same language ("en" / "eng" / "English")?
bool same_language(const std::string &a, const std::string &b) {
	if (a.empty() || b.empty()) return false;
	return language_name(a) == language_name(b);
}

// The language tab a subtitle is listed under: unrecognised and untagged
// ones go under "Other".
const char *OTHER_TAB = "Other";
std::string tab_name(const std::string &lang) {
	const char *name = find_language(lang);
	return name && std::string(name) != "Unknown" ? name : OTHER_TAB;
}

} // namespace

PlayerScreen::PlayerScreen(Fonts &fonts, Navigator &nav, const Args &args)
	: fonts_(fonts), nav_(nav), args_(args), player_(VideoPlayer::create()) {
	stremio().suspend_catalogs(true);
	if (args_.provider_id.empty()) {
		const int64_t resume_ms = stremio().player_start(args_.meta_id, args_.video_id,
				args_.has_meta ? &args_.meta : nullptr);
		session_ = true;
		resume_ = resume_ms / 1000.0;
	} else {
		// A provider stream has its own resume position and history.
		session_ = false;
		resume_ = args_.resume_seconds;
		if (const providers::Connection *connection = providers::store().find(args_.provider_id)) {
			jellyfin::report_progress(*connection, args_.provider_item_id, args_.media_source_id,
					(int64_t)(resume_ * 1000), false, "start", args_.media_play_method);
		}
	}
	open_source(resume_);
	overlay_timer_ = OVERLAY_HIDE;
	pref_sub_lang_ = read_pref(PREF_SUB);
	pref_audio_lang_ = read_pref(PREF_AUDIO);
	const std::string aspect = read_pref(PREF_ASPECT);
	for (int i = 0; i < ASPECT_COUNT; i++) {
		if (aspect == ASPECTS[i].name) aspect_ = i;
	}
	rebuild_subtitle_options();
}

void PlayerScreen::open_source(double resume) {
	state_since_ = platform::now();
	last_state_ = VideoPlayer::IDLE;
	outcome_recorded_ = false;
	video_watchdog_.reset();
	recovery_error_.clear();
	playback_format_ = {};
	playback_format_known_ = false;
	opening_time_ = 0;
	format_probe_at_ = 0;
	format_recorded_ = false;
	stats_ = {};
	buffering_events_ = starvation_events_ = state_changes_ = 0;
	buffering_seconds_ = 0;
	buffering_started_ = 0;
	buffering_active_ = false;
	diagnostics::record(diagnostics::Event::PlaybackStart, static_cast<int>(args_.stream.source),
			hardware_, static_cast<int>(args_.stream.request_headers.size()));
	if (!args_.provider_id.empty()) {
        const auto *connection = providers::store().find(args_.provider_id);
        if (connection) diagnostics::record(diagnostics::Event::ProviderAttempt, static_cast<int>(connection->kind),
            args_.media_play_method == "Transcode" ? 3 : args_.media_play_method == "DirectStream" ? 2 : 1, hardware_);
    }
    player_->open(args_.stream.playable_url(), args_.stream.request_headers, resume);

	// Add-on subtitles are a Stremio feature; a provider stream keeps its own
	// embedded tracks and does not query the Stremio add-ons.
	if (args_.provider_id.empty()) {
	std::weak_ptr<int> alive = alive_;
	const std::string type = args_.type.empty() ? "movie" : args_.type;
	stremio().request_subtitles(type, args_.video_id, &args_.stream, [this, alive](std::vector<SubtitleItem> &subs) {
		if (alive.expired()) return;
		for (SubtitleItem &s : subs) addon_subs_.push_back(s);
		rebuild_subtitle_options();
		auto_select();
	});
	}
}

void PlayerScreen::export_diagnostics(const char *message) {
	const bool saved = stremio().export_diagnostics();
	toast_.show(saved ? message : "Could not export diagnostics", !saved);
}

bool PlayerScreen::try_fallback(bool force, const char *why) {
	if (next_fallback_ >= args_.fallback.size() || (!force && !player_->can_retry())) return false;
	resume_ = std::max(resume_, player_->position());
	const size_t index = next_fallback_++;
	const std::string failed = args_.stream.name.empty() ? args_.stream.addon_name : args_.stream.name;
	args_.stream = args_.fallback[index];
	// 2.0.10: name the source that failed, the one tried next and why, so a
	// fallback can be read from the log without guessing.
	platform::log("fallback: try %zu/%zu from='%s' to='%s' addon='%s' why='%s' resume=%.1fs errors='%s'", index + 1,
			args_.fallback.size(), failed.c_str(), args_.stream.name.c_str(), args_.stream.addon_name.c_str(),
			why ? why : "", resume_, player_->error().c_str());
	if (index < args_.fallback_media_source_ids.size()) args_.media_source_id = args_.fallback_media_source_ids[index];
	if (index < args_.fallback_play_methods.size()) args_.media_play_method = args_.fallback_play_methods[index];
	// An in-flight subtitle reply for the old source must not update this one.
	alive_ = std::make_shared<int>(0);
	addon_subs_.clear();
	audio_tracks_.clear();
	sub_kind_ = SubtitleOption::OFF;
	sub_id_ = -1;
	audio_auto_done_ = false;
	user_chose_audio_ = false;
	pending_seek_ = -1;
	player_.reset();
	player_ = VideoPlayer::create();
	rebuild_subtitle_options();
	open_source(resume_);
	toast_.show("Trying an alternate stream");
	return true;
}

bool PlayerScreen::exhaust_provider() {
	if (!args_.on_exhausted || exhausted_) return false;
	exhausted_ = true;
	auto next = args_.on_exhausted;
	stop_session();
	leaving_ = true;
	alive_.reset();
	player_.reset();
	player_ = VideoPlayer::create();
	nav_.pop();
	next();
	return true;
}


PlayerScreen::~PlayerScreen() {
	diagnostics::record(diagnostics::Event::PlaybackEnd, static_cast<int>(last_state_));
	if (session_) {
		stremio().player_stop();
	}
	stremio().suspend_catalogs(false);
}

void PlayerScreen::show_overlay() {
	overlay_timer_ = OVERLAY_HIDE;
}

#if defined(_WIN32)
void PlayerScreen::seek_to(float fraction) {
	const double duration = player_ ? player_->duration() : 0.0;
	if (duration <= 0) return;
	pending_seek_ = std::clamp((double)fraction, 0.0, 1.0) * duration;
	seek_timer_ = SEEK_APPLY_DELAY;
	show_overlay();
}

void PlayerScreen::mouse_hover(int target) {
#if !defined(STREMIO_PS4)
	if (show_stats_) return; // the stats overlay has its own buttons
	if (menu_open_) {
		// Moving over a row of the panel highlights that row, so a click
		// chooses what is under the pointer.
		if (target >= MOUSE_MENU_SUB_BASE && target < MOUSE_MENU_SUB_BASE + 1000) {
			menu_column_ = 0;
			columns_[0].selected = target - MOUSE_MENU_SUB_BASE;
		} else if (target >= MOUSE_MENU_AUDIO_BASE && target < MOUSE_MENU_AUDIO_BASE + 1000) {
			menu_column_ = 1;
			columns_[1].selected = target - MOUSE_MENU_AUDIO_BASE;
		}
		return;
	}
	hint_hover_ = target >= MOUSE_HUD_HINT_BASE && target < MOUSE_HUD_HINT_BASE + 16 ? target - MOUSE_HUD_HINT_BASE : -1;
#else
	(void)target;
#endif
	// Over the picture there is no target, so the pointer alone brings the
	// controls back: the overlay never needs a key press to appear.
	show_overlay();
}

bool PlayerScreen::mouse_click(int target) {
#if !defined(STREMIO_PS4)
	if (show_stats_) {
		// 2.0.10: the stats page closes and changes page with the pointer too.
		if (target == MOUSE_STATS_CLOSE) show_stats_ = false;
		else if (target == MOUSE_STATS_NEXT) {
			stats_page_ = (stats_page_ + 1) % 4;
			next_stats_ = 0;
		} else if (target == MOUSE_STATS_PREV) {
			stats_page_ = (stats_page_ + 3) % 4;
			next_stats_ = 0;
		}
		return false; // nothing under the overlay may pause or seek
	}
	if (menu_open_) {
		// 2.0.10: rows, language tabs and Close of Audio & subtitles are real
		// targets. Before this, the panel could only be driven by keys.
		if (target >= MOUSE_MENU_SUB_BASE && target < MOUSE_MENU_SUB_BASE + 1000) {
			const int row = target - MOUSE_MENU_SUB_BASE;
			if (row >= 0 && row < (int)sub_rows_.size()) {
				menu_column_ = 0;
				columns_[0].selected = row;
				choose_subtitle(sub_options_[sub_rows_[row]], true);
				menu_open_ = false;
			}
		} else if (target >= MOUSE_MENU_AUDIO_BASE && target < MOUSE_MENU_AUDIO_BASE + 1000) {
			const int row = target - MOUSE_MENU_AUDIO_BASE;
			if (row >= 0 && row < (int)audio_tracks_.size()) {
				menu_column_ = 1;
				columns_[1].selected = row;
				choose_audio(audio_tracks_[row].id, true);
				menu_open_ = false;
			}
		} else if (target >= MOUSE_MENU_TAB_BASE && target < MOUSE_MENU_TAB_BASE + 1000) {
			const int tab = target - MOUSE_MENU_TAB_BASE;
			if (tab >= 0 && tab < (int)sub_tabs_.size()) {
				show_language_tab(tab);
				menu_column_ = 0;
				columns_[0].selected = sub_rows_.size() > 1 ? 1 : 0;
			}
		} else if (target == MOUSE_MENU_CLOSE || target < 0) {
			menu_open_ = false;
		}
		return false;
	}
	if (target >= MOUSE_HUD_HINT_BASE && target < MOUSE_HUD_HINT_BASE + 16) {
		const int hint = target - MOUSE_HUD_HINT_BASE;
		const int action = hint >= 0 && hint < (int)hud_actions_.size() ? hud_actions_[hint] : -1;
		show_overlay();
		switch (action) {
			case 0: player_->state() == VideoPlayer::PAUSED ? player_->play() : player_->pause(); break;
			case 1: queue_seek(SEEK_STEP); break; // the Seek chip steps forward like Right
			case 2: open_menu(); break;
			case 3:
				aspect_ = (aspect_ + 1) % ASPECT_COUNT;
				write_pref(PREF_ASPECT, ASPECTS[aspect_].name);
				toast_.show(std::string("Aspect ratio: ") + ASPECTS[aspect_].name);
				break;
			case 4:
				show_stats_ = true;
				stats_page_ = 0;
				next_stats_ = 0;
				refresh_stats();
				break;
			case 5: exit(); break;
			default: break;
		}
		return false;
	}
#endif
	if (menu_open_) return false;
	// A press on the bar starts a seek, not a pause.
	if (bar_drag_) return false;
	show_overlay();
	return true; // the player's own play/pause runs, exactly as Enter does
}

void PlayerScreen::mouse_down(int target, float x, float y) {
	if (std::getenv("PRISM_MOUSE_LOG")) {
		platform::log("player mouse down %.0f,%.0f bar %.0f,%.0f w %.0f overlay %.2f", x, y, bar_x_, bar_y_, bar_w_, overlay_);
	}
#if !defined(STREMIO_PS4)
	// Over the panel, the stats page or a hint chip the press is not a seek.
	if (show_stats_ || menu_open_ || target >= MOUSE_HUD_HINT_BASE) return;
#else
	(void)target;
#endif
	if (overlay_ < 0.05f || bar_w_ <= 0) return;
	if (y < bar_y_ - S(14) || y > bar_y_ + S(26)) return;
	if (x < bar_x_ || x > bar_x_ + bar_w_) return;
	bar_drag_ = true;
	seek_to((x - bar_x_) / bar_w_);
}

void PlayerScreen::mouse_drag(int, float x, float) {
	if (std::getenv("PRISM_MOUSE_LOG")) {
		platform::log("player mouse drag %.0f bar_drag %d w %.0f", x, bar_drag_ ? 1 : 0, bar_w_);
	}
	if (!bar_drag_ || bar_w_ <= 0) return;
	// The pointer's position now, not the last motion event: a drag over a
	// window that lost focus sends no motion, and the bar would stop moving.
	float px = x, py = 0;
	if (platform::pointer_now(px, py)) x = px;
	seek_to((x - bar_x_) / bar_w_);
}

void PlayerScreen::mouse_up(int, float, float) {
	bar_drag_ = false;
}
#endif

void PlayerScreen::stop_session() {
	if (session_) {
		session_ = false;
		stremio().player_stop();
	}
	report_stop();
}

void PlayerScreen::exit() {
	if (leaving_) return;
	leaving_ = true;
	stop_session();
	nav_.pop();
}

// Prefer the provider that just succeeded; only use universal resolution as a fallback.
bool PlayerScreen::advance() {
	if (args_.provider_id.empty()) {
		if (!args_.has_meta || args_.type != "series" || args_.meta_id.empty()) return false;
		const Video *next = args_.meta.next_video(args_.video_id, platform::unix_time());
		if (!next) return false;
		DetailsScreen::Target target;
		target.meta_id = args_.meta_id;
		target.type = "series";
		target.name = args_.title;
		target.video_id = next->id;
		target.play_best = true;
		auto fallback = [this, target] {
			stop_session();
			leaving_ = true;
			nav_.replace_player_with_details(std::make_unique<DetailsScreen>(fonts_, nav_, target));
		};
		const auto &policy = profile_controls::current();
		if (!access_policy::stremio_allowed(policy) ||
				!access_policy::rating_allowed(policy, access_policy::effective_certification(args_.meta_id, args_.meta.certification))) return false;
		if (args_.stream.addon_transport.empty()) { fallback(); return true; }
		advancing_ = true;
		advance_deadline_ = platform::now() + 12.0;
		advance_timeout_ = fallback;
		show_overlay();
		toast_.show("Starting the next episode...");
		std::weak_ptr<int> alive = alive_;
		auto candidates = std::make_shared<std::vector<StreamItem>>();
		const std::string next_id = next->id;
		const std::string next_label = MetaItem::video_label(*next);
		stremio().request_streams("series", next_id,
			[alive, candidates](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
				if (alive.expired()) return;
				for (auto &stream : streams) candidates->push_back(std::move(stream));
			},
			[this, alive, candidates, next_id, next_label, fallback, target] {
				if (alive.expired() || leaving_) return;
				advance_timeout_ = {};
				const auto &policy = profile_controls::current();
				if (!access_policy::stremio_allowed(policy) ||
						!access_policy::rating_allowed(policy, access_policy::effective_certification(args_.meta_id, args_.meta.certification))) { exit(); return; }
				const auto settings = smart::load_settings();
				std::vector<smart::Assessment> assessments;
				for (const auto &stream : *candidates) assessments.push_back(history_.assess(stream, hardware_));
				const int pick = smart::best_candidate(assessments, settings.preferred_height);
				if (pick < 0) { fallback(); return; }
				Args next_args;
				next_args.stream = (*candidates)[pick];
				next_args.meta_id = args_.meta_id;
				next_args.type = "series";
				next_args.video_id = next_id;
				next_args.title = args_.title;
				next_args.subtitle = next_label;
				next_args.has_meta = true;
				next_args.meta = args_.meta;
				// The preferred add-on may negotiate successfully but fail to play.
				// After its alternatives are exhausted, return to universal resolution.
				next_args.on_exhausted = [fonts = &fonts_, nav = &nav_, target] {
					nav->push(std::make_unique<DetailsScreen>(*fonts, *nav, target));
				};
				for (size_t i = 0; i < candidates->size(); ++i)
					if (i != static_cast<size_t>(pick) && smart::credible(assessments[i])) next_args.fallback.push_back((*candidates)[i]);
				stop_session();
				leaving_ = true;
				player_.reset();
				player_ = VideoPlayer::create(); // idle placeholder until navigation applies
				nav_.pop();
				nav_.push(std::make_unique<PlayerScreen>(fonts_, nav_, next_args));
			}, args_.stream.addon_transport);
		return true;
	}
	if (args_.series_id.empty() || args_.season < 0 || args_.episode <= 0) return false;
	const providers::Connection *connection = providers::store().find(args_.provider_id);
	if (!connection) return false;
	advancing_ = true;
	advance_deadline_ = platform::now() + 20.0;
	advance_timeout_ = [this] {
		advancing_ = false;
		recovery_error_ = "The server timed out while finding the next episode. Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to go back.";
		toast_.show(recovery_error_, true);
	};
	show_overlay();
	toast_.show("Starting the next episode\xE2\x80\xA6");
	std::weak_ptr<int> alive = alive_;
	const std::string series_id = args_.series_id, series_name = args_.series_name;
	const int season = args_.season, episode = args_.episode;
	provider_play::play_next(fonts_, nav_, *connection, series_id, series_name, season, episode, alive,
			[this] {
				leaving_ = true;
				stop_session();
				player_.reset();
				player_ = VideoPlayer::create(); // release old audio/decoder before successor opens
			},
			[this](const std::string &error) {
				advancing_ = false;
				advance_timeout_ = {};
				if (error == "This was the last episode.") { exit(); return; }
				recovery_error_ = "Could not start the next episode: " + error + " Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to go back.";
				toast_.show(error, true);
			},
			args_.series_meta_id);
	return true;
}

// Provider progress: the same throttle as Stremio's, but scoped to the
// connection and item that were actually played.
void PlayerScreen::report_time(int64_t time_ms, int64_t duration_ms, bool paused) {
	if (args_.provider_id.empty()) {
		stremio().player_time_changed(time_ms, duration_ms);
		return;
	}
	if (const providers::Connection *connection = providers::store().find(args_.provider_id)) {
		jellyfin::report_progress(*connection, args_.provider_item_id, args_.media_source_id, time_ms, paused,
				"progress", args_.media_play_method);
	}
}

void PlayerScreen::report_stop() {
	if (args_.provider_id.empty()) return;
	// A stream that never opened (or failed) has no position to report: sending
	// Stopped at 0 would erase the resume point the server already had.
	if (!player_ || player_->state() == VideoPlayer::FAILED || player_->state() == VideoPlayer::OPENING) return;
	if (player_->position() <= 0.0) return;
	if (const providers::Connection *connection = providers::store().find(args_.provider_id)) {
		jellyfin::report_progress(*connection, args_.provider_item_id, args_.media_source_id,
				(int64_t)(player_->position() * 1000), false, "stop", args_.media_play_method);
	}
}

void PlayerScreen::queue_seek(double step) {
	const double base = pending_seek_ >= 0 ? pending_seek_ : player_->position();
	const double duration = player_->duration();
	pending_seek_ = std::max(0.0, base + step);
	if (duration > 0) pending_seek_ = std::min(pending_seek_, duration);
	seek_timer_ = SEEK_APPLY_DELAY;
	show_overlay();
}

// --- Tracks & subtitles ---------------------------------------------------------------

void PlayerScreen::rebuild_subtitle_options() {
	std::vector<SubtitleOption> options;
	SubtitleOption off;
	off.label = "Off";
	options.push_back(off);
	for (const VideoPlayer::Track &t : player_->subtitle_tracks()) {
		SubtitleOption o;
		o.kind = SubtitleOption::EMBEDDED;
		o.id = t.id;
		o.lang = t.lang;
		o.label = t.label;
		o.detail = "In the video";
		options.push_back(o);
	}
	// Add-on subtitles grouped by language: the preferred language first, then
	// alphabetically; numbered within each language.
	std::vector<int> order(addon_subs_.size());
	for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
	auto rank = [this](int i) {
		const std::string &lang = addon_subs_[i].lang;
		const int group = same_language(lang, pref_sub_lang_) ? 0 : same_language(lang, "eng") ? 1 : 2;
		return std::make_pair(group, language_name(lang));
	};
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rank(a) < rank(b); });
	std::map<std::string, int> count;
	for (int i : order) {
		const SubtitleItem &s = addon_subs_[i];
		SubtitleOption o;
		o.kind = SubtitleOption::ADDON;
		o.id = i;
		o.lang = s.lang;
		const std::string name = s.lang.empty() ? "Unknown" : language_name(s.lang);
		o.label = name + " " + std::to_string(++count[name]);
		o.detail = s.addon_name + (s.release.empty() ? "" : " \xC2\xB7 " + s.release);
		options.push_back(o);
	}
	// Add-on subtitles can arrive while the panel is open: keep its tab and
	// selected row.
	SubtitleOption selected;
	if (columns_[0].selected < (int)sub_rows_.size()) selected = sub_options_[sub_rows_[columns_[0].selected]];
	const std::string open_tab = menu_open_ && sub_tab_ < (int)sub_tabs_.size() ? sub_tabs_[sub_tab_].name : "";
	sub_options_.swap(options);

	// One tab per language, in the list's order.
	std::map<std::string, int> per_language;
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind != SubtitleOption::OFF) per_language[tab_name(o.lang)]++;
	}
	const std::string preferred = pref_sub_lang_.empty() ? "" : language_name(pref_sub_lang_);
	auto group = [&](const LanguageTab &t) {
		return t.name == OTHER_TAB ? 3 : t.name == preferred ? 0 : t.name == "English" ? 1 : 2;
	};
	std::vector<LanguageTab> tabs;
	for (const auto &[name, n] : per_language) tabs.push_back({ name, name + " (" + std::to_string(n) + ")" });
	std::stable_sort(tabs.begin(), tabs.end(), [&](const LanguageTab &a, const LanguageTab &b) { return group(a) < group(b); });
	float x = 0;
	for (LanguageTab &t : tabs) {
		t.w = ui::chip_width(fonts_.small, t.label);
		t.x = x;
		x += t.w + lang_tab_gap();
	}
	sub_tabs_.swap(tabs);

	int tab = 0;
	for (int i = 0; i < (int)sub_tabs_.size(); i++) {
		if (sub_tabs_[i].name == open_tab) tab = i;
	}
	show_language_tab(tab);
	columns_[0].selected = 0;
	for (int i = 0; i < (int)sub_rows_.size(); i++) {
		const SubtitleOption &o = sub_options_[sub_rows_[i]];
		if (o.kind == selected.kind && o.id == selected.id) columns_[0].selected = i;
	}
}

// Lists "Off" and the subtitles in tab `tab`'s language.
void PlayerScreen::show_language_tab(int tab) {
	sub_tab_ = std::clamp(tab, 0, std::max(0, (int)sub_tabs_.size() - 1));
	// The row shows whole tabs from sub_tabs_first_, moved only as far as it
	// takes to show this one.
	if (sub_tabs_first_ > sub_tab_) sub_tabs_first_ = sub_tab_;
	if (!sub_tabs_.empty()) {
		const LanguageTab &t = sub_tabs_[sub_tab_];
		while (sub_tabs_first_ < sub_tab_ && t.x + t.w - sub_tabs_[sub_tabs_first_].x > lang_tabs_w()) sub_tabs_first_++;
	}
	const std::string name = sub_tabs_.empty() ? "" : sub_tabs_[sub_tab_].name;
	sub_rows_.clear();
	for (int i = 0; i < (int)sub_options_.size(); i++) {
		const SubtitleOption &o = sub_options_[i];
		if (o.kind == SubtitleOption::OFF || tab_name(o.lang) == name) sub_rows_.push_back(i);
	}
}

// Opens the panel on the subtitle (and its language tab) and audio track in use.
void PlayerScreen::open_menu() {
	menu_open_ = true;
	menu_column_ = 0;
	int tab = 0;
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind == SubtitleOption::OFF || o.kind != sub_kind_ || o.id != sub_id_) continue;
		for (int i = 0; i < (int)sub_tabs_.size(); i++) {
			if (sub_tabs_[i].name == tab_name(o.lang)) tab = i;
		}
	}
	show_language_tab(tab);
	columns_[0].selected = 0;
	for (int i = 0; i < (int)sub_rows_.size(); i++) {
		const SubtitleOption &o = sub_options_[sub_rows_[i]];
		if (o.kind == sub_kind_ && (sub_kind_ == SubtitleOption::OFF || o.id == sub_id_)) columns_[0].selected = i;
	}
	for (int i = 0; i < (int)audio_tracks_.size(); i++) {
		if (audio_tracks_[i].id == player_->audio_track()) columns_[1].selected = i;
	}
}

void PlayerScreen::choose_subtitle(const SubtitleOption &option, bool remember) {
	sub_kind_ = option.kind;
	sub_id_ = option.id;
	player_->set_subtitle_track(option.kind == SubtitleOption::EMBEDDED ? option.id : -1);
	if (remember) {
		user_chose_subtitles_ = true;
		pref_sub_lang_ = option.kind == SubtitleOption::OFF ? "off" : option.lang;
		write_pref(PREF_SUB, pref_sub_lang_);
	}
	if (option.kind != SubtitleOption::ADDON || addon_cues_for_ == option.id) return;
	// Download and parse the add-on's file.
	addon_cues_.clear();
	addon_cues_for_ = -1;
	const SubtitleItem item = addon_subs_[option.id];
	const int index = option.id;
	if (remember) toast_.show("Loading subtitles\xE2\x80\xA6");
	std::weak_ptr<int> alive = alive_;
	http::get(item.url, [this, alive, index, lang = item.lang](http::Response &res) {
		if (alive.expired() || sub_kind_ != SubtitleOption::ADDON || sub_id_ != index) return;
		std::vector<SubtitleCue> cues;
		// Files in legacy encodings (Windows-1256 Arabic, GBK Chinese...)
		// are decoded by the subtitle's language.
		if (!res.ok() || !parse_subtitles(to_utf8(res.body, lang), cues)) {
			platform::log("player: subtitles failed (%s, HTTP %d)", res.error.c_str(), res.status);
			toast_.show("Couldn't load these subtitles", true);
			return;
		}
		addon_cues_.swap(cues);
		addon_cues_for_ = index;
		toast_.hide();
		platform::log("player: %zu subtitle cues", addon_cues_.size());
	});
}

void PlayerScreen::choose_audio(int track, bool remember) {
	player_->set_audio_track(track);
	if (!remember) return;
	user_chose_audio_ = true;
	for (const VideoPlayer::Track &t : audio_tracks_) {
		if (t.id == track && !t.lang.empty()) {
			pref_audio_lang_ = t.lang;
			write_pref(PREF_AUDIO, t.lang);
		}
	}
}

// Picks the remembered languages once tracks / add-on subtitles are known.
void PlayerScreen::auto_select() {
	if (!user_chose_audio_ && !audio_auto_done_ && !audio_tracks_.empty()) {
		audio_auto_done_ = true;
		for (const VideoPlayer::Track &t : audio_tracks_) {
			if (same_language(t.lang, pref_audio_lang_)) {
				if (t.id != player_->audio_track()) choose_audio(t.id, false);
				break;
			}
		}
	}
	if (user_chose_subtitles_ || pref_sub_lang_.empty() || pref_sub_lang_ == "off") return;
	if (sub_kind_ == SubtitleOption::EMBEDDED) return; // an embedded track wins over add-ons
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind == SubtitleOption::EMBEDDED && same_language(o.lang, pref_sub_lang_)) {
			choose_subtitle(o, false);
			return;
		}
	}
	if (sub_kind_ == SubtitleOption::ADDON) return;
	for (const SubtitleOption &o : sub_options_) {
		if (o.kind == SubtitleOption::ADDON && same_language(o.lang, pref_sub_lang_)) {
			choose_subtitle(o, false);
			return;
		}
	}
}

void PlayerScreen::update_menu(uint32_t pressed) {
	// L1 / R1: the previous / next language, starting on its first subtitle.
	const int step = (pressed & platform::BUTTON_R1) ? 1 : (pressed & platform::BUTTON_L1) ? -1 : 0;
	if (step != 0 && !sub_tabs_.empty()) {
		const int n = (int)sub_tabs_.size();
		show_language_tab((sub_tab_ + step + n) % n);
		menu_column_ = 0;
		columns_[0].selected = sub_rows_.size() > 1 ? 1 : 0;
	}
	const int count[2] = { (int)sub_rows_.size(), (int)audio_tracks_.size() };
	Column &col = columns_[menu_column_];
	// An audio list can be empty (a stream with no audio track of its own), and
	// the clamp keeps the selection on a real row so Select cannot read -1.
	if (pressed & platform::BUTTON_UP) col.selected = nav::list_move(count[menu_column_], col.selected, -1);
	if (pressed & platform::BUTTON_DOWN) col.selected = nav::list_move(count[menu_column_], col.selected, +1);
	if ((pressed & platform::BUTTON_LEFT) && menu_column_ == 1) menu_column_ = 0;
	if ((pressed & platform::BUTTON_RIGHT) && menu_column_ == 0 && count[1] > 0) menu_column_ = 1;
	if (pressed & platform::BUTTON_ACCEPT) {
		if (menu_column_ == 0 && nav::list_valid(count[0], col.selected)) {
			choose_subtitle(sub_options_[sub_rows_[col.selected]], true);
		} else if (menu_column_ == 1 && nav::list_valid(count[1], col.selected)) {
			choose_audio(audio_tracks_[col.selected].id, true);
		}
	}
	if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) menu_open_ = false;
}

// --- Frame ---------------------------------------------------------------------------

void PlayerScreen::update(double dt, uint32_t pressed) {
	if (leaving_) return; // asynchronous continuation already queued navigation
#if defined(_WIN32)
	// 2.0.6: moving the pointer over the picture brings the controls back, so
	// the mouse never needs a key press to reach the play and seek controls.
	// The position is tracked here because Windows does not always send a
	// relative motion with a move, so mouse().moved alone can miss it.
	{
		const platform::Mouse &pointer = platform::mouse();
		if (pointer.inside && (pointer.x != last_pointer_x_ || pointer.y != last_pointer_y_)) show_overlay();
		last_pointer_x_ = pointer.x;
		last_pointer_y_ = pointer.y;
	}
#endif
	if (advancing_) {
		if (pressed & platform::BUTTON_BACK) { alive_.reset(); exit(); return; }
		if (advance_timeout_ && platform::now() >= advance_deadline_) {
			auto fallback = std::move(advance_timeout_);
			alive_.reset();
			fallback();
			return;
		}
		toast_.update(dt);
		return;
	}
	player_->update();
	const VideoPlayer::State state = player_->state();
	if (pressed & platform::BUTTON_R3 && !menu_open_) {
		show_stats_ = !show_stats_;
		stats_page_ = 0;
		next_stats_ = 0;
	}
	if (show_stats_ && platform::now() >= next_stats_) {
		next_stats_ = platform::now() + 1;
		refresh_stats();
	}
	if (state != last_state_) {
		const double now = platform::now();
		state_changes_++;
		diagnostics::record(diagnostics::Event::PlaybackState, static_cast<int>(state),
				static_cast<int>(last_state_), static_cast<int>((now - state_since_) * 1000));
		state_since_ = now;
		platform::log("player: state %d", static_cast<int>(state));
		if (buffering_active_ && state != VideoPlayer::BUFFERING) {
			buffering_seconds_ += now - buffering_started_;
			buffering_active_ = false;
		}
		if (state == VideoPlayer::BUFFERING) {
			buffering_events_++;
			buffering_started_ = now;
			buffering_active_ = true;
		}
		last_state_ = state;
		if (state == VideoPlayer::FAILED) {
			history_.record(args_.stream, hardware_, false, player_->detected_format());
			outcome_recorded_ = true;
		}
		if (state == VideoPlayer::PAUSED) show_overlay();
		if (state == VideoPlayer::ENDED) {
			const int64_t d = (int64_t)(player_->duration() * 1000);
			report_time(d, d, false);
			if (advancing_) {
				toast_.update(dt);
				return;
			}
			if (!(pressed & platform::BUTTON_BACK) && advance()) return;
			exit();
			return;
		}
	}
	// 2.0.10: a source that never leaves OPENING (a dead HLS URL or a stalled
	// server handshake) used to wait for ever. After 20 s it is abandoned like a
	// failed source and the next ranked one is tried.
	if (recovery_error_.empty() && state == VideoPlayer::OPENING) {
		opening_time_ += dt;
		if (opening_time_ >= OPENING_TIMEOUT) {
			opening_time_ = 0;
			platform::log("playback: opening timed out after %.0f s (source %d), trying the next source",
					OPENING_TIMEOUT, static_cast<int>(args_.stream.source));
			player_->pause();
			history_.record(args_.stream, hardware_, false, playback_format_);
			outcome_recorded_ = true;
			if (try_fallback(true, "opening timed out")) return;
			if (exhaust_provider()) return;
			recovery_error_ = "This source did not start within " + std::to_string((int)OPENING_TIMEOUT) +
					" s. Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to choose another stream.";
		}
	} else {
		opening_time_ = 0;
	}
	if (state == VideoPlayer::FAILED && !(pressed & platform::BUTTON_BACK)) {
		const std::string error = player_->error();
		if (try_fallback(true, error.empty() ? "playback failed" : error.c_str())) return;
		platform::log("fallback: none left (%zu tried), source='%s' error='%s'", next_fallback_,
				args_.stream.name.c_str(), error.c_str());
		if (exhaust_provider()) return;
	}

	// Audio can run normally while the video decoder produces no frame at all,
	// or stops producing after a first frame. That is the 1.8.5 black-picture
	// shape; PLAYING, a valid texture, and a successful open are not evidence
	// enough. Bound the wait, stop the audio, record numbers, and try the next
	// ranked source if there is one. BUFFERING is included because a backend
	// can keep its audio clock moving in that state; the watchdog itself waits
	// for the clock to progress and resets if it stops.
	// A server transcode can deliver one frame and then nothing while the clock
	// never leaves the start. The audio-only watchdog waits for the clock to
	// move, so it cannot see this shape; count the wait here instead.
	if (recovery_error_.empty() && state == VideoPlayer::PLAYING &&
			player_->presented_frames() <= 1 && player_->position() < 0.5) {
		stall_at_start_ += dt;
		if (stall_at_start_ >= 12.0) {
			stall_at_start_ = 0;
			platform::log("playback: stalled at the start (%llu frame(s), position %.2f, source %d), trying the next source",
					(unsigned long long)player_->presented_frames(), player_->position(),
					static_cast<int>(args_.stream.source));
			player_->pause();
			if (try_fallback(true, "stalled at the start")) return;
			if (exhaust_provider()) return;
			recovery_error_ = "This stream stopped after its first frame. Audio was stopped.";
		}
	} else {
		stall_at_start_ = 0;
	}

	if (recovery_error_.empty() && (state == VideoPlayer::PLAYING || state == VideoPlayer::BUFFERING)) {
		if (!playback_format_known_ || (playback_format_.video.empty() && platform::now() >= format_probe_at_)) {
			const smart::Format detected = player_->detected_format();
			if (!detected.video.empty() || !playback_format_known_) playback_format_ = detected;
			playback_format_known_ = true;
			// AvPlayer can report PLAYING a little before its stream metadata
			// arrives. Keep sampling an empty result without doing it every frame.
			if (playback_format_.video.empty()) format_probe_at_ = platform::now() + 2.0;
		}
		if (!format_recorded_ && !playback_format_.video.empty()) {
			diagnostics::record(diagnostics::Event::VideoFormat, codec_id(playback_format_.video),
					playback_format_.height, hardware_);
			format_recorded_ = true;
		}
		const smart::Format &format = playback_format_;
		if (!outcome_recorded_ && player_->presented_frames() > 0 && state == VideoPlayer::PLAYING) {
			history_.record(args_.stream, hardware_, true, format);
			outcome_recorded_ = true;
		}
		if (video_watchdog_.update(dt, true, !format.video.empty(), player_->presented_frames(), player_->position())) {
			const int waited = static_cast<int>(video_watchdog_.elapsed());
			const int presented = static_cast<int>(std::min<uint64_t>(player_->presented_frames(), 1000000));
			const int position_tenths = static_cast<int>(std::max(0.0, player_->position()) * 10.0);
			diagnostics::record(diagnostics::Event::VideoNoFrame, waited, presented, position_tenths);
			platform::log("playback: no video frame for %d s (codec %s, backend %s, presented %d, position %.1f, source %d)",
					waited, format.video.empty() ? "unknown" : format.video.c_str(), hardware_ ? "avplayer" : "ffmpeg",
					presented, player_->position(), static_cast<int>(args_.stream.source));
			player_->pause();
			history_.record(args_.stream, hardware_, false, format);
			outcome_recorded_ = true;
			if (try_fallback(true, "no video frame")) return;
			if (exhaust_provider()) return;
			recovery_error_ = "The stream reports " + (format.video.empty() ? std::string("a video") : format.video) +
					" video, but no new video frame was presented for " + std::to_string(waited) +
					" s. Audio was stopped. " +
					(args_.provider_id.empty() ? "Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to choose another stream."
							: "Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to go back.");
		}
	} else if (recovery_error_.empty()) {
		video_watchdog_.reset(); // pause/opening: wait the full timeout again
	}
	// 2.0.10: mid-play stall watchdog. A blocked read (an HLS segment, a dead
	// server connection) freezes the picture and the clock without an error or a
	// BUFFERING state. If PLAYING reports no forward progress for 15 s, treat the
	// source as stalled and try the next ranked one. Paused, opening, buffering
	// and a pending seek reset the timer, so normal pauses never trigger it.
	if (recovery_error_.empty() && state == VideoPlayer::PLAYING && pending_seek_ < 0 &&
			player_->presented_frames() >= 1) {
		const double pos = player_->position();
		if (progress_pos_ < 0 || pos > progress_pos_ + 0.05 || pos < progress_pos_ - 0.5) {
			progress_pos_ = pos;
			stalled_progress_ = 0;
		} else {
			stalled_progress_ += dt;
			if (stalled_progress_ >= PROGRESS_STALL) {
				platform::log("playback: no progress for %.0f s at %.1f s (source %d), trying the next source",
						stalled_progress_, pos, static_cast<int>(args_.stream.source));
				stalled_progress_ = 0;
				progress_pos_ = -1;
				player_->pause();
				history_.record(args_.stream, hardware_, false, playback_format_);
				outcome_recorded_ = true;
				if (try_fallback(true, "playback stopped moving")) return;
				if (exhaust_provider()) return;
				recovery_error_ = "Playback stopped moving for " + std::to_string((int)PROGRESS_STALL) +
						" s and no other source could play this title. Press " +
						std::string(ui::prompt_name(ui::Prompt::Back)) + " to go back.";
			}
		}
	} else {
		progress_pos_ = -1;
		stalled_progress_ = 0;
	}
	if (!recovery_error_.empty()) {
		if (pressed & platform::BUTTON_BACK) {
			exit();
			return;
		}
		if (pressed & platform::BUTTON_TRIANGLE) export_diagnostics("Sanitized diagnostics saved to the data folder");
		toast_.update(dt);
		return;
	}
	if (state == VideoPlayer::FAILED && (pressed & platform::BUTTON_TRIANGLE)) {
		export_diagnostics("Sanitized diagnostics saved to the data folder");
	}
	// Embedded tracks appear once the stream is open.
	if (state == VideoPlayer::PLAYING || state == VideoPlayer::PAUSED || state == VideoPlayer::BUFFERING) {
		const std::vector<VideoPlayer::Track> audio = player_->audio_tracks();
		const size_t embedded = player_->subtitle_tracks().size();
		size_t known_embedded = 0;
		for (const SubtitleOption &o : sub_options_) known_embedded += o.kind == SubtitleOption::EMBEDDED;
		if (audio.size() != audio_tracks_.size() || embedded != known_embedded) {
			audio_tracks_ = audio;
			rebuild_subtitle_options();
			auto_select();
		}
	}

	if (show_stats_) {
		if (pressed & platform::BUTTON_BACK) show_stats_ = false;
		if (pressed & platform::BUTTON_L1) stats_page_ = (stats_page_ + 3) % 4;
		if (pressed & platform::BUTTON_R1) stats_page_ = (stats_page_ + 1) % 4;
		if (pressed & platform::BUTTON_TRIANGLE) export_playback_report();
	} else if (menu_open_) {
		update_menu(pressed);
	} else {
		if (pressed & platform::BUTTON_BACK) {
			exit();
			return;
		}
		if (state != VideoPlayer::FAILED) {
			if (pressed & platform::BUTTON_ACCEPT) {
				state == VideoPlayer::PAUSED ? player_->play() : player_->pause();
				show_overlay();
			}
			if (pressed & platform::BUTTON_LEFT) queue_seek(-SEEK_STEP);
			if (pressed & platform::BUTTON_RIGHT) queue_seek(SEEK_STEP);
			if (pressed & (platform::BUTTON_UP | platform::BUTTON_OPTIONS)) open_menu();
			if (pressed & platform::BUTTON_DOWN) show_overlay();
			if (pressed & platform::BUTTON_TRIANGLE) {
				aspect_ = (aspect_ + 1) % ASPECT_COUNT;
				write_pref(PREF_ASPECT, ASPECTS[aspect_].name);
				toast_.show(std::string("Aspect ratio: ") + ASPECTS[aspect_].name);
			}
		}
	}

	if (pending_seek_ >= 0) {
		seek_timer_ -= dt;
		if (seek_timer_ <= 0) {
			player_->seek(pending_seek_);
			if (args_.provider_id.empty()) {
				stremio().player_seeked((int64_t)(pending_seek_ * 1000), (int64_t)(player_->duration() * 1000));
			} else {
				report_time((int64_t)(pending_seek_ * 1000), (int64_t)(player_->duration() * 1000), state == VideoPlayer::PAUSED);
			}
			pending_seek_ = -1;
		}
	}
	// Report real playback time only: a seek still being chosen isn't "watched".
	if (state == VideoPlayer::PLAYING && pending_seek_ < 0) {
		report_timer_ -= dt;
		if (report_timer_ <= 0) {
			report_timer_ = REPORT_EVERY;
			report_time((int64_t)(player_->position() * 1000), (int64_t)(player_->duration() * 1000), false);
		}
	}

	// Overlay: visible while not playing or recently used; fades out otherwise.
	const bool keep = state != VideoPlayer::PLAYING || pending_seek_ >= 0 || menu_open_;
	if (!keep) overlay_timer_ -= dt;
	const float target = (keep || overlay_timer_ > 0) ? 1.0f : 0.0f;
	overlay_ += (target - overlay_) * std::min(1.0f, (float)dt * 8.0f);
	menu_ += ((menu_open_ ? 1.0f : 0.0f) - menu_) * std::min(1.0f, (float)dt * 10.0f);
	for (int i = 0; i < 2; i++) {
		const float top = i == 0 ? sub_list_top() : list_top();
		columns_[i].scroll = ui::follow(columns_[i].scroll, columns_[i].selected * (row_h() + row_gap()), row_h(), list_bottom() - top, dt);
	}
	toast_.update(dt);
}

void PlayerScreen::refresh_stats() {
	stats_ = player_->stats();
	std::string provider = "Stremio add-on";
	if (!args_.provider_id.empty()) {
		if (const providers::Connection *c = providers::store().find(args_.provider_id))
			provider = providers::kind_name(c->kind);
		else
			provider = "Media server";
	}
	stats_.provider_label = provider;
	stats_.source_label = args_.stream.name.empty() ? args_.stream.addon_name : args_.stream.name;
	if (stats_.source_label.empty()) stats_.source_label = "Unnamed source";
	stats_.playback_mode = args_.provider_id.empty() ? "Add-on stream" : args_.media_play_method;
	if (stats_.playback_mode.empty()) stats_.playback_mode = "Unknown";
	if (stats_.transport.empty()) {
		if (args_.stream.source == StreamItem::TORRENT) stats_.transport = "Torrent";
		else if (args_.stream.source == StreamItem::YOUTUBE) stats_.transport = "YouTube";
		else stats_.transport = "HTTP range";
	}
	stats_.buffering_events = buffering_events_;
	stats_.buffering_seconds = buffering_seconds_ + (buffering_active_ ? platform::now() - buffering_started_ : 0);
	starvation_events_ = std::max(starvation_events_, (int)stats_.network.interruptions);
	stats_.starvation_events = starvation_events_;
}

void PlayerScreen::export_playback_report() {
	refresh_stats();
	const int64_t now = platform::unix_time();
	std::string out = video::playback_report(stats_, args_.title, APP_VERSION, now);
	out += "state_changes: " + std::to_string(state_changes_) + "\n";
	out += "player_state: " + std::to_string((int)player_->state()) + "\n";
	out += "error: " + (player_->error().empty() ? std::string("none") : video::url_free(player_->error())) + "\n";
	out += "source_status: " +
	       (player_->source_status().empty() ? std::string("none") : video::url_free(player_->source_status())) + "\n";
	out += "\nEvents (UTC epoch, event, three numeric fields)\n" + diagnostics::snapshot();
	const std::string path = platform::data_dir() + "playback-report-" + std::to_string(now) + ".txt";
	const bool saved = platform::write_file(path, out);
	toast_.show(saved ? "Playback report saved to the data folder" : "Could not save the playback report");
}

void PlayerScreen::draw_stats(Renderer &r) {
	static const char *pages[] = { "Playback", "Decoder", "Network", "Session" };
	std::vector<std::pair<std::string, std::string>> rows;
	auto num = [](double v, int decimals) {
		char buf[48];
		snprintf(buf, sizeof(buf), "%.*f", decimals, v);
		return std::string(buf);
	};
	switch (stats_page_) {
		case 0:
			rows = {
				{ "State", std::to_string((int)player_->state()) },
				{ "Position", video::duration_label(stats_.position) + " / " + video::duration_label(stats_.duration) },
				{ "Backend", stats_.backend },
				{ "Mode", stats_.playback_mode },
				{ "Transport", stats_.transport },
				{ "Resolution", video::resolution_label(stats_) },
				{ "Codecs", video::codec_label(stats_.video_codec, stats_.audio_codec) },
				{ "Bitrate", video::bitrate_label(stats_.bitrate_bps) },
				{ "Frame rate", stats_.source_fps > 0 ? std::to_string(stats_.source_fps) + " fps" : "n/a" },
				{ "HDR", stats_.hdr ? "yes" : "no" },
				{ "Audio", stats_.audio_channels > 0 ? std::to_string(stats_.audio_channels) + " ch / " +
					(stats_.sample_rate > 0 ? std::to_string(stats_.sample_rate) + " Hz" : "rate n/a") : "n/a" },
				{ "Container", stats_.container.empty() ? "n/a" : stats_.container },
			};
			break;
		case 1:
			rows = {
				{ "Decoder", stats_.decoder.empty() ? "n/a" : stats_.decoder + (stats_.hardware ? " (hw)" : " (sw)") },
				{ "Decoded", std::to_string(stats_.decoded) },
				{ "Presented", std::to_string(stats_.presented) },
				{ "Dropped", std::to_string(stats_.dropped) },
				{ "Failed uploads", std::to_string(stats_.failed_uploads) },
				{ "Frame time", stats_.frame_time_ms > 0 ? video::ms_label(stats_.frame_time_ms) : "n/a" },
				{ "Convert avg", stats_.convert_ms > 0 ? video::ms_label(stats_.convert_ms) : "n/a" },
				{ "Upload avg", stats_.upload_ms > 0 ? video::ms_label(stats_.upload_ms) : "n/a" },
				{ "A/V offset", video::ms_label(stats_.av_offset_ms) },
				{ "Video queue", std::to_string(stats_.video_queue) + " frames" },
				{ "Audio queue", stats_.audio_queue_ms > 0 ? video::ms_label(stats_.audio_queue_ms) : "n/a" },
				{ "Startup", stats_.startup_ms > 0 ? video::ms_label(stats_.startup_ms) : "n/a" },
				{ "Seek recovery", stats_.seek_recovery_ms > 0 ? video::ms_label(stats_.seek_recovery_ms) : "n/a" },
				{ "Buffer events", std::to_string(stats_.buffering_events) },
			};
			break;
		case 2:
			rows = {
				{ "Transport", stats_.transport },
				{ "Throughput", video::rate_label(stats_.network.throughput_bps) },
				{ "Average", video::rate_label(stats_.network.average_bps) },
				{ "Peak", video::rate_label(stats_.network.peak_bps) },
				{ "Downloaded", video::bytes_label(stats_.network.bytes_downloaded) },
				{ "Buffered", video::bytes_label(stats_.network.buffered_bytes) },
				{ "Requests", std::to_string(stats_.network.requests) },
				{ "Retries", std::to_string(stats_.network.retries) },
				{ "HTTP errors", std::to_string(stats_.network.http_errors) },
				{ "Timeouts", std::to_string(stats_.network.timeouts) },
				{ "Interruptions", std::to_string(stats_.network.interruptions) },
				{ "Workers", std::to_string(stats_.network.active_workers) },
			};
			if (stats_.network.torrent) {
				rows.push_back({ "Torrent peers", std::to_string(stats_.network.torrent_peers) + " / " +
					std::to_string(stats_.network.torrent_sending) + " sending" });
				rows.push_back({ "Torrent pieces", std::to_string(stats_.network.torrent_have) + " / " +
					std::to_string(stats_.network.torrent_pieces) });
			}
			break;
		default:
			rows = {
				{ "Provider", stats_.provider_label },
				{ "Source", stats_.source_label },
				{ "Playback state", std::to_string((int)player_->state()) },
				{ "State changes", std::to_string(state_changes_) },
				{ "Buffering", num(stats_.buffering_seconds, 1) + " s" },
				{ "Starvation events", std::to_string(stats_.starvation_events) },
				{ "Startup", stats_.startup_ms > 0 ? video::ms_label(stats_.startup_ms) : "n/a" },
				{ "Seek recovery", stats_.seek_recovery_ms > 0 ? video::ms_label(stats_.seek_recovery_ms) : "n/a" },
				{ "Source status", player_->source_status().empty() ? "n/a" : player_->source_status() },
				{ "Last error", player_->error().empty() ? "none" : player_->error() },
				{ "Report", std::string(ui::prompt_name(ui::Prompt::Triangle)) + " exports a sanitized file" },
#if defined(STREMIO_PS4)
				{ "Note", "Press R3 to close" },
#else
				{ "Note", "Press I to close, or click Close" },
#endif
			};
			break;
	}

	const float x = S(48), y = S(48), w = S(900), h = S(700);
	r.rounded_rect(x, y, w, h, S(18), rgb(0x000000, 0.88f));
	r.text(fonts_.page_header, "Stats for nerds", x + S(28), y + S(48), theme::BASE_CONTENT);
	const std::string page = std::string(pages[stats_page_]) + "   " + std::to_string(stats_page_ + 1) + "/4";
#if !defined(STREMIO_PS4)
	// 2.0.10: page arrows and Close are buttons on the stats page itself, so it
	// works with the pointer. The keyboard (I, Q / E, T) still works as before.
	const float close_w = S(110);
	const float close_x = x + w - S(28) - close_w;
	r.rounded_rect(close_x, y + S(20), close_w, S(44), theme::radius_selector(), mix(theme::BASE_300, theme::PRIMARY, 0.25f));
	r.text(fonts_.body, "Close", close_x + (close_w - fonts_.body.measure("Close")) / 2, y + S(50), theme::BASE_CONTENT);
	ui::mouse_target(MOUSE_STATS_CLOSE, close_x, y + S(20), close_w, S(44));
	const float next_x = close_x - S(64), prev_x = next_x - S(52);
	r.text(fonts_.body, "<", prev_x, y + S(50), theme::PRIMARY);
	r.text(fonts_.body, ">", next_x, y + S(50), theme::PRIMARY);
	ui::mouse_target(MOUSE_STATS_PREV, prev_x - S(10), y + S(20), S(48), S(44));
	ui::mouse_target(MOUSE_STATS_NEXT, next_x - S(10), y + S(20), S(48), S(44));
	const std::string arrow_page = page;
	r.text(fonts_.body, arrow_page, prev_x - S(22) - fonts_.body.measure(arrow_page), y + S(50), theme::PRIMARY);
#else
	r.text(fonts_.body, page, x + w - fonts_.body.measure(page) - S(28), y + S(48), theme::PRIMARY);
#endif
	float row_y = y + S(100);
	const float label_x = x + S(28), value_x = x + S(300), value_w = w - S(328);
	for (const auto &row : rows) {
		r.text(fonts_.small, row.first, label_x, row_y, theme::BASE_CONTENT_MUTED);
		r.text(fonts_.body, fonts_.body.ellipsize(row.second, value_w), value_x, row_y, theme::BASE_CONTENT);
		row_y += S(39);
	}
#if defined(STREMIO_PS4)
	const std::string hint = "R3 close   L1/R1 page   Triangle export report";
#else
	const std::string hint = "I close   Q / E page   T export report   (or click Close and < >)";
#endif
	r.text(fonts_.small, hint, x + S(28), y + h - S(24), theme::BASE_CONTENT_MUTED);
}

void PlayerScreen::draw_subtitles(Renderer &r, float vx, float vy, float vw, float vh) {
	VideoPlayer::Subtitle sub;
	std::string text;
	if (sub_kind_ == SubtitleOption::EMBEDDED && player_->current_subtitle(sub)) {
		if (sub.image) {
			r.image_cover(*sub.image, vx + sub.x * vw, vy + sub.y * vh, sub.w * vw, sub.h * vh);
			return;
		}
		text = sub.text;
	} else if (sub_kind_ == SubtitleOption::ADDON && addon_cues_for_ == sub_id_) {
		if (const SubtitleCue *cue = cue_at(addon_cues_, player_->position())) text = cue->text;
	}
	if (text.empty()) return;
	Font &f = fonts_.subtitle;
	const std::vector<std::string> lines = f.wrap(text, std::min(vw, W) * 0.8f);
	const float line_h = theme::SIZE_SUBTITLE * 1.3f;
	// Above the controls while they show.
	float bottom = std::min(vy + vh, H) - S(56);
	if (overlay_ > 0.5f && !menu_open_) bottom = std::min(bottom, H - S(250));
	float baseline = bottom - (lines.size() - 1) * line_h;
	for (const std::string &line : lines) {
		const float w = f.measure(line);
		const float x = (W - w) / 2;
		r.rounded_rect(x - S(14), baseline - theme::SIZE_SUBTITLE * 0.95f, w + S(28), line_h, S(8), rgb(0x000000, 0.6f));
		r.text(f, line, x, baseline, rgb(0xFFFFFF));
		baseline += line_h;
	}
}

void PlayerScreen::draw_menu(Renderer &r) {
	r.push(W / 2, H / 2, 1.0f, menu_); // fades in and out as a whole
	r.rect(panel_x(), 0, panel_w(), H, theme::BASE_100.with_alpha(0.94f));
	r.text(fonts_.page_header, "Audio & subtitles", col_sub_x(), S(96), theme::BASE_CONTENT);
#if !defined(STREMIO_PS4)
	// A visible Close button on the panel, next to the clickable rows and tabs.
	const float panel_close_w = S(110);
	const float panel_close_x = panel_x() + panel_w() - S(48) - panel_close_w;
	r.rounded_rect(panel_close_x, S(58), panel_close_w, S(44), theme::radius_selector(),
			mix(theme::BASE_300, theme::PRIMARY, 0.25f));
	r.text(fonts_.body, "Close", panel_close_x + (panel_close_w - fonts_.body.measure("Close")) / 2, S(88), theme::BASE_CONTENT);
	ui::mouse_target(MOUSE_MENU_CLOSE, panel_close_x, S(58), panel_close_w, S(44));
#endif

	auto column = [&](int index, const char *title, float x, float w, float top,
						  const std::vector<std::pair<std::string, std::string>> &rows, int active) {
		const bool focused = menu_column_ == index;
		r.text(fonts_.section, title, x, list_top() - S(24), focused ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED);
		const Column &col = columns_[index];
		const float R = theme::radius_field();
		for (int i = 0; i < (int)rows.size(); i++) {
			const float y = top + i * (row_h() + row_gap()) - col.scroll;
			if (y + row_h() < top - S(4) || y > list_bottom()) continue;
			const float sel = (focused && i == col.selected) ? 1.0f : 0.0f;
			ui::begin_focus(r, x, y, w, row_h(), R, sel, 1.0f);
			r.rounded_rect(x, y, w, row_h(), R, mix(theme::BASE_200, theme::PRIMARY, 0.3f * sel));
			if (i == active) ui::status(r, x + S(26), y + row_h() / 2); // the track in use
			const float tx = x + S(46), tw = w - (tx - x) - S(16);
			const bool two_lines = !rows[i].second.empty();
			const float label_y = two_lines ? y + S(31) : y + row_h() / 2 + S(9);
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(rows[i].first, tw), tx, label_y, theme::BASE_CONTENT);
			if (two_lines) {
				r.text(fonts_.small, fonts_.small.ellipsize(rows[i].second, tw), tx, y + S(56), theme::BASE_CONTENT_MUTED);
			}
			r.pop();
#if !defined(STREMIO_PS4)
			ui::mouse_target((index == 0 ? MOUSE_MENU_SUB_BASE : MOUSE_MENU_AUDIO_BASE) + i, x, y, w, row_h());
#endif
		}
		if (rows.empty()) r.text(fonts_.body, "None in this video", x, top + S(30), theme::BASE_CONTENT_MUTED);
	};

	std::vector<std::pair<std::string, std::string>> subs, audio;
	int active_sub = -1, active_audio = -1; // -1: the one in use is in another tab
	for (int i = 0; i < (int)sub_rows_.size(); i++) {
		const SubtitleOption &o = sub_options_[sub_rows_[i]];
		subs.push_back({ o.label, o.detail });
		if (o.kind == sub_kind_ && (o.kind == SubtitleOption::OFF || o.id == sub_id_)) active_sub = i;
	}
	for (int i = 0; i < (int)audio_tracks_.size(); i++) {
		// "Spanish · Doblaje · 5.1 AC3": codec and channels on the second line.
		const std::string &label = audio_tracks_[i].label;
		const size_t dot = label.rfind(" \xC2\xB7 ");
		if (dot == std::string::npos) {
			audio.push_back({ label, "" });
		} else {
			audio.push_back({ label.substr(0, dot), label.substr(dot + 4) });
		}
		if (audio_tracks_[i].id == player_->audio_track()) active_audio = i;
	}
	column(0, "Subtitles", col_sub_x(), col_sub_w(), sub_list_top(), subs, active_sub);
	column(1, "Audio", col_audio_x(), col_audio_w(), list_top(), audio, active_audio);

	// Language tabs in their box over the subtitles column: the ones that fit,
	// widened to fill it, with "<" / ">" on the side of the others.
	int last = sub_tabs_first_;
	while (last + 1 < (int)sub_tabs_.size() &&
			sub_tabs_[last + 1].x + sub_tabs_[last + 1].w - sub_tabs_[sub_tabs_first_].x <= lang_tabs_w()) {
		last++;
	}
	const bool more_left = sub_tabs_first_ > 0, more_right = last + 1 < (int)sub_tabs_.size();
	if (!sub_tabs_.empty()) {
		r.rounded_rect(col_sub_x(), list_top(), col_sub_w(), lang_box_h(), theme::radius_selector(), theme::BASE_200);
		const int shown = last - sub_tabs_first_ + 1;
		const float used = sub_tabs_[last].x + sub_tabs_[last].w - sub_tabs_[sub_tabs_first_].x;
		const float extra = std::max(0.0f, lang_tabs_w() - used) / shown;
		float x = col_sub_x() + lang_box_pad();
		for (int i = sub_tabs_first_; i <= last; i++) {
			const LanguageTab &t = sub_tabs_[i];
			ui::chip(r, fonts_.small, t.label, x, list_top() + lang_box_pad(), t.w + extra, lang_tab_h(), i == sub_tab_, 0.0f, theme::BASE_200);
#if !defined(STREMIO_PS4)
			ui::mouse_target(MOUSE_MENU_TAB_BASE + i, x, list_top() + lang_box_pad(), t.w + extra, lang_tab_h());
#endif
			x += t.w + extra + lang_tab_gap();
		}
	}
	const float arrow_y = list_top() + lang_box_h() / 2 + fonts_.body.size() * 0.36f;
	if (more_left) r.text(fonts_.body, "<", col_sub_x() - S(10) - fonts_.body.measure("<"), arrow_y, theme::BASE_CONTENT_MUTED);
	if (more_right) r.text(fonts_.body, ">", col_sub_x() + col_sub_w() + S(10), arrow_y, theme::BASE_CONTENT_MUTED);

	std::vector<ui::Hint> hints = { { "\xC3\x97", "Select" }, { "\xE2\x97\x80 \xE2\x96\xB6", "Column" } };
	if (sub_tabs_.size() > 1) hints.push_back({ "L1/R1", "Language" });
	hints.push_back({ "\xE2\x97\x8B", "Close" });
	ui::hints(r, fonts_.small, hints, col_sub_x(), H - S(52));
	r.pop();
}

void PlayerScreen::draw(Renderer &r) {
	r.rect(0, 0, W, H, rgb(0x000000));

	// Video, in the chosen aspect ratio mode.
	const Texture &frame = player_->frame();
	float vx = 0, vy = 0, vw = W, vh = H;
	if (frame.valid()) {
		picture_rect(aspect_, frame, vx, vy, vw, vh);
		r.image_stretch(frame, vx, vy, vw, vh);
	}

	// Status in the middle.
	const VideoPlayer::State state = player_->state();
	std::string status;
	bool error = false;
	switch (state) {
		case VideoPlayer::OPENING: status = "Loading\xE2\x80\xA6"; break;
		case VideoPlayer::BUFFERING: status = "Buffering\xE2\x80\xA6"; break;
		case VideoPlayer::PAUSED: status = "Paused"; break;
		case VideoPlayer::FAILED:
			status = player_->error() +
					(args_.provider_id.empty()
							 ? "  \xC2\xB7  Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to choose another stream"
							 : "  \xC2\xB7  Press " + std::string(ui::prompt_name(ui::Prompt::Back)) + " to go back");
			error = true;
			break;
		default: break;
	}
	if (!recovery_error_.empty()) {
		status = recovery_error_;
		error = true;
	}

	if (frame.valid()) draw_subtitles(r, vx, vy, vw, vh);

	if (!status.empty() && menu_ < 0.5f) {
		Font &f = fonts_.card_title;
		const std::string shown = f.ellipsize(status, W - 240);
		r.text(f, shown, (W - f.measure(shown)) / 2, H / 2, error ? theme::ERROR : theme::BASE_CONTENT);
		// Torrents: peers and speed under "Loading…" / "Buffering…".
		const std::string detail = state == VideoPlayer::OPENING || state == VideoPlayer::BUFFERING ? player_->source_status() : "";
		if (!detail.empty()) {
			Font &b = fonts_.body;
			const std::string line = b.ellipsize(detail, W - 240);
			r.text(b, line, (W - b.measure(line)) / 2, H / 2 + S(48), theme::BASE_CONTENT_MUTED);
		}
		if (error) {
			Font &b = fonts_.small;
			const std::string hint = "Press " + std::string(ui::prompt_name(ui::Prompt::Triangle)) +
					" to export sanitized diagnostics";
			r.text(b, hint, (W - b.measure(hint)) / 2, H / 2 + S(96), theme::BASE_CONTENT_MUTED);
		}
	}

	// Bottom overlay: title, progress, times, hints.
	if (overlay_ > 0.01f && state != VideoPlayer::FAILED && recovery_error_.empty() && menu_ < 0.99f) {
		r.push(W / 2, H / 2, 1.0f, overlay_ * (1.0f - menu_));
		r.vertical_fade(0, H - S(330), W, S(330), rgb(0x000000), 0.0f, 0.85f);
		const float x = 120, right = W - 120;
		const float y = H - S(150);
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(args_.title, right - x), x, y, theme::BASE_CONTENT);
		if (!args_.subtitle.empty()) r.text(fonts_.body, args_.subtitle, x, y + S(36), theme::BASE_CONTENT_MUTED);
		const double duration = player_->duration();
		const double position = pending_seek_ >= 0 ? pending_seek_ : player_->position();
		const float bar_y = H - S(72);
		ui::progress(r, x, bar_y, right - x, S(8), duration > 0 ? (float)(position / duration) : 0.0f);
#if defined(_WIN32)
		// The bar the pointer can click and drag, kept from where it is drawn.
		bar_x_ = x;
		bar_y_ = bar_y;
		bar_w_ = right - x;
#endif
		const float ty = bar_y + S(42);
		r.text(fonts_.body, format_time(position), x, ty, theme::BASE_CONTENT);
		const std::string total = format_time(duration);
		r.text(fonts_.body, total, right - fonts_.body.measure(total), ty, theme::BASE_CONTENT);
		// 2.0.6: on a PC the stats page sits on a real key, I, not on the pad's
		// right stick, so a keyboard never reads a pad button name.
#if defined(STREMIO_PS4)
		const std::vector<ui::Hint> hints = { { "\xC3\x97", "Play / Pause" }, { "\xE2\x97\x80 \xE2\x96\xB6", "Seek" },
				{ "Options", "Audio & subtitles" }, { "\xE2\x96\xB3", "Aspect ratio" }, { "R3", "Stats" },
				{ "\xE2\x97\x8B", "Back" } };
		ui::hints(r, fonts_.small, hints, (W - ui::hints_width(fonts_.small, hints)) / 2, ty);
#else
		// 2.0.10: clickable HUD chips for the pointer. If the full row does not fit
		// (high interface scale, small window) a shorter set is drawn instead of
		// a row clipped off both sides. Each chip keeps its action in hud_actions_.
		std::vector<ui::Hint> hint_buttons = { { "\xC3\x97", "Play / Pause" }, { "\xE2\x97\x80 \xE2\x96\xB6", "Seek" },
				{ "Options", "Audio & subtitles" }, { "\xE2\x96\xB3", "Aspect ratio" }, { "I", "Stats" },
				{ "\xE2\x97\x8B", "Back" } };
		hud_actions_ = { 0, 1, 2, 3, 4, 5 };
		if (ui::hint_buttons_width(fonts_.small, hint_buttons) > W - S(48)) {
			hint_buttons = { { "\xC3\x97", "Pause" }, { "Options", "Audio" }, { "\xE2\x96\xB3", "Aspect" },
					{ "I", "Stats" }, { "\xE2\x97\x8B", "Back" } };
			hud_actions_ = { 0, 2, 3, 4, 5 };
		}
		const float hint_x = (W - ui::hint_buttons_width(fonts_.small, hint_buttons)) / 2;
		ui::hint_buttons(r, fonts_.small, hint_buttons, hint_x, ty, MOUSE_HUD_HINT_BASE, hint_hover_);
#endif
		r.pop();
	}

	if (menu_ > 0.01f) draw_menu(r);
	if (show_stats_) draw_stats(r);

	toast_.draw(r, fonts_.body, W / 2, S(40));
}
