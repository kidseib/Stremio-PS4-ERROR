#include "player_screen.h"

#include "../core/diagnostics.h"

#include "../core/charset.h"
#include "../core/languages.h"
#include "../core/stremio.h"
#include "../providers/provider_client.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../net/http.h"
#include "../net/images.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace {

using theme::S;

const float W = 1920, H = 1080;
const int MOUSE_PICTURE = 1;
const int MOUSE_PROGRESS = 2;
const int MOUSE_RETRY = 3; // "Another stream", shown after a stream never started
float progress_x() {
#if defined(STREMIO_PS4)
	return 120;
#else
	return std::max(120.0f, tabs::rail_width() + S(20));
#endif
}
float progress_w() { return W - 120 - progress_x(); }
const double SEEK_STEP = 10.0;
const double SEEK_APPLY_DELAY = 0.6; // wait for more presses before seeking
const double OVERLAY_HIDE = 4.0;
// A source that delivers no data at all for this long is not going to start.
const double DATA_WAIT = 20.0;
// An empty subtitle answer is often a dropped connection: retry once, briefly.
const double SUBTITLE_RETRY_DELAY = 1.5;
const double REPORT_EVERY = 1.0;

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
			provider_client::report_progress(*connection, args_.provider_item_id, args_.media_source_id,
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

#if !defined(STREMIO_PS4)
void PlayerScreen::mouse_hover(int target) {
	retry_hover_ = target == MOUSE_RETRY;
	if (target >= 0) show_overlay(); // moving the pointer wakes the controls, as on desktop players
	if (target >= ui::MOUSE_HINTS + 100 && target < ui::MOUSE_HINTS + 105) {
		hint_hover_ = target - (ui::MOUSE_HINTS + 100);
		return;
	}
	hint_hover_ = -1;
	hover_tab_ = -1;
	if (target >= 2000) {
		const int i = target - 2000;
		if (i >= 0 && i < (int)audio_tracks_.size()) {
			menu_column_ = 1;
			columns_[1].selected = i;
		}
	} else if (target >= 1000) {
		const int i = target - 1000;
		if (i >= 0 && i < (int)sub_rows_.size()) {
			menu_column_ = 0;
			columns_[0].selected = i;
		}
	} else if (target >= 100) {
		const int i = target - 100;
		if (i >= 0 && i < (int)sub_tabs_.size()) {
			hover_tab_ = i;
			menu_column_ = 0;
		}
	}
}

bool PlayerScreen::mouse_click(int target) {
	if (target == MOUSE_RETRY) {
		hint_press_ |= platform::BUTTON_ACCEPT; // the button is the key
		return false;
	}
	// The controls row: Play / Pause, Seek, Audio & subtitles, Aspect ratio,
	// Back. A click is the same key press, so the pad path stays untouched.
	if (target >= ui::MOUSE_HINTS + 100 && target < ui::MOUSE_HINTS + 105) {
		static const uint32_t keys[5] = { platform::BUTTON_ACCEPT, platform::BUTTON_RIGHT, platform::BUTTON_UP,
			platform::BUTTON_DOWN, platform::BUTTON_BACK };
		hint_press_ |= keys[target - (ui::MOUSE_HINTS + 100)];
		return false;
	}
	if (target == MOUSE_PROGRESS) return false; // the press starts a scrub, not play/pause
	if (target == MOUSE_PICTURE) return !menu_open_; // Select: play / pause (not while the panel is open)
	if (target >= 1000) {
		mouse_hover(target);
		return true; // Select: choose this track
	}
	if (target >= 100) {
		const int i = target - 100;
		if (i >= 0 && i < (int)sub_tabs_.size()) {
			show_language_tab(i);
			hover_tab_ = i;
			menu_column_ = 0;
			columns_[0].selected = 0;
		}
		return false; // language tabs switch directly, not through Select
	}
	return false;
}

double PlayerScreen::time_at_x(float x) const {
	const double duration = player_ ? player_->duration() : 0.0;
	if (duration <= 0) return 0;
	const double ratio = std::clamp((double)(x - progress_x()) / progress_w(), 0.0, 1.0);
	return ratio * duration;
}

void PlayerScreen::mouse_down(int target, float x, float y) {
	(void)y;
	if (target != MOUSE_PROGRESS || !player_ || player_->duration() <= 0) return;
	scrubbing_ = true;
	scrub_x_ = x;
	scrub_time_ = time_at_x(x);
	show_overlay();
}

void PlayerScreen::mouse_drag(int target, float x, float y) {
	(void)target;
	(void)y;
	if (!scrubbing_) return;
	scrub_x_ = x;
	scrub_time_ = time_at_x(x);
}

void PlayerScreen::mouse_up(int, float, float) {
	if (!scrubbing_) return;
	scrubbing_ = false;
	pending_seek_ = -1;
	if (!player_ || player_->duration() <= 0) return;
	player_->seek(scrub_time_);
	if (args_.provider_id.empty()) {
		stremio().player_seeked((int64_t)(scrub_time_ * 1000), (int64_t)(player_->duration() * 1000));
	} else {
		report_time((int64_t)(scrub_time_ * 1000), (int64_t)(player_->duration() * 1000),
				player_->state() == VideoPlayer::PAUSED);
	}
	show_overlay();
}

void PlayerScreen::mouse_wheel(float delta) {
	if (!menu_open_ || delta == 0) return;
	const int count = menu_column_ == 0 ? (int)sub_rows_.size() : (int)audio_tracks_.size();
	if (count <= 0) return;
	Column &col = columns_[menu_column_];
	const float top = menu_column_ == 0 ? sub_list_top() : list_top();
	const float view = list_bottom() - top;
	const float content_h = count * (row_h() + row_gap()) - row_gap();
	// Same rule as the show page: the offset is a position in the list, so the
	// wheel can travel the whole list in both directions.
	const float max_scroll = std::max(0.0f, content_h - view);
	const float total = std::clamp(col.scroll + col.wheel - delta * S(90), 0.0f, max_scroll);
	col.wheel = total - col.scroll;
}
#endif

void PlayerScreen::open_source(double resume) {
	scrubbing_ = false;
	state_since_ = platform::now();
	last_state_ = VideoPlayer::IDLE;
	outcome_recorded_ = false;
	video_watchdog_.reset();
	recovery_error_.clear();
	stalled_since_ = 0;
	stalled_ = false;
	retry_sub_index_ = -1;
#if defined(PRISM_NO_TORRENT)
	// A magnet link or a bare info-hash is not a file FFmpeg can open. Say so
	// in words, and move to the next ranked stream if there is one, instead of
	// showing FFmpeg's "Protocol not found".
	if (args_.stream.source == StreamItem::TORRENT) {
		platform::log("player: torrent stream refused (no torrent engine in this build)");
		if (try_fallback(true)) return;
		recovery_error_ = "This stream needs the torrent engine, which the Windows build does not have yet. " +
				(std::string("Press ") + ui::prompt_name(ui::Prompt::Back) + " to choose another stream.");
		return;
	}
#endif
	playback_format_ = {};
	playback_format_known_ = false;
	format_probe_at_ = 0;
	format_recorded_ = false;
	diagnostics::record(diagnostics::Event::PlaybackStart, static_cast<int>(args_.stream.source),
			hardware_, static_cast<int>(args_.stream.request_headers.size()));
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

bool PlayerScreen::try_fallback(bool force) {
	if (next_fallback_ >= args_.fallback.size() || (!force && !player_->can_retry())) return false;
	resume_ = std::max(resume_, player_->position());
	args_.stream = args_.fallback[next_fallback_++];
	// An in-flight subtitle reply for the old source must not update this one.
	alive_ = std::make_shared<int>(0);
	addon_subs_.clear();
	audio_tracks_.clear();
	sub_kind_ = SubtitleOption::OFF;
	sub_id_ = -1;
	audio_auto_done_ = false;
	user_chose_audio_ = false;
	pending_seek_ = -1;
	retry_sub_index_ = -1;
	player_.reset();
	player_ = VideoPlayer::create();
	rebuild_subtitle_options();
	open_source(resume_);
	toast_.show("Trying an alternate stream");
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

void PlayerScreen::exit() {
	if (session_) {
		session_ = false;
		stremio().player_stop();
	}
	report_stop();
	nav_.pop();
}

// Provider progress: the same throttle as Stremio's, but scoped to the
// connection and item that were actually played.
void PlayerScreen::report_time(int64_t time_ms, int64_t duration_ms, bool paused) {
	if (args_.provider_id.empty()) {
		stremio().player_time_changed(time_ms, duration_ms);
		return;
	}
	if (const providers::Connection *connection = providers::store().find(args_.provider_id)) {
		provider_client::report_progress(*connection, args_.provider_item_id, args_.media_source_id, time_ms, paused,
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
		provider_client::report_progress(*connection, args_.provider_item_id, args_.media_source_id,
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
	if (remember) toast_.show("Loading subtitles\xE2\x80\xA6");
	retry_sub_index_ = -1;
	fetch_subtitle(option.id, 1);
}

// One subtitle file. `attempt` 1 logs its failure and schedules the single
// automatic retry; attempt 2 shows the error to the owner. Both attempts are
// logged, so a flaky add-on is visible in the log without a retry loop.
void PlayerScreen::fetch_subtitle(int index, int attempt) {
	if (index < 0 || index >= (int)addon_subs_.size()) return;
	const SubtitleItem item = addon_subs_[index];
	std::weak_ptr<int> alive = alive_;
	http::get(item.url, [this, alive, index, attempt, lang = item.lang](http::Response &res) {
		if (alive.expired() || sub_kind_ != SubtitleOption::ADDON || sub_id_ != index) return;
		std::vector<SubtitleCue> cues;
		// Files in legacy encodings (Windows-1256 Arabic, GBK Chinese...)
		// are decoded by the subtitle's language.
		if (!res.ok() || !parse_subtitles(to_utf8(res.body, lang), cues)) {
			platform::log("player: subtitles failed (attempt %d: %s, HTTP %d)", attempt, res.error.c_str(), res.status);
			if (attempt == 1) {
				// An empty answer is usually a dropped connection, and the same request
				// answers the second time. Wait a moment so the server can recover.
				retry_sub_index_ = index;
				retry_sub_at_ = platform::now() + SUBTITLE_RETRY_DELAY;
				return;
			}
			toast_.show("Couldn't load these subtitles", true);
			return;
		}
		retry_sub_index_ = -1;
		addon_cues_.swap(cues);
		addon_cues_for_ = index;
		toast_.hide();
		platform::log("player: %zu subtitle cues%s", addon_cues_.size(), attempt > 1 ? " (second attempt)" : "");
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
	if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) col.wheel = 0;
	if (pressed & platform::BUTTON_UP) col.selected = std::max(0, col.selected - 1);
	if (pressed & platform::BUTTON_DOWN) col.selected = std::min(count[menu_column_] - 1, col.selected + 1);
	if ((pressed & platform::BUTTON_LEFT) && menu_column_ == 1) menu_column_ = 0;
	if ((pressed & platform::BUTTON_RIGHT) && menu_column_ == 0 && count[1] > 0) menu_column_ = 1;
	if (pressed & platform::BUTTON_ACCEPT) {
		if (menu_column_ == 0 && col.selected < count[0]) {
			choose_subtitle(sub_options_[sub_rows_[col.selected]], true);
		} else if (menu_column_ == 1 && col.selected < count[1]) {
			choose_audio(audio_tracks_[col.selected].id, true);
		}
	}
	if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) menu_open_ = false;
}

// --- Frame ---------------------------------------------------------------------------

void PlayerScreen::update(double dt, uint32_t pressed) {
	pressed |= hint_press_;
	hint_press_ = 0;
	player_->update();
	const VideoPlayer::State state = player_->state();
	if (retry_sub_index_ >= 0 && platform::now() >= retry_sub_at_) {
		const int index = retry_sub_index_;
		retry_sub_index_ = -1;
		fetch_subtitle(index, 2);
	}
	if (pressed & platform::BUTTON_SQUARE && !menu_open_) {
		show_stats_ = !show_stats_;
		next_stats_ = 0;
	}
	if (show_stats_ && platform::now() >= next_stats_) {
		next_stats_ = platform::now() + 1;
		stats_text_ = std::string(hardware_ ? "AvPlayer" : "FFmpeg") + "   " +
				std::to_string(playback_format_.height) + "p   " + std::to_string(player_->presented_frames()) +
				" presented   " + std::to_string((int)player_->position()) + " s";
	}
	if (state != last_state_) {
		const double now = platform::now();
		diagnostics::record(diagnostics::Event::PlaybackState, static_cast<int>(state),
				static_cast<int>(last_state_), static_cast<int>((now - state_since_) * 1000));
		state_since_ = now;
		platform::log("player: state %d", static_cast<int>(state));
		last_state_ = state;
		if (state == VideoPlayer::FAILED) {
			history_.record(args_.stream, hardware_, false, player_->detected_format());
			outcome_recorded_ = true;
		}
		if (state == VideoPlayer::OPENING) notice_shown_ = false;
		if (state == VideoPlayer::PLAYING && !notice_shown_) {
			notice_shown_ = true;
			const std::string notice = player_->notice();
			if (!notice.empty()) toast_.show(notice, true);
		}
		if (state == VideoPlayer::PAUSED) show_overlay();
		if (state == VideoPlayer::ENDED) {
			const int64_t d = (int64_t)(player_->duration() * 1000);
			report_time(d, d, false);
			exit();
			return;
		}
	}
	if (state == VideoPlayer::FAILED && !(pressed & platform::BUTTON_BACK) && try_fallback()) return;

	// A source that never delivers anything keeps the screen on
	// "Loading… 0.0 MB/s" for ever; a torrent that no one shares is the usual
	// cause. No frame, no position and no duration for DATA_WAIT seconds means
	// it is not going to start: say so, and offer the next stream.
	if (recovery_error_.empty() && (state == VideoPlayer::OPENING || state == VideoPlayer::BUFFERING) &&
			player_->presented_frames() == 0 && player_->position() <= 0.0 && player_->duration() <= 0.0) {
		if (stalled_since_ <= 0) {
			stalled_since_ = platform::now();
		} else if (platform::now() - stalled_since_ >= DATA_WAIT) {
			const int waited = static_cast<int>(platform::now() - stalled_since_);
			platform::log("playback: no data for %d s on source %d; offering another stream", waited,
					static_cast<int>(args_.stream.source));
			player_->pause();
			history_.record(args_.stream, hardware_, false, player_->detected_format());
			outcome_recorded_ = true;
			if (try_fallback(true)) return;
			stalled_ = true;
			recovery_error_ = args_.provider_id.empty()
					? std::string("This stream has no one sharing it. Try another?")
					: std::string("This stream did not start. Press ") + ui::prompt_name(ui::Prompt::Back) + " to go back.";
		}
	} else {
		stalled_since_ = 0;
	}

	// Audio can run normally while the video decoder produces no frame at all,
	// or stops producing after a first frame. That is the 1.8.5 black-picture
	// shape; PLAYING, a valid texture, and a successful open are not evidence
	// enough. Bound the wait, stop the audio, record numbers, and try the next
	// ranked source if there is one. BUFFERING is included because a backend
	// can keep its audio clock moving in that state; the watchdog itself waits
	// for the clock to progress and resets if it stops.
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
			if (try_fallback(true)) return;
			recovery_error_ = "The stream reports " + (format.video.empty() ? std::string("a video") : format.video) +
					" video, but no new video frame was presented for " + std::to_string(waited) +
					" s. Audio was stopped. " +
					(args_.provider_id.empty()
							? "Press " + ui::prompt_name(ui::Prompt::Back) + " to choose another stream."
							: "Press " + ui::prompt_name(ui::Prompt::Back) + " to go back.");
		}
	} else if (recovery_error_.empty()) {
		video_watchdog_.reset(); // pause/opening: wait the full timeout again
	}
	if (!recovery_error_.empty()) {
		if (pressed & platform::BUTTON_BACK) {
			exit();
			return;
		}
		if (stalled_ && (pressed & platform::BUTTON_ACCEPT)) {
			// The "Another stream" button: the next ranked source, and when the
			// list is used up, back to the list to pick by hand.
			stalled_ = false;
			if (!try_fallback(true)) exit();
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

	if (menu_open_) {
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
	const bool keep = state != VideoPlayer::PLAYING || pending_seek_ >= 0 || menu_open_ || scrubbing_;
	if (!keep) overlay_timer_ -= dt;
	const float target = (keep || overlay_timer_ > 0) ? 1.0f : 0.0f;
	overlay_ += (target - overlay_) * std::min(1.0f, (float)dt * 8.0f);
	menu_ += ((menu_open_ ? 1.0f : 0.0f) - menu_) * std::min(1.0f, (float)dt * 10.0f);
	for (int i = 0; i < 2; i++) {
		const float top = i == 0 ? sub_list_top() : list_top();
		const int count = i == 0 ? (int)sub_rows_.size() : (int)audio_tracks_.size();
		const float view = list_bottom() - top;
		columns_[i].scroll = ui::follow(columns_[i].scroll, columns_[i].selected * (row_h() + row_gap()), row_h(), view, dt);
		const float content_h = count > 0 ? count * (row_h() + row_gap()) - row_gap() : 0;
		columns_[i].wheel = std::clamp(columns_[i].scroll + columns_[i].wheel, 0.0f, std::max(0.0f, content_h - view)) -
				columns_[i].scroll;
	}
	toast_.update(dt);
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

	auto column = [&](int index, const char *title, float x, float w, float top,
						  const std::vector<std::pair<std::string, std::string>> &rows, int active) {
		const bool focused = menu_column_ == index;
		r.text(fonts_.section, title, x, list_top() - S(24), focused ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED);
		const Column &col = columns_[index];
		const float R = theme::radius_field();
		for (int i = 0; i < (int)rows.size(); i++) {
			const float y = top + i * (row_h() + row_gap()) - col.scroll - col.wheel;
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
			ui::mouse_target((index == 0 ? 1000 : 2000) + i, x, y, w, row_h());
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
			ui::chip(r, fonts_.small, t.label, x, list_top() + lang_box_pad(), t.w + extra, lang_tab_h(), i == sub_tab_,
					i == hover_tab_ ? 1.0f : 0.0f, theme::BASE_200);
#if !defined(STREMIO_PS4)
			ui::mouse_target(100 + i, x, list_top() + lang_box_pad(), t.w + extra, lang_tab_h());
#endif
			x += t.w + extra + lang_tab_gap();
		}
	}
	const float arrow_y = list_top() + lang_box_h() / 2 + fonts_.body.size() * 0.36f;
	if (more_left) r.text(fonts_.body, "<", col_sub_x() - S(10) - fonts_.body.measure("<"), arrow_y, theme::BASE_CONTENT_MUTED);
	if (more_right) r.text(fonts_.body, ">", col_sub_x() + col_sub_w() + S(10), arrow_y, theme::BASE_CONTENT_MUTED);

	std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Select" },
		{ ui::Prompt::LeftRight, "Column" } };
	if (sub_tabs_.size() > 1) hints.push_back({ ui::Prompt::Shoulders, "Language" });
	hints.push_back({ ui::Prompt::Back, "Close" });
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
#if !defined(STREMIO_PS4)
	// With the panel closed, a click anywhere on the picture is Select:
	// play/pause and show the overlay. The menu's own rows sit on top.
	if (menu_ < 0.5f) ui::mouse_target(MOUSE_PICTURE, 0, 0, W, H);
#endif

	if (show_stats_) {
		r.rect(S(24), S(24), fonts_.small.measure(stats_text_) + S(32), S(56), rgb(0x000000));
		r.text(fonts_.small, stats_text_, S(40), S(62), rgb(0xFFFFFF));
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
							? "  \xC2\xB7  Press " + ui::prompt_name(ui::Prompt::Back) + " to choose another stream"
							: "  \xC2\xB7  Press " + ui::prompt_name(ui::Prompt::Back) + " to go back");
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
		// Torrents: peers and speed under "Loading…" / "Buffering…". Never under
		// an explanation: a stopped stream must not keep showing "0.0 MB/s".
		const std::string detail = recovery_error_.empty() &&
						(state == VideoPlayer::OPENING || state == VideoPlayer::BUFFERING)
				? player_->source_status()
				: std::string();
		if (!detail.empty()) {
			Font &b = fonts_.body;
			const std::string line = b.ellipsize(detail, W - 240);
			r.text(b, line, (W - b.measure(line)) / 2, H / 2 + S(48), theme::BASE_CONTENT_MUTED);
		}
		if (stalled_) {
			// A real button, not a sentence: it runs the same Accept path, so a
			// click and Enter do exactly the same thing.
			Font &b = fonts_.body;
			const std::string label = ui::prompt_name(ui::Prompt::Accept) + "  Another stream";
			const float bw = b.measure(label) + S(56), bh = S(64);
			const float bx = (W - bw) / 2, by = H / 2 + S(80);
			r.rounded_rect(bx, by, bw, bh, S(10), retry_hover_ ? theme::PRIMARY : theme::BASE_300);
			r.text(b, label, (W - b.measure(label)) / 2, by + S(18),
					retry_hover_ ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);
			ui::mouse_target(MOUSE_RETRY, bx, by, bw, bh);
		} else if (error) {
			Font &b = fonts_.small;
			const std::string hint = "Press " + ui::prompt_name(ui::Prompt::Triangle) +
					" to export sanitized diagnostics";
			r.text(b, hint, (W - b.measure(hint)) / 2, H / 2 + S(96), theme::BASE_CONTENT_MUTED);
		}
	}

	// Bottom overlay: title, progress, times, hints.
	if (overlay_ > 0.01f && state != VideoPlayer::FAILED && recovery_error_.empty() && menu_ < 0.99f) {
		r.push(W / 2, H / 2, 1.0f, overlay_ * (1.0f - menu_));
		r.vertical_fade(0, H - S(330), W, S(330), rgb(0x000000), 0.0f, 0.85f);
		const float x = progress_x(), right = W - 120;
		const float y = H - S(150);
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(args_.title, right - x), x, y, theme::BASE_CONTENT);
		if (!args_.subtitle.empty()) r.text(fonts_.body, args_.subtitle, x, y + S(36), theme::BASE_CONTENT_MUTED);
		const double duration = player_->duration();
		const double position = scrubbing_ ? scrub_time_ : pending_seek_ >= 0 ? pending_seek_ : player_->position();
		const float bar_y = H - S(72);
		ui::progress(r, x, bar_y, right - x, S(8), duration > 0 ? (float)(position / duration) : 0.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(MOUSE_PROGRESS, x, bar_y - S(18), right - x, S(44));
#endif
		if (scrubbing_) {
			const std::string at = format_time(scrub_time_);
			const float bw = fonts_.small.measure(at) + S(24);
			const float bx = std::clamp(scrub_x_ - bw / 2, x, right - bw);
			r.rounded_rect(bx, bar_y - S(54), bw, S(34), S(8), theme::BASE_200);
			r.text(fonts_.small, at, bx + S(12), bar_y - S(31), theme::BASE_CONTENT);
		}
		const float ty = bar_y + S(42);
		r.text(fonts_.body, format_time(position), x, ty, theme::BASE_CONTENT);
		const std::string total = format_time(duration);
		r.text(fonts_.body, total, right - fonts_.body.measure(total), ty, theme::BASE_CONTENT);
		// Space is the pause key a PC user reaches for; the pad shows A / Cross
		// for the same action, and a click on the chip does it too.
		const std::vector<ui::Hint> hints = { { ui::Prompt::Space, "Play / Pause" },
			{ ui::Prompt::LeftRight, "Seek" }, { ui::Prompt::Up, "Audio & subtitles" },
			{ ui::Prompt::Down, "Aspect ratio" }, { ui::Prompt::Back, "Back" } };
		ui::hint_buttons(r, fonts_.small, hints, (W - ui::hint_buttons_width(fonts_.small, hints)) / 2, ty,
				ui::MOUSE_HINTS + 100, hint_hover_);
		r.pop();
	}

	if (menu_ > 0.01f) draw_menu(r);

	toast_.draw(r, fonts_.body, W / 2, S(40));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(progress_x());
#endif
}
