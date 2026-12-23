// Full-screen video player. Controls: Cross play/pause, Left/Right seek 10 s
// (presses add up), Up opens Audio & subtitles (L1 / R1 there switch the
// subtitle language tab), Down shows the controls, Triangle cycles the
// aspect ratio (Fit, Fill, Stretch, 16:9, 4:3, 21:9), Circle back. Watch
// progress is reported to Stremio (stremio-core's player rules) so it
// resumes everywhere.
//
// Subtitles come from the video itself (embedded tracks, drawn by the
// backend's cues) or from subtitle add-ons (SRT/VTT, parsed here). The
// chosen subtitle and audio languages are remembered for the next video.
#pragma once

#include "../core/models.h"
#include "../core/subtitles.h"
#include "../net/images.h"
#include "../video/video_player.h"
#include "../video/video_watchdog.h"
#include "components.h"
#include "screen.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class PlayerScreen : public Screen {
public:
	struct Args {
		StreamItem stream;
		std::vector<StreamItem> fallback;
		// Parallel to `fallback` for provider playback: the copy id and the
		// method progress must report after switching. Empty for Stremio.
		std::vector<std::string> fallback_media_source_ids, fallback_play_methods;
		std::string meta_id, type, video_id, title, subtitle;
		bool has_meta = false;
		MetaItem meta;
		// Native provider playback: progress is reported to this connection,
		// never to Stremio. Empty provider_id means a Stremio stream.
		std::string provider_id, provider_item_id, media_source_id;
		// What the server actually sends (DirectPlay or a DirectStream remux),
		// reported back so progress is labelled truthfully.
		std::string media_play_method = "DirectPlay";
		double resume_seconds = 0;
		// The show this video belongs to, when it is an episode. Autoplay at
		// the end uses it to continue with the next episode's best source.
		std::string series_id, series_name;
		// The show's shared Stremio meta id, when the card had one. Autoplay uses
		// it to reopen the universal details screen, so the next episode can play
		// from any provider instead of only the one that just finished.
		std::string series_meta_id;
		int season = -1, episode = -1;
		// Called when every copy of this provider's item has failed. The caller
		// may open the next provider's copy; this screen has already been popped,
		// so the callback must not capture it.
		std::function<void()> on_exhausted;
	};
	PlayerScreen(Fonts &fonts, Navigator &nav, const Args &args);
	~PlayerScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if defined(_WIN32)
	// 2.0.6: the pointer works here too. Moving it brings the controls back, a
	// click on the picture plays or pauses, and the bar can be clicked and
	// dragged to seek (no keyboard needed).
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_down(int target, float x, float y) override;
	void mouse_drag(int target, float x, float y) override;
	void mouse_up(int target, float x, float y) override;
#endif
	// True while playback is paused, not buffering or ending. The screensaver
	// may start over a paused video when the owner enabled "While paused".
	screensaver::Activity saver_activity() const override {
		return paused() && !advancing_ ? screensaver::Activity::Paused : screensaver::Activity::Busy;
	}
	bool paused() const { return recovery_error_.empty() && player_ && player_->state() == VideoPlayer::PAUSED; }

private:
	// One row of the subtitles column.
	struct SubtitleOption {
		enum Kind { OFF, EMBEDDED, ADDON } kind = OFF;
		int id = -1;          // embedded: track id; add-on: index into addon_subs_
		std::string lang;     // ISO code
		std::string label, detail;
	};
	// A language tab above the subtitles column (L1 / R1): the column lists
	// "Off" and that language's subtitles only.
	struct LanguageTab {
		std::string name, label; // "Arabic", "Arabic (3)"
		float x = 0, w = 0;      // position in the scrolling row
	};
	struct Column {
		int selected = 0;
		float scroll = 0;
	};

	void open_source(double resume);
	bool try_fallback(bool force = false, const char *why = "");
	bool exhaust_provider();
	void queue_seek(double step);
	void exit();
	// Continues a series at the end of an episode. Returns false when this
	// video has no successor, so the caller can close normally.
	bool advance();
	void stop_session();
	void show_overlay();
	void report_time(int64_t time_ms, int64_t duration_ms, bool paused);
	void report_stop();
	void export_diagnostics(const char *message);

	void rebuild_subtitle_options();
	void show_language_tab(int tab);
	void open_menu();
	void choose_subtitle(const SubtitleOption &option, bool remember);
	void choose_audio(int track, bool remember);
	void auto_select();
	void update_menu(uint32_t pressed);
#if defined(_WIN32)
	// Seeks to a fraction of the video, the way the bar shows it.
	void seek_to(float fraction);
#endif
	void draw_subtitles(Renderer &r, float vx, float vy, float vw, float vh);
	void draw_menu(Renderer &r);
	void refresh_stats();
	void draw_stats(Renderer &r);
	void export_playback_report();

	Fonts &fonts_;
	Navigator &nav_;
	Args args_;
	// Declared before the player so it begins playback mode before any frame
	// texture exists and ends it only after the player has been destroyed.
	images::PlaybackLease playback_lease_;
	std::unique_ptr<VideoPlayer> player_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0); // guards async callbacks
	double pending_seek_ = -1; // target while Left/Right presses are still coming
	double seek_timer_ = 0;
	double report_timer_ = 0;
	float overlay_ = 1;          // overlay opacity
	bool show_stats_ = false;
	double next_stats_ = 0;
	int stats_page_ = 0;
	video::PlaybackStats stats_;
	int buffering_events_ = 0, starvation_events_ = 0, state_changes_ = 0;
	double buffering_seconds_ = 0, buffering_started_ = 0;
	bool buffering_active_ = false;
	double overlay_timer_ = 0;
	// Seconds a stream has been playing with at most one frame and a stopped
	// clock: the shape a stalled server transcode makes.
	double stall_at_start_ = 0;
	// 2.0.10: mid-play progress watchdog. When the clock stops advancing for
	// 15 s while the player says it is playing, the source is treated as
	// stalled and the next source is tried.
	double progress_pos_ = -1, stalled_progress_ = 0;
	// Seconds spent in OPENING: a dead HLS URL can stay there with no error.
	double opening_time_ = 0;
	bool session_ = false;
	double state_since_ = 0, resume_ = 0;
	size_t next_fallback_ = 0;
	bool outcome_recorded_ = false;
	bool advancing_ = false, leaving_ = false;
	double advance_deadline_ = 0;
	std::function<void()> advance_timeout_;
	bool exhausted_ = false;
	bool hardware_ = VideoPlayer::hardware_selected();
	smart::History history_;
	VideoPlayer::State last_state_ = VideoPlayer::IDLE;
	ui::Toast toast_;
	int aspect_ = 0; // index into the aspect ratio modes (player_screen.cpp)

	// Tracks and subtitles.
	std::vector<SubtitleItem> addon_subs_;
	std::vector<SubtitleOption> sub_options_;
	std::vector<LanguageTab> sub_tabs_;
	int sub_tab_ = 0;
	int sub_tabs_first_ = 0;    // first tab shown in the row
	std::vector<int> sub_rows_; // sub_options_ listed in the current tab
	std::vector<VideoPlayer::Track> audio_tracks_;
	SubtitleOption::Kind sub_kind_ = SubtitleOption::OFF;
	int sub_id_ = -1;                 // embedded track id or add-on index
	std::vector<SubtitleCue> addon_cues_;
	int addon_cues_for_ = -1;         // add-on index the cues belong to
	bool user_chose_subtitles_ = false, user_chose_audio_ = false;
	bool audio_auto_done_ = false;
	std::string pref_sub_lang_, pref_audio_lang_; // "" = none, "off" = subtitles off

	// A stream that reports video but never presents a frame is the black-screen
	// failure mode; this stops it instead of letting audio run indefinitely.
	video::AudioOnlyWatchdog video_watchdog_;
	std::string recovery_error_;
	smart::Format playback_format_;
	bool playback_format_known_ = false;
	double format_probe_at_ = 0; // retry AvPlayer metadata without a per-frame copy
	bool format_recorded_ = false;


#if defined(_WIN32)
	// The progress bar's rectangle, kept from the last draw so a click or a
	// drag on it seeks. bar_drag_ is true from the press to the release.
	float bar_x_ = 0, bar_y_ = 0, bar_w_ = 0;
	bool bar_drag_ = false;
	float last_pointer_x_ = -1, last_pointer_y_ = -1;
#endif
#if !defined(STREMIO_PS4)
	int hint_hover_ = -1; // HUD hint chip under the pointer
	std::vector<int> hud_actions_; // action each drawn HUD hint chip runs
#endif

	// The Audio & subtitles panel.
	bool menu_open_ = false;
	float menu_ = 0; // panel opacity
	int menu_column_ = 0; // 0 subtitles, 1 audio
	Column columns_[2];
};
