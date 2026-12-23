// Details for one title: a full-bleed cinematic backdrop, the synopsis, the
// Play Best / All Sources actions, the episode list (series) and the ranked
// streams for the selected video from all add-ons. Picking a stream opens the
// player (stremio-core MetaDetails).
#pragma once

#include "../core/models.h"
#include "../core/stream_selection.h"
#include "card.h"
#include "components.h"
#include "screen.h"

#include <memory>
#include <string>
#include <vector>

class DetailsScreen : public Screen {
public:
	struct Target {
		std::string meta_id, type, name, poster, release_info, overview;
		std::vector<std::string> images, image_headers;
		// An episode to open directly (autoplay after the previous one).
		std::string video_id;
		// A server-only episode card has no Stremio video id; these carry the
		// requested episode so the shared resolver can find it on every server.
		int season = -1, episode = -1;
		// The card's own server copy, when it came from a provider. It is
		// fetched by id so a title with no id or year still opens here.
		std::string provider_id, item_id;
		bool play_best = false; // start the best compatible source once streams arrive
	};
	DetailsScreen(Fonts &fonts, Navigator &nav, const Target &target);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
	screensaver::Activity saver_activity() const override {
		return play_best_pending_ || native_launch_pending_ ? screensaver::Activity::Busy : screensaver::Activity::Browse;
	}

private:
	struct ListState {
		int selected = 0;
		float scroll = 0;
		float wheel = 0; // pixel scroll under the pointer; pad movement clears it
		std::vector<float> focus; // animated per row
	};
	void on_meta(const MetaItem &meta);
	void load_streams(const std::string &video_id);
	void resolve_youtube();
	// `automatic` is true when Play Best chose the source: its next-best list
	// is built even if the user turned Automatic fallback off.
	void play(size_t index, bool allow_native = false, bool automatic = false);
	// Play Best: the highest-ranked credible source, or a ranked manual list
	// with the reason when nothing is credible.
	void play_best();
	bool maybe_autoplay();
	void finish_native_resolution();
	void build_native_card();
	// Keep streams_list_.selected on the same source after native_sources_ grows
	// or shrinks (server copies sit above the add-on rows).
	void native_rows_changed(int previous_rows);
	// 1.8.1 Watch Later recovery: when this title is identified by IMDb, ask the
	// permitted servers whether they already hold it, and offer those sources
	// without changing the Stremio library entry.
	void resolve_native();
	// A server-only series has no Stremio meta to list its seasons. Build the
	// episode list from the resolved server series so its Details page is real.
	void load_native_episodes();
	void open_native_sources();
	// Policy fingerprint the native source list was built under; a change while
	// this screen is open re-resolves, so a rule cannot be outlived by a list.
	std::string policy_signature_;
	// 1.8.7: one source list. Native sources sit at the top of the same list as
	// the add-on streams, with their server, compatibility and resume state;
	// both are chosen from the same column and Play Best ranks both.
	int source_row_count() const { return (int)native_sources_.size() + (int)visible_.size(); }
	void play_native_source(int index, bool allow_stream = false);
	bool playable_rating() const; // this profile's age policy vs. the loaded meta
	bool try_native(); // true when it played one, or told the owner to choose
	void remember_native(const CardSource &source); // explicit confirmation, persisted
	// Provider-neutral Play Best: native and add-on candidates use one score.
	int pinned_native() const; // the card's own server copy, -1 when none
	int native_best() const;
	smart::Assessment native_assessment(int index) const;
	int action_count() const { return 7; } // play best, sources, watch later, favorite, library, watched, remove progress
	collections::Entry collection_entry() const;
	void sync_stremio_library(bool saved);
	void toggle_collection(bool favorite, bool library = false);
	void toggle_watched();
	int best_index() const;
	// The stream index the "Best Match" tag belongs to, worked out in refilter()
	// so draw() reads one number instead of re-ranking the list per row.
	int best_stream_ = -1;
	void toggle_library();
	// One row of a list: a title, an optional second line, greyed out if
	// `muted`.
	struct ListRow {
		std::string line1, line2;
		bool muted = false;
		std::string badge; // optional, at the right end of line 1
		Color badge_bg;
		std::string note; // optional, muted, before the badge (e.g. the size)
		std::string tag;  // optional compatibility pill at the start of line 2
		Color tag_bg, tag_fg;
	};
	void draw_list(Renderer &r, ListState &list, const std::vector<ListRow> &rows, int active, float x, float y, float w,
			float h, int mouse_base);
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif
	// 1.9.0 source filters: resolution is the primary row (All, 4K, 1080p,
	// 720p, 480p, Other), always present. The add-on/provider filter is
	// secondary: L1/R1 cycles it, and the current choice is named beside the
	// chips, so it never competes with resolution for the D-pad.
	bool has_filter() const { return true; }
	void set_filter(int filter);
	void refilter(); // rebuilds visible_ from streams_, filter_ and addon_filter_
	void draw_filter(Renderer &r, float x, float y, float w);
	std::vector<float> filter_widths(); // per chip
	void draw_actions(Renderer &r, float x, float y);
	const char *action_label(int index) const;

	Fonts &fonts_;
	Navigator &nav_;
	Target target_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0); // guards async callbacks

	bool has_meta_ = false, meta_loading_ = false;
	// The loaded meta names a different show than the server card (its id belongs
	// to another show on the server): the card's own name, year and episodes are
	// kept and the other show's id, art and episodes are never used.
	bool meta_other_show_ = false;
	MetaItem meta_;
	std::string description_;
	std::string meta_error_;
	std::string video_id_;

	std::vector<StreamItem> streams_;
	std::vector<smart::Assessment> assessments_;
	smart::Settings smart_settings_ = smart::load_settings();
	smart::History history_;
	bool show_unsupported_ = false, stream_selection_moved_ = false;
	std::string provider_error_;
	std::vector<std::string> addons_;
	int filter_ = 0;           // resolution bucket: 0 All, 1 4K, 2 1080p, 3 720p, 4 480p, 5 Other
	int addon_filter_ = 0;     // 0 = all add-ons, else addons_[addon_filter_ - 1]
	std::vector<int> visible_; // indices into streams_ that pass both filters
	bool filter_focused_ = false;
	std::vector<float> filter_focus_;
	float filter_scroll_ = 0;
	int hover_filter_ = -1; // the filter chip under the pointer, -1 when none
	bool streams_loading_ = false, streams_done_ = false;
	std::string streams_status_;

	// Actions row (Play Best / All Sources) above the lists.
	int action_ = 0;
	bool actions_focused_ = true;
	float action_focus_[7] = {};
	bool play_best_pending_ = false; // a triangle press asked for one-click play
	double play_best_at_ = 0;        // when it was asked, so the same press cannot cancel it
	bool saved_watch_later_ = false, saved_favorite_ = false, saved_library_ = false, watched_ = false;
	std::string play_best_note_;     // why Play Best did not start anything

	// Native sources for the same title, from the permitted servers only.
	std::vector<CardSource> native_sources_;
	Card native_card_;
	int native_gen_ = 0;
	int native_title_only_ = 0;
	bool native_episodes_requested_ = false;
	bool native_episodes_loading_ = false; // sources matched by title/year, not by an id
	bool native_loading_ = false, native_direct_loading_ = false;
	bool native_launch_pending_ = false;
	std::shared_ptr<int> native_launch_guard_;
	int streams_gen_ = 0;
	std::string native_note_;

	ListState episodes_list_, streams_list_;
	int column_ = 1; // 0 = episodes, 1 = streams
	ui::Toast toast_;
};
