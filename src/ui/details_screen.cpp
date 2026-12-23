#include "details_screen.h"
#include "playback_intent.h"

#include "../core/access_policy.h"
#include "../core/collections.h"
#include "../core/confirmed_matches.h"

#include "../core/diagnostics.h"
#include "../core/media_resolver.h"
#include "../core/profile_controls.h"
#include "../core/unified.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "provider_play.h"
#include "source_picker.h"

#include <cstdio>

#include "../core/failure.h"
#include "../core/stremio.h"
#include "../providers/youtube.h"
#include "../net/images.h"
#include "card.h"
#include "../platform/platform.h"
#include "player_screen.h"
#include "../video/playback_route.h"
#include "prism.h"
#include "theme.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace {
// Mouse target ranges on this page. The action row uses 0..action_count-1.
constexpr int DETAILS_MOUSE_FILTER_BASE = 3000;
constexpr int DETAILS_MOUSE_EPISODE_BASE = 4000;
constexpr int DETAILS_MOUSE_STREAM_BASE = 6000;

using theme::S;

// Layout is computed for the canvas the app is drawing into (the window's own
// pixel size), not a fixed 1920x1080, so the page fills the window at any size.
#define W (theme::canvas_w())
#define H (theme::canvas_h())
const float MARGIN = 110;
float row_h() { return S(92); }
float row_gap() { return S(10); }
float actions_top() { return S(334); }
float action_h() { return S(64); }
float lists_top() { return S(470); } // "Episodes" / "Sources" titles
float list_y() { return lists_top() + S(36); }
float list_h() { return H - S(84) - list_y(); }
// Add-on filter: a smaller version of the home tab bar, over the streams.
float chip_h() { return S(46); }
float chip_min_w() { return S(110); }
float box_pad() { return S(6); }
float box_h() { return chip_h() + 2 * box_pad(); }
float filter_space() { return box_h() + S(18); } // taken from the top of the streams list
float caps_w() { return S(110); } // the L1 / R1 marks after the box

// Add-ons decorate stream names with emoji; Inter (and the PS4, which has no
// font fallback) can't draw them, so drop those code points. Flags (pairs of
// regional indicators, e.g. audio languages) become their letters ("GB").
// Lines are joined with separators, and lines left with nothing readable
// (e.g. only the slashes between flags) are dropped.
std::string clean(const std::string &text) {
	std::string out, line;
	auto flush = [&]() {
		const bool readable = std::any_of(line.begin(), line.end(), [](char ch) { return isalnum((unsigned char)ch); });
		const size_t a = line.find_first_not_of(' '), b = line.find_last_not_of(' ');
		if (readable) out += (out.empty() ? "" : "  \xC2\xB7  ") + line.substr(a, b - a + 1);
		line.clear();
	};
	size_t i = 0;
	while (i < text.size()) {
		const size_t start = i;
		const uint32_t c = next_codepoint(text, i);
		if (c >= 0x1F1E6 && c <= 0x1F1FF) {
			line += (char)('A' + (c - 0x1F1E6));
			continue;
		}
		if ((c >= 0x2600 && c <= 0x27BF) || c >= 0x1F000 || c == 0xFE0F || c == 0x200D) continue;
		if (c == '\n' || c == '\r') {
			flush();
			continue;
		}
		if (c == '\t') {
			line += ' ';
			continue;
		}
		line.append(text, start, i - start);
	}
	flush();
	return out;
}

// "56 seeders", coloured by how quickly the torrent is likely to start.
void seeders_badge(int seeders, std::string &text, Color &bg) {
	if (seeders < 0) return;
	text = std::to_string(seeders) + (seeders == 1 ? " seeder" : " seeders");
	bg = seeders >= 15 ? theme::ACCENT : seeders >= 5 ? theme::WARNING : theme::ERROR;
}

const char *const RESOLUTION_LABELS[] = { "All", "4K", "1080p", "720p", "480p", "Other" };
// 0 = All, 1 = 4K, 2 = 1080p, 3 = 720p, 4 = 480p, 5 = Other/unknown.
int resolution_bucket(int height) {
	if (height >= 1440) return 1;
	if (height >= 1080) return 2;
	if (height >= 720) return 3;
	if (height >= 480) return 4;
	return 5;
}

// A compatibility rating as a pill: text, not colour alone.
void rating_colours(smart::Rating rating, Color &bg, Color &fg) {
	switch (rating) {
		case smart::Rating::Recommended: bg = theme::ACCENT; fg = theme::BASE_100; break;
		case smart::Rating::Compatible: bg = theme::PRIMARY; fg = theme::PRIMARY_CONTENT; break;
		case smart::Rating::MayStutter: bg = theme::WARNING; fg = theme::BASE_100; break;
		case smart::Rating::Unsupported: bg = theme::ERROR; fg = theme::BASE_100; break;
		default: bg = theme::BASE_300; fg = theme::BASE_CONTENT; break;
	}
}


} // namespace

DetailsScreen::DetailsScreen(Fonts &fonts, Navigator &nav, const Target &target)
	: fonts_(fonts), nav_(nav), target_(target) {
	play_best_pending_ = target_.play_best;
	if (play_best_pending_) play_best_at_ = platform::now(); // a button press may not cancel it at once
	Stremio &s = stremio();
	const LibraryItem *item = s.library_item(target_.meta_id);
	video_id_ = playback_intent::initial_video(target_.video_id, item ? item->resume_video_id() : "",
			target_.type, target_.meta_id);
	std::weak_ptr<int> alive = alive_;
	const bool youtube = target_.provider_id == "youtube";
	if (youtube) {
		has_meta_ = true;
		meta_.id = target_.item_id;
		meta_.name = target_.name;
		meta_.type = target_.type.empty() ? "video" : target_.type;
		description_ = clean(target_.overview);
		video_id_ = target_.item_id;
		resolve_youtube();
	} else {
		meta_loading_ = true;
		s.request_meta(target_.type, target_.meta_id, [this, alive](bool ok, const MetaItem &meta, const std::string &error) {
			if (alive.expired()) return;
			meta_loading_ = false;
			if (ok) on_meta(meta);
			else { meta_error_ = error; finish_native_resolution(); }
		});
	}
	if (youtube) resolve_native();
	if (youtube) {
		// resolve_youtube() owns the stream list.
	} else if (!video_id_.empty() && !streams_loading_ && !streams_done_) {
		load_streams(video_id_);
	} else if (video_id_.empty()) {
		if (native_gen_ == 0) resolve_native();
		streams_status_ = "Loading episodes\xE2\x80\xA6";
	}
}

#if !defined(STREMIO_PS4)
void DetailsScreen::mouse_hover(int target) {
	hover_filter_ = -1;
	if (target >= 0 && target < action_count()) {
		actions_focused_ = true;
		filter_focused_ = false;
		action_ = target;
		return;
	}
	if (target >= DETAILS_MOUSE_FILTER_BASE && target < DETAILS_MOUSE_FILTER_BASE + 6) {
		actions_focused_ = false;
		filter_focused_ = true;
		hover_filter_ = target - DETAILS_MOUSE_FILTER_BASE;
		return;
	}
	if (target >= DETAILS_MOUSE_EPISODE_BASE && target < DETAILS_MOUSE_STREAM_BASE) {
		const int i = target - DETAILS_MOUSE_EPISODE_BASE;
		if (i >= 0 && i < (int)meta_.videos.size()) {
			actions_focused_ = false;
			filter_focused_ = false;
			column_ = 0;
			episodes_list_.selected = i;
		}
		return;
	}
	if (target >= DETAILS_MOUSE_STREAM_BASE) {
		const int i = target - DETAILS_MOUSE_STREAM_BASE;
		if (i >= 0 && i < source_row_count()) {
			actions_focused_ = false;
			filter_focused_ = false;
			column_ = 1;
			streams_list_.selected = i;
		}
	}
}

bool DetailsScreen::mouse_click(int target) {
	if (target >= 0 && target < action_count()) {
		mouse_hover(target);
		return true; // Select runs the action
	}
	if (target >= DETAILS_MOUSE_FILTER_BASE && target < DETAILS_MOUSE_FILTER_BASE + 6) {
		mouse_hover(target);
		set_filter(target - DETAILS_MOUSE_FILTER_BASE);
		return false; // the filter is applied directly, not through Select
	}
	if (target >= DETAILS_MOUSE_EPISODE_BASE) {
		mouse_hover(target);
		return (column_ == 0 && !meta_.videos.empty()) || (column_ == 1 && source_row_count() > 0);
	}
	return false;
}

void DetailsScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	const int step = delta > 0 ? -1 : 1;
	if (actions_focused_) {
		action_ = std::clamp(action_ + step, 0, action_count() - 1);
	} else if (filter_focused_) {
		set_filter(std::clamp(filter_ + step, 0, 5));
	} else {
		ListState &list = column_ == 0 ? episodes_list_ : streams_list_;
		const int count = column_ == 0 ? (int)meta_.videos.size() : source_row_count();
		if (count <= 0) return;
		const float view = column_ == 1 && has_filter() ? list_h() - filter_space() : list_h();
		const float content_h = count * (row_h() + row_gap()) - row_gap();
		const float max_scroll = std::max(0.0f, content_h - view);
		const float total = std::clamp(list.scroll + list.wheel - delta * S(90), 0.0f, max_scroll);
		list.wheel = total - list.scroll;
	}
}
#endif

void DetailsScreen::on_meta(const MetaItem &meta) {
	has_meta_ = true;
	meta_ = meta;
	// A server card names its own item. When the id it carries points at a meta
	// with a different show's name (the server's provider id belongs to another
	// show), that meta is not this card's title: keep the card's own name,
	// synopsis and year, and never list the other show's episodes or ask the
	// add-ons for them. The card's server copy stays the playable source.
	const bool pinned = !target_.provider_id.empty() && target_.provider_id != "youtube" && !target_.item_id.empty();
	meta_other_show_ = pinned && !target_.name.empty() && !meta.name.empty() && !unified::titles_agree(target_.name, meta.name);
	if (meta_other_show_) {
		platform::log("details: ignored meta '%s' id='%s' for card '%s' item='%s'", meta.name.c_str(), meta.id.c_str(),
				target_.name.c_str(), target_.item_id.c_str());
		description_ = clean(target_.overview);
		meta_.id.clear();
		meta_.name = target_.name;
		meta_.release_info = target_.release_info;
		meta_.released.clear();
		meta_.certification.clear();
		meta_.videos.clear();
		// Its poster, backdrop and logo are the other show's pictures too.
		meta_.poster.clear();
		meta_.background.clear();
		meta_.logo.clear();
		// Any resume position came from the other show's library entry.
		video_id_.clear();
		streams_gen_++; // drop answers to the other show's video id
		streams_.clear();
		assessments_.clear();
		visible_.clear();
		addons_.clear();
		addon_filter_ = 0;
		filter_ = 0;
		filter_focused_ = false;
		streams_loading_ = false;
		streams_done_ = true;
		streams_status_.clear();
		streams_list_ = ListState();
		episodes_list_ = ListState();
		column_ = 1;
		resolve_native();
		return;
	}
	// The meta fetch is where most titles first reveal a certification; the
	// library and row caches can then judge them without another request.
	access_policy::remember_certification(meta.id.empty() ? target_.meta_id : meta.id, meta.certification);
	description_ = clean(meta.description);
	if (!meta.name.empty()) target_.name = meta.name;
	if (!meta.release_info.empty()) target_.release_info = meta.release_info;
	if (!meta.landscape_images().empty()) {
		target_.images = meta.landscape_images();
		target_.image_headers.clear(); // server credentials never travel to an add-on CDN
	}
	episodes_list_.focus.assign(meta_.videos.size(), 0.0f);
	if (video_id_.empty()) {
		video_id_ = meta_.direct_video_id();
		if (video_id_.empty()) {
			for (const Video &v : meta_.videos) { // first regular-season episode
				if (v.season > 0) {
					video_id_ = v.id;
					break;
				}
			}
			if (video_id_.empty() && !meta_.videos.empty()) video_id_ = meta_.videos[0].id;
		}
		if (!video_id_.empty()) load_streams(video_id_);
	}
	// Start the episode list on the current episode.
	for (size_t i = 0; i < meta_.videos.size(); i++) {
		if (meta_.videos[i].id == video_id_) episodes_list_.selected = (int)i;
	}
	if (meta_.videos.size() > 1 && streams_.empty()) column_ = 0;
	resolve_native();
}

bool DetailsScreen::playable_rating() const {
	// The title's own certification is the strongest evidence. A title that
	// only exists on a server has none in its Stremio meta, so use the rating
	// of the server copy the resolver already checked against this profile.
	std::string rating = has_meta_ && !meta_other_show_ ? meta_.certification : std::string();
	if (rating.empty()) rating = native_card_.age_rating;
	// An ignored meta's id belongs to another show, so its cached rating is not
	// this card's rating either: the server copy's own rating decides here.
	const std::string id = meta_other_show_ ? std::string()
			: has_meta_ && !meta_.id.empty() ? meta_.id : target_.meta_id;
	return access_policy::rating_allowed(profile_controls::current(), access_policy::effective_certification(id, rating));
}

void DetailsScreen::resolve_youtube() {
	streams_loading_ = true;
	streams_done_ = false;
	streams_status_ = "Resolving YouTube stream\xE2\x80\xA6";
	streams_.clear();
	assessments_.clear();
	visible_.clear();
	addons_.clear();
	addon_filter_ = 0;
	filter_ = 0;
	const int height = smart_settings_.preferred_height > 0 ? smart_settings_.preferred_height : 720;
	std::weak_ptr<int> alive = alive_;
	youtube::resolve(target_.item_id, height, [this, alive](bool ok, youtube::Stream &resolved, const std::string &error) {
		if (alive.expired()) return;
		streams_loading_ = false;
		streams_done_ = true;
		if (!ok) {
			streams_status_ = error;
			return;
		}
                // Each independently playable response is a genuine Sources
                // choice. Never label an uninspected manifest as 720p/1080p.
                auto add = [this, &resolved](const youtube::Format &format) {
                        if (format.url.empty() || (format.hls && VideoPlayer::hardware_selected())) return;
                        StreamItem stream;
                        stream.source = StreamItem::URL;
                        stream.url = format.url;
                        stream.name = format.hls ? "YouTube HLS (quality varies)" :
                                "YouTube" + (format.height > 0 ? "  " + std::to_string(format.height) + "p" : "");
                        stream.description = resolved.title.empty() ? target_.name : resolved.title;
                        stream.addon_name = "YouTube";
                        if (!format.user_agent.empty()) stream.request_headers.push_back("User-Agent: " + format.user_agent);
                        if (format.hls) {
                                stream.description += "  HLS / quality determined by player";
                                stream.request_headers.push_back("Referer: https://www.youtube.com/");
                        } else {
                                stream.description += "  H.264 / AAC / MP4";
                        }
                        streams_.push_back(std::move(stream));
                        assessments_.push_back(history_.assess(streams_.back(), VideoPlayer::hardware_selected()));
                };
                for (const youtube::Format &format : resolved.formats) add(format);
                if (streams_.empty() && resolved.playable())
                        add({resolved.url, resolved.user_agent, resolved.height, !resolved.hls.empty()});

		addons_.push_back("YouTube");
		refilter();
		if (streams_.empty()) streams_status_ = "No compatible YouTube route for this playback backend. Try the FFmpeg player.";
		else streams_status_.clear();
	});
}

void DetailsScreen::load_streams(const std::string &video_id) {
	video_id_ = video_id;
	const int stream_gen = ++streams_gen_;
	streams_.clear();
	assessments_.clear();
	provider_error_.clear();
	stream_selection_moved_ = false;
	addons_.clear();
	visible_.clear();
	filter_ = 0;
	addon_filter_ = 0;
	filter_focused_ = false;
	filter_scroll_ = 0;
	streams_list_ = ListState();
	streams_loading_ = true;
	streams_done_ = false;
	play_best_note_.clear();
	streams_status_ = "Finding streams\xE2\x80\xA6";
	resolve_native();
	std::weak_ptr<int> alive = alive_;
	const std::string requested = video_id;
	if (!access_policy::stremio_allowed(profile_controls::current())) {
		streams_loading_ = false;
		streams_done_ = true;
		streams_status_ = "Stremio is blocked for this profile. Native sources are still listed.";
		return;
	}
	stremio().request_streams(target_.type, video_id,
			[this, alive, requested, stream_gen](const std::string &provider, std::vector<StreamItem> &streams, const std::string &error) {
				if (alive.expired() || stream_gen != streams_gen_ || requested != video_id_) return;
				if (!streams.empty() && std::find(addons_.begin(), addons_.end(), streams[0].addon_name) == addons_.end()) {
					addons_.push_back(streams[0].addon_name);
				}
				if (!error.empty()) {
					provider_error_ = clean(provider) + " failed: " + clean(error);
					// Name the stage and the next step next to the raw message, so a
					// dead torrent is not mistaken for a network fault.
					const failure::Stage stage = failure::classify(error);
					failure::note(stage);
					// One sanitized line per failed source: attribution, stage, HTTP
					// status. Only the category is exported; nothing else is
					// copied from the message.
					diagnostics::record_attempt(diagnostics::SourceKind::ADDON, (int)stage, failure::http_status(error), 0);
					if (failure::advice(stage)[0]) provider_error_ += "  \xE2\x80\x94  " + std::string(failure::advice(stage));
				}
				const bool hardware = VideoPlayer::hardware_selected();
				for (StreamItem &stream : streams) {
					assessments_.push_back(history_.assess(stream, hardware));
					streams_.push_back(std::move(stream));
				}
				streams_list_.focus.clear();
				refilter();
				if (!streams_.empty()) streams_status_.clear();
				else if (!provider_error_.empty()) streams_status_ = provider_error_;
			},
			[this, alive, requested, stream_gen]() {
				if (alive.expired() || stream_gen != streams_gen_ || requested != video_id_) return;
				streams_loading_ = false;
				streams_done_ = true;
				if (streams_.empty()) streams_status_ = provider_error_.empty() ? "No streams returned by your add-ons." : provider_error_;
				else if (visible_.empty()) streams_status_ = "No compatible results in this view. Press " + std::string(ui::prompt_name(ui::Prompt::Square)) + " to show all.";
			});
}

void DetailsScreen::set_filter(int filter) {
	if (filter == filter_) return;
	filter_ = filter;
	stream_selection_moved_ = false;
	streams_list_ = ListState();
	refilter();
}

void DetailsScreen::refilter() {
	// streams_list_.selected is a row in the combined list: the server copies
	// come first, then the visible add-on rows. Read and write it in that same
	// space, or a filter change jumps the highlight to another source.
	const int native_rows = static_cast<int>(native_sources_.size());
	const int prior_row = stream_selection_moved_ ? streams_list_.selected : -1;
	const int prior = prior_row >= native_rows && prior_row - native_rows < static_cast<int>(visible_.size())
			? visible_[prior_row - native_rows] : -1;
	visible_.clear();
	const std::string *addon = addon_filter_ > 0 && addon_filter_ <= (int)addons_.size()
			? &addons_[addon_filter_ - 1] : nullptr;
	for (size_t i = 0; i < streams_.size(); i++) {
		if (addon && streams_[i].addon_name != *addon) continue;
		if (filter_ != 0 && resolution_bucket(assessments_[i].height) != filter_) continue;
		if (smart_settings_.hide_unsupported && !show_unsupported_ &&
				assessments_[i].rating == smart::Rating::Unsupported) continue;
		visible_.push_back(static_cast<int>(i));
	}
	if (smart_settings_.sorting) {
		std::stable_sort(visible_.begin(), visible_.end(), [&](int a, int b) {
			return smart::preferred(assessments_[a], assessments_[b], smart_settings_.preferred_height);
		});
	}
	if (prior >= 0) {
		const auto still_present = std::find(visible_.begin(), visible_.end(), prior);
		streams_list_.selected = still_present == visible_.end() ? 0
				: native_rows + static_cast<int>(still_present - visible_.begin());
	} else if (prior_row >= 0) {
		// The user was on a server copy; keep that row while it exists.
		streams_list_.selected = std::clamp(prior_row, 0, std::max(0, native_rows + static_cast<int>(visible_.size()) - 1));
	} else {
		streams_list_.selected = 0;
	}
	streams_list_.focus.resize(static_cast<size_t>(native_rows + static_cast<int>(visible_.size())), 0.0f);
	// The "Best Match" tag is worked out once per list, not once per drawn row.
	// draw() used to call best_index() for every row, so each frame copied and
	// sorted the whole visible list for each row: a 1105-source title cost
	// O(n^2 log n) per frame and could stall the interface on slower hardware.
	// The "Best Match" tag and Play Best use the same rule: the best credible
	// source in the whole returned list, not only the rows a filter leaves
	// visible (2.0.10).
	best_stream_ = best_index();
	if (!streams_loading_ && !streams_.empty()) streams_status_ = visible_.empty() ?
			"No compatible results in this view. Press " + std::string(ui::prompt_name(ui::Prompt::Square)) + " to show all." : "";
}

int DetailsScreen::best_index() const {
	// 2.0.10: Play Best looks at every returned source, not only the rows that
	// pass the current filter chips. A resolution or add-on filter left set from
	// earlier hid the best source from Play Best while it sat right there in the
	// full list. Manual browsing still uses visible_; only this automatic pick
	// ignores the filters.
	if (streams_.empty()) return -1;
	return smart::best_candidate(assessments_, smart_settings_.preferred_height);
}

smart::Assessment DetailsScreen::native_assessment(int index) const {
	smart::Assessment a;
	if (index < 0 || index >= (int)native_sources_.size()) return a;
	const int identified = (int)native_sources_.size() - native_title_only_;
	a.rating = index < identified ? smart::Rating::Compatible : smart::Rating::Unknown;
	a.reason = index < identified ? "Identified server copy" : "Matched by title only";
	a.identified = index < identified;
	a.availability = 1;
	a.route = 2;
	a.has_resume = native_sources_[index].resume_ticks > 0;
	return a;
}

int DetailsScreen::pinned_native() const {
	// A card that came from a server names its own item. That copy wins over a
	// title match from another server or an add-on, even when the other one
	// scores better: the owner asked for the show on the card.
	if (target_.provider_id.empty() || target_.provider_id == "youtube") return -1;
	for (int i = 0; i < (int)native_sources_.size(); i++) {
		if (native_sources_[i].provider_id == target_.provider_id && native_sources_[i].item_id == target_.item_id)
			return i;
	}
	return -1;
}

int DetailsScreen::native_best() const {
	std::vector<smart::Assessment> candidates;
	std::vector<int> indices;
	const int identified = (int)native_sources_.size() - native_title_only_;
	for (int i = 0; i < identified; i++) {
		candidates.push_back(native_assessment(i));
		indices.push_back(i);
	}
	const int pick = smart::best_candidate(candidates, smart_settings_.preferred_height);
	return pick < 0 ? -1 : indices[pick];
}

void DetailsScreen::play_best() {
	if (native_launch_pending_) return;
	play_best_pending_ = true;
	play_best_at_ = platform::now();
	if (!maybe_autoplay()) toast_.show("Finding the best source\xE2\x80\xA6");
}

void DetailsScreen::resolve_native() {
	const int gen = ++native_gen_;
	const int previous_rows = static_cast<int>(native_sources_.size());
	const bool was_on_native = stream_selection_moved_ && streams_list_.selected < previous_rows;
	if (native_episodes_loading_) {
		native_episodes_loading_ = false;
		native_episodes_requested_ = false;
	}
	// Saved state is read once per title, from the profile's own collections.
	collections::Entry saved = collection_entry();
	saved_watch_later_ = collections::contains(collections::Kind::WatchLater, saved);
	saved_favorite_ = collections::contains(collections::Kind::Favorites, saved);
	saved_library_ = collections::contains(collections::Kind::Library, saved);
	watched_ = collections::contains(collections::Kind::Watched, saved);
	native_sources_.clear();
	native_rows_changed(previous_rows);
	if (was_on_native) {
		// The user was on a server row that is being rebuilt: rest at the top so
		// the new server copies land under the highlight, not an add-on row.
		stream_selection_moved_ = false;
		streams_list_.selected = 0;
	}
	native_card_ = Card();
	native_loading_ = false;
	native_direct_loading_ = false;
	native_title_only_ = 0;
	native_note_.clear();
	if (target_.provider_id == "youtube") {
		native_loading_ = false;
		native_card_.title = target_.name;
		native_card_.type = "video";
		native_card_.meta_id = target_.meta_id;
		native_card_.overview = target_.overview;
		native_note_ = "YouTube";
		return;
	}
	// One shared resolver answers for every permitted provider, whatever the
	// title's origin: an IMDb id when there is one, otherwise the strict
	// legacy fallback the resolver applies (exact title, type and known year).
	media_resolver::Target target;
	if (meta_other_show_) {
		// The meta belongs to a different show (see on_meta): resolve the card's
		// own title and year, and never the other show's id or year.
		target.meta_id = target_.meta_id;
		target.imdb_id.clear();
		target.title = target_.name;
		target.type = target_.type;
		target.year = media_resolver::year_from_text(target_.release_info);
	} else {
		target.meta_id = meta_.id.empty() ? target_.meta_id : meta_.id;
		target.imdb_id = media_resolver::valid_imdb_id(meta_.id) ? meta_.id
			: (media_resolver::valid_imdb_id(target_.meta_id) ? target_.meta_id : "");
		target.title = meta_.name.empty() ? target_.name : meta_.name;
		target.type = target_.type;
		target.year = media_resolver::year_from_text(meta_.release_info);
		if (target.year == 0) target.year = media_resolver::year_from_text(meta_.released);
	}
	target.season = playback_intent::episode_part(video_id_, 1);
	target.episode = playback_intent::episode_part(video_id_, 2);
	if (const Video *video = meta_.find_video(video_id_)) {
		if (video->season >= 0) target.season = video->season;
		if (video->episode > 0) target.episode = video->episode;
	}
	if (video_id_.empty() || video_id_ == target_.video_id || target_.type == "episode") {
		if (target.season < 0) target.season = target_.season;
		if (target.episode <= 0) target.episode = target_.episode;
	}
	if (target_.type == "series" && target.season >= 0 && target.episode > 0) target.type = "episode";
	if (const LibraryItem *item = stremio().library_item(target_.meta_id)) {
		// A saved position (milliseconds) travels to a confidently matched
		// version, so an entry whose add-on is gone resumes where it stopped.
		if (item->resume_video_id() == video_id_) target.resume_ticks = item->time_offset * 10000;
		if (target.title.empty()) target.title = item->name;
	}
	std::weak_ptr<int> alive = alive_;
	native_loading_ = true;
	if (!target_.provider_id.empty() && !target_.item_id.empty()) {
		if (const providers::Connection *connection = providers::store().find(target_.provider_id);
				connection && connection->enabled && profile_controls::current().can_open_service(connection->id)) {
			native_direct_loading_ = true;
			jellyfin::fetch_item(*connection, target_.item_id,
					[this, gen, alive, target, connection = *connection](bool ok, jellyfin::Item &item, const std::string &) {
						if (alive.expired() || gen != native_gen_) return;
						native_direct_loading_ = false;
						if (!ok || item.id != target_.item_id) {
							// Never show a different title in place of the card's item: say
							// plainly that this server cannot open it.
							platform::log("details: server item '%s' could not be loaded (%s)", target_.item_id.c_str(), ok ? "id mismatch" : "not found");
							toast_.show("This server could not open that title.", true);
							finish_native_resolution();
							return;
						}
						platform::log("details: opened '%s' id='%s' from '%s' s%d e%d", item.name.c_str(), item.id.c_str(), connection.id.c_str(), item.season, item.episode);
						const profile_controls::Settings &rules = profile_controls::current();
						if (!rules.can_open_service(connection.id) || !access_policy::rating_allowed(rules, item.official_rating) ||
										!access_policy::library_id_allowed(rules, connection.id, item.library_id)) {
							finish_native_resolution(); return;
						}
						CardSource converted;
						converted.provider_id = connection.id;
						converted.item_id = item.id;
						converted.label = connection.label.empty() ? jellyfin::server_label(connection.base_url) : connection.label;
						converted.type = item.is_series() ? "series" : item.is_episode() ? "episode" : "movie";
						converted.season = item.season;
						converted.episode = item.episode;
						converted.series_id = item.is_series() ? item.id : item.series_id;
						converted.series_name = item.series_name;
						converted.rating = item.official_rating;
						converted.library_id = item.library_id;
						converted.resume_ticks = item.position_ticks;
						if (target.type == "episode" && (!item.is_episode() ||
								item.season != target.season || item.episode != target.episode)) {
							// A card can name the show or a previously selected episode.
							// Negotiate the exact new episode in that series, never the old item.
							if (converted.series_id.empty()) { finish_native_resolution(); return; }
							converted.item_id = converted.series_id;
							converted.type = "series";
							converted.season = target.season;
							converted.episode = target.episode;
							converted.resume_ticks = 0;
						}
						converted.meta_id = converted.item_id;
						const int previous_rows = static_cast<int>(native_sources_.size());
						auto duplicate = std::find_if(native_sources_.begin(), native_sources_.end(), [&](const CardSource &source) {
							return source.provider_id == converted.provider_id && source.item_id == converted.item_id;
						});
						if (duplicate != native_sources_.end()) {
							if (duplicate >= native_sources_.end() - native_title_only_) --native_title_only_;
							native_sources_.erase(duplicate);
						}
						// Keep identified copies ahead of title-only matches, even when
						// this asynchronous direct request finishes last.
						native_sources_.insert(native_sources_.begin(), std::move(converted));
						native_rows_changed(previous_rows);
						build_native_card(); // the row is playable before the title lookup ends
						finish_native_resolution();
					});
		}
	}
	media_resolver::resolve(target, alive, [this, gen, alive](media_resolver::Outcome outcome) {
		if (alive.expired() || gen != native_gen_) return; // stale answer
		native_loading_ = false;
		native_note_ = outcome.note;
		const int previous_rows = static_cast<int>(native_sources_.size());
		for (const media_resolver::Source &source : outcome.sources) {
			CardSource converted;
			converted.provider_id = source.connection_id;
			converted.item_id = source.item_id;
			converted.label = source.label;
			converted.type = source.type;
			converted.meta_id = source.item_id;
			converted.season = source.season;
			converted.episode = source.episode;
			converted.series_id = source.series_id.empty() && source.type == "series" ? source.item_id : source.series_id;
			converted.series_name = target_.name;
			converted.rating = source.rating;
			converted.library_id = source.library_id;
			converted.resume_ticks = source.resume_ticks;
			bool duplicate = false;
			for (const CardSource &existing : native_sources_) {
				if (existing.provider_id == converted.provider_id && existing.item_id == converted.item_id) {
					duplicate = true;
					break;
				}
			}
			if (!duplicate) {
				native_sources_.push_back(std::move(converted));
				if (source.confidence != media_resolver::Confidence::IDENTIFIED) native_title_only_++;
			}
		}
		native_rows_changed(previous_rows);
		build_native_card();
		finish_native_resolution();
	});
}

void DetailsScreen::native_rows_changed(int previous_rows) {
	const int now_rows = static_cast<int>(native_sources_.size());
	if (now_rows == previous_rows) return;
	streams_list_.selected = playback_intent::row_after_native_change(previous_rows, now_rows,
			streams_list_.selected, stream_selection_moved_);
}

void DetailsScreen::build_native_card() {
	if (native_sources_.empty()) return;
	native_card_ = Card();
	native_card_.title = target_.name;
	native_card_.subtitle = meta_.release_info;
	native_card_.type = target_.type;
	native_card_.meta_id = target_.meta_id;
	native_card_.overview = target_.overview;
	for (const CardSource &source : native_sources_) {
		if (!source.rating.empty()) native_card_.age_rating = source.rating;
	}
	if (!target_.images.empty()) native_card_.images.push_back(target_.images.front());
	native_card_.sources = native_sources_;
}

void DetailsScreen::finish_native_resolution() {
	if (native_loading_ || native_direct_loading_ || native_sources_.empty()) return;
	build_native_card();
	if (native_title_only_ == (int)native_sources_.size()) {
		toast_.show(native_sources_.size() == 1
				? "Possible match on " + native_sources_[0].label + " \xE2\x80\x94 confirm it before playing"
				: "Possible matches on " + std::to_string(native_sources_.size()) + " servers \xE2\x80\x94 confirm one",
				true);
	} else {
		toast_.show(native_sources_.size() == 1 ? "Already on " + native_sources_[0].label
														: "Available on " + std::to_string(native_sources_.size()) + " servers");
	}
	if (!meta_loading_ && target_.type == "series" && meta_.videos.empty() && !native_episodes_requested_)
		load_native_episodes();
}

void DetailsScreen::remember_native(const CardSource &source) {
	// A card whose meta belongs to another show has no id of its own to bind a
	// confirmed copy to: saving one under that other show's id would make the
	// other show's card open this server copy.
	if (meta_other_show_) return;
	confirmed_matches::Match match;
	match.connection_id = source.provider_id;
	match.item_id = source.item_id;
	match.library_id = source.library_id;
	match.rating = source.rating;
	match.profile_id = profile_controls::current().profile_id;
	match.type = source.type;
	match.title = target_.name;
	match.year = media_resolver::year_from_text(meta_.release_info);
	if (match.year == 0) match.year = media_resolver::year_from_text(meta_.released);
	if (match.type == "episode" || match.type == "Episode") {
		match.season = source.season;
		match.episode = source.episode;
	}
	confirmed_matches::remember(target_.meta_id, match);
}

void DetailsScreen::play_native_source(int index, bool allow_stream) {
	if (native_launch_pending_) return;
	// A row that is already in the list is playable now, even while the Stremio
	// meta or the title lookup is still answering: the card's own copy often
	// arrives first. Play Best still waits for every path in maybe_autoplay().
	if (index < 0 || index >= (int)native_sources_.size()) {
		toast_.show("No other source could play this title.", true);
		return;
	}
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	native_launch_pending_ = true;
	native_launch_guard_ = std::make_shared<int>(0);
	const int gen = native_gen_;
	const int identified = (int)native_sources_.size() - native_title_only_;
	auto next = [this, gen, index, identified, allow_stream]() -> bool {
		native_launch_pending_ = false;
		// The list was rebuilt while this launch was negotiating (the Stremio meta
		// arrived, or the profile rules changed). Do not retry stale rows, but
		// return false so the error is still shown instead of a silent nothing.
		if (gen != native_gen_) return false;
		if (index + 1 < identified) {
			play_native_source(index + 1, allow_stream);
			return true;
		}
		if (allow_stream) {
			const int stream = best_index();
			if (stream >= 0) {
				play(static_cast<size_t>(stream));
				return true;
			}
		}
		return false;
	};
	auto try_next = [this, next](const std::string &error) {
		if (!next()) toast_.show(error, true);
	};
	remember_native(native_sources_[index]);
	provider_play::open(fonts_, nav_, native_card_, native_sources_[index], try_next, native_launch_guard_,
					[this, next] {
						if (!next()) toast_.show("No other source could play this title.", true);
					}, [this] { native_launch_pending_ = false; });
}

void DetailsScreen::load_native_episodes() {
        struct Pending {
                int left = 0;
                std::map<std::pair<int, int>, Video> episodes;
                std::string error;
        };
        struct SeriesSource {
                providers::Connection connection;
                std::string item_id;
        };
        std::vector<SeriesSource> series;
        for (const CardSource &source : native_sources_) {
                if (source.type != "series" && source.series_id.empty()) continue;
                const providers::Connection *connection = providers::store().find(source.provider_id);
                if (connection) series.push_back({ *connection, source.type == "series" ? source.item_id : source.series_id });
        }
        if (series.empty()) return;
        native_episodes_requested_ = true;
        native_episodes_loading_ = true;
        auto pending = std::make_shared<Pending>();
        pending->left = (int)series.size();
        // An ignored meta's id belongs to another show: a Stremio-addressable
        // episode id built from it would make add-ons answer with that other
        // show's streams. The card's own server item id is used instead.
        const std::string meta_id = meta_other_show_ && !target_.item_id.empty() ? target_.item_id
                : (target_.meta_id.empty() ? target_.name : target_.meta_id);
        const std::string series_name = target_.name;
        const int gen = native_gen_;
        std::weak_ptr<int> alive = alive_;
        for (const SeriesSource &entry : series) {
                const std::string wanted_series = entry.item_id;
                jellyfin::fetch_episodes(entry.connection, entry.item_id,
                                [this, alive, pending, meta_id, series_name, gen, wanted_series](bool ok, std::vector<jellyfin::Item> &episodes,
                                                const std::string &error) {
                                        if (alive.expired() || gen != native_gen_ || pending->left <= 0) return;
                                        if (ok) {
                                                // Only episodes the server assigns to this series count.
                                                const std::vector<jellyfin::Item> own = jellyfin::owned_episodes(episodes, wanted_series);
                                                for (const jellyfin::Item &episode : own) {
                                                        if (episode.season < 0 || episode.episode <= 0) continue;
                                                        const std::pair<int, int> key(episode.season, episode.episode);
                                                        if (pending->episodes.find(key) != pending->episodes.end()) continue;
                                                        Video video;
                                                        video.id = meta_id + ":" + std::to_string(episode.season) + ":" +
                                                                        std::to_string(episode.episode);
                                                        video.title = episode.name;
                                                        video.season = episode.season;
                                                        video.episode = episode.episode;
                                                        pending->episodes.emplace(key, std::move(video));
                                                }
                                        } else if (pending->error.empty()) {
                                                pending->error = error;
                                        }
                                        if (--pending->left > 0) return;
                                        native_episodes_loading_ = false;
                                        if (pending->episodes.empty()) {
                                                streams_status_ = pending->error.empty()
                                                                                ? "This show has no episodes the server can list."
                                                                                : pending->error;
                                                if (video_id_.empty()) {
                                                        streams_loading_ = false;
                                                        streams_done_ = true;
                                                }
                                                return;
                                        }
                                        MetaItem meta;
                                        meta.id = meta_id;
                                        meta.type = "series";
                                        meta.name = series_name;
                                        meta.poster = target_.poster;
                                        if (!target_.images.empty()) meta.background = target_.images.front();
                                        meta.release_info = target_.release_info;
                                        meta.certification = native_card_.age_rating;
                                        meta.description = description_;
                                        for (const auto &entry : pending->episodes) meta.videos.push_back(entry.second);
                                        meta_ = meta;
                                        has_meta_ = true;
                                        episodes_list_.focus.assign(meta_.videos.size(), 0.0f);
                                        if (video_id_.empty()) {
                                                for (const Video &video : meta_.videos) {
                                                        if (video.season > 0) {
                                                                video_id_ = video.id;
                                                                break;
                                                        }
                                                }
                                                if (video_id_.empty()) video_id_ = meta_.videos.front().id;
                                                load_streams(video_id_);
                                        }
                                        for (size_t i = 0; i < meta_.videos.size(); i++)
                                                if (meta_.videos[i].id == video_id_) episodes_list_.selected = (int)i;
                                        if (meta_.videos.size() > 1 && streams_.empty()) column_ = 0;
                                });
        }
}

void DetailsScreen::open_native_sources() {
	if (native_sources_.empty()) return;
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	if (native_sources_.size() == 1) {
		play_native_source(0);
		return;
	}
	nav_.push(std::make_unique<SourcePickerScreen>(fonts_, nav_, native_card_.title, native_card_, native_sources_,
			[this](const CardSource &source) { remember_native(source); }));
}

bool DetailsScreen::try_native() {
	if (native_sources_.empty()) return false;
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return true;
	}
	const bool uncertain = native_title_only_ == (int)native_sources_.size();
	if (uncertain) {
		// Never auto-play a title-year match without asking. Several identified
		// servers are not a reason to stop: Play Best uses the resolver's
		// provider-neutral order, and Servers still lists every copy.
		toast_.show(uncertain ? "Matched by title only. Choose Servers to confirm the right copy."
														: std::to_string(native_sources_.size()) + " servers have this. Choose Servers to pick one.",
				true);
		actions_focused_ = true;
		action_ = 1; // Sources: the action that opens the server list
		return true;
	}
	const int best = native_best();
	if (best < 0) return false;
	play_native_source(best);
	return true;
}

bool DetailsScreen::maybe_autoplay() {
	if (!play_best_pending_) return false;
	// 2.0.6: a source that has already arrived is enough to play, so one stalled
	// add-on cannot leave the button on "Finding best..." for ever. The native
	// paths must still settle first: while the card's own server item or the
	// server lookup is loading, its copy is not in the list yet (Play Best
	// started an add-on stream in its place) or is still loading (Play Best did
	// nothing, because play_native_source will not start yet).
	if (!playback_intent::autoplay_ready(meta_loading_, native_loading_, native_direct_loading_,
			native_episodes_loading_, streams_done_, !streams_.empty(), video_id_.empty()))
		return false;
	play_best_pending_ = false;
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return true;
	}
	if (const int pinned = pinned_native(); pinned >= 0) {
		// 2.0.10: the log names the Play Best pick and why it won.
		platform::log("play best: pick=server copy (the card's own) provider='%s' item='%s' title='%s' ranked_addons=%zu",
				native_sources_[pinned].provider_id.c_str(), native_sources_[pinned].item_id.c_str(),
				target_.name.c_str(), streams_.size());
		play_native_source(pinned, true); // the card's own copy first, add-ons after
		return true;
	}
	const int native = native_best();
	const int pick = best_index();
	if (native >= 0 && (pick < 0 ||
			!smart::preferred(assessments_[pick], native_assessment(native), smart_settings_.preferred_height))) {
		const smart::Assessment a = native_assessment(native);
		platform::log("play best: pick=server provider='%s' item='%s' score=%d reason='%s' addon_sources=%zu",
				native_sources_[native].provider_id.c_str(), native_sources_[native].item_id.c_str(),
				smart::score(a, smart_settings_.preferred_height), a.reason.c_str(), streams_.size());
		play_native_source(native, true);
		return true;
	}
	if (pick >= 0) {
		const smart::Assessment &a = assessments_[pick];
		platform::log("play best: pick=add-on source='%s' addon='%s' score=%d rating='%s' height=%d preferred=%d reason='%s' addon_sources=%zu",
				streams_[pick].name.c_str(), streams_[pick].addon_name.c_str(),
				smart::score(a, smart_settings_.preferred_height), smart::label(a.rating), a.height,
				smart_settings_.preferred_height, a.reason.c_str(), streams_.size());
		// Name the next-ranked credible sources, so the log shows what Play Best
		// would retry and why the pick beat it.
		std::vector<int> ranked;
		for (int i = 0; i < (int)streams_.size(); i++)
			if (i != pick && smart::credible(assessments_[i])) ranked.push_back(i);
		std::stable_sort(ranked.begin(), ranked.end(), [&](int x, int y) {
			return smart::preferred(assessments_[x], assessments_[y], smart_settings_.preferred_height);
		});
		for (int i = 0; i < (int)ranked.size() && i < 2; i++) {
			const smart::Assessment &r = assessments_[ranked[i]];
			platform::log("play best: runner-up #%d source='%s' addon='%s' score=%d rating='%s' height=%d reason='%s'",
					i + 2, streams_[ranked[i]].name.c_str(), streams_[ranked[i]].addon_name.c_str(),
					smart::score(r, smart_settings_.preferred_height), smart::label(r.rating), r.height, r.reason.c_str());
		}
		play(static_cast<size_t>(pick), native >= 0, true);
		return true;
	}
	if (try_native()) return true;
	play_best_note_ = streams_.empty() ? "No sources were returned for this title."
					: "No confidently compatible source. The list is ranked; choose one to try.";
	toast_.show(play_best_note_, true);
	actions_focused_ = false;
	filter_focused_ = false;
	column_ = 1;
	return true;
}

std::vector<float> DetailsScreen::filter_widths() {
	std::vector<float> w;
	for (const char *label : RESOLUTION_LABELS)
		w.push_back(std::max(chip_min_w(), ui::chip_width(fonts_.body, label)));
	return w;
}

void DetailsScreen::play(size_t index, bool allow_native, bool automatic) {
	if (target_.provider_id != "youtube" && !access_policy::stremio_allowed(profile_controls::current())) {
		toast_.show("Stremio is blocked for this profile.", true); return;
	}
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	const StreamItem &stream = streams_[index];
	if (assessments_[index].rating == smart::Rating::Unsupported) {
		toast_.show(assessments_[index].reason, true);
		return;
	}
	play_best_note_.clear();
	PlayerScreen::Args args;
	args.stream = stream;
	// 2.0.10: the next-best sources are collected up to four, from the whole
	// returned list (not only the filtered rows), so a failed source retries the
	// next credible one. Play Best always gets them; a manual start gets them
	// when Automatic fallback is on (the default since 2.0.10).
	if ((automatic || smart_settings_.fallback) && streams_.size() > 1) {
		std::vector<int> alternatives;
		for (int i = 0; i < (int)streams_.size(); i++) {
			if (i == (int)index || !smart::credible(assessments_[i])) continue;
			if (streams_[i].playable_url().empty()) continue;
			alternatives.push_back(i);
		}
		std::stable_sort(alternatives.begin(), alternatives.end(), [&](int a, int b) {
			return smart::preferred(assessments_[a], assessments_[b], smart_settings_.preferred_height);
		});
		std::vector<std::string> seen{ stream.playable_url() };
		for (int candidate : alternatives) {
			const auto url = streams_[candidate].playable_url();
			if (url.empty() || std::find(seen.begin(), seen.end(), url) != seen.end()) continue;
			args.fallback.push_back(streams_[candidate]);
			seen.push_back(url);
			if (args.fallback.size() == 4) break;
		}
	}
	const smart::Assessment &chosen_assessment = assessments_[index];
	platform::log("play: chosen source='%s' addon='%s' score=%d rating='%s' height=%d preferred=%d reason='%s' fallback_options=%zu",
			stream.name.c_str(), stream.addon_name.c_str(), smart::score(chosen_assessment, smart_settings_.preferred_height),
			smart::label(chosen_assessment.rating), chosen_assessment.height, smart_settings_.preferred_height,
			chosen_assessment.reason.c_str(), args.fallback.size());
	for (const StreamItem &alt : args.fallback)
		platform::log("play: next source='%s' addon='%s'", alt.name.c_str(), alt.addon_name.c_str());
	if (allow_native) {
		const int gen = native_gen_;
		args.on_exhausted = [this, gen] {
			if (gen != native_gen_) return;
			const int native = native_best();
			if (native >= 0) play_native_source(native, false);
			else toast_.show("No other source could play this title.", true);
		};
	}
	args.meta_id = target_.meta_id;
	args.type = target_.type;
	args.video_id = video_id_;
	args.title = target_.name;
	if (target_.provider_id == "youtube") {
		// A YouTube Details page is not a Stremio title. Do not create a
		// fake Stremio watch-history entry or send its progress to that account.
		args.provider_id = "youtube";
		args.provider_item_id = target_.item_id;
		args.media_source_id = "youtube";
		args.media_play_method = "DirectPlay";
		args.subtitle = "YouTube";
	}
	if (has_meta_) {
		args.has_meta = true;
		args.meta = meta_;
		if (const Video *v = meta_.find_video(video_id_)) {
			if (target_.type == "series") args.subtitle = MetaItem::video_label(*v);
		}
	}
	// The log names the exact title and ids that start, so a wrong title shows
	// up in the log and not only on the screen.
	platform::log("play: name='%s' meta_id='%s' provider='%s' item='%s' video='%s' url=%s",
			target_.name.c_str(), target_.meta_id.c_str(), target_.provider_id.c_str(),
			target_.item_id.c_str(), video_id_.c_str(), stream.playable_url().c_str());
	nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
}

void DetailsScreen::toggle_library() {
	Stremio &s = stremio();
	if (meta_other_show_) {
		toast_.show("This server entry carries another show's id, so it cannot join the Stremio library.", true);
		return;
	}
	if (s.in_library(target_.meta_id)) {
		s.remove_from_library(target_.meta_id);
		toast_.show("Removed from your library");
		return;
	}
	MetaItem meta = meta_;
	if (!has_meta_) { // not loaded (yet): what the card showed
		meta.id = target_.meta_id;
		meta.type = target_.type;
		meta.name = target_.name;
		meta.poster = target_.poster;
	}
	s.add_to_library(meta);
	toast_.show("Added to your library");
}

const char *DetailsScreen::action_label(int index) const {
	if (index == 0) return streams_loading_ && visible_.empty() ? "Finding best\xE2\x80\xA6" : "Play Best";
	if (index == 1) return "Sources";
	if (index == 2) return saved_watch_later_ ? "In Watch later" : "Watch later";
	if (index == 3) return saved_favorite_ ? "In Favorites" : "Favorite";
	if (index == 4) return saved_library_ ? "In Library" : "Library";
	if (index == 5) return watched_ ? "Unwatched" : "Watched";
	if (index == 6) return "Remove progress";
	return "Sources";
}

collections::Entry DetailsScreen::collection_entry() const {
	collections::Entry entry;
	entry.meta_id = target_.meta_id;
	entry.type = target_.type;
	entry.title = target_.name.empty() ? meta_.name : target_.name;
	entry.year = media_resolver::year_from_text(meta_.release_info);
	entry.poster = target_.poster.empty() ? meta_.poster : target_.poster;
	entry.rating = has_meta_ ? meta_.certification : std::string();
	// Keep the routing for a native-only title. A shared IMDb id is enough to
	// re-resolve it later, but a server-local id is not; storing the copy makes
	// the saved entry reopen after a restart and reconnect when possible.
	if (!native_sources_.empty()) {
		const CardSource &source = native_sources_.front();
		if (!source.provider_id.empty()) {
			entry.provider_id = source.provider_id;
			entry.item_id = source.item_id;
			if (entry.rating.empty()) entry.rating = source.rating;
		}
	}
	return entry;
}

void DetailsScreen::sync_stremio_library(bool saved) {
	if (meta_other_show_) return; // the id is another show's: never mirror it to Stremio
	if (!stremio().logged_in() || target_.meta_id.empty()) return;
	if (!has_meta_ && !media_resolver::valid_imdb_id(target_.meta_id)) return;
	if (saved) {
		if (stremio().in_library(target_.meta_id)) return;
		MetaItem meta = has_meta_ ? meta_ : MetaItem();
		if (meta.id.empty()) {
			meta.id = target_.meta_id;
			meta.type = target_.type;
			meta.name = target_.name;
			meta.poster = target_.poster;
		}
		stremio().add_to_library(meta);
	} else if (stremio().in_library(target_.meta_id)) {
		stremio().remove_from_library(target_.meta_id);
	}
}

void DetailsScreen::toggle_collection(bool favorite, bool library) {
	collections::Entry entry = collection_entry();
	bool &flag = library ? saved_library_ : favorite ? saved_favorite_ : saved_watch_later_;
	const collections::Kind kind = library ? collections::Kind::Library
	                : favorite ? collections::Kind::Favorites : collections::Kind::WatchLater;
	const char *on = library ? "Saved to Library" : favorite ? "Saved to Favorites" : "Saved to Watch later";
	const char *off = library ? "Removed from Library" : favorite ? "Removed from Favorites" : "Removed from Watch later";
	if (collections::contains(kind, entry)) {
		collections::remove(kind, entry);
		flag = false;
		if (library) sync_stremio_library(false);
		toast_.show(off);
	} else if (collections::add(kind, entry)) {
		flag = true;
		if (library) sync_stremio_library(true);
		toast_.show(on);
	}
	if (favorite) {
		bool direct = false;
		for (const CardSource &source : native_sources_) {
			if (const providers::Connection *connection = providers::store().find(source.provider_id)) {
				jellyfin::set_favorite(*connection, source.item_id, flag);
				direct = direct || (source.provider_id == target_.provider_id && source.item_id == target_.item_id);
			}
		}
		if (!direct && !target_.provider_id.empty() && !target_.item_id.empty()) {
			if (const providers::Connection *connection = providers::store().find(target_.provider_id))
				jellyfin::set_favorite(*connection, target_.item_id, flag);
		}
	}
}

void DetailsScreen::toggle_watched() {
	collections::Entry entry = collection_entry();
	const bool watched = !collections::contains(collections::Kind::Watched, entry);
	if (watched) collections::add(collections::Kind::Watched, entry);
	else collections::remove(collections::Kind::Watched, entry);
	watched_ = watched;
	// Where the service has a watched flag, keep it in step; where it does not,
	// the Prism collection still records the choice. A merged card carries both
	// Stremio metadata and server sources, so provider_id being set is not a
	// reason to skip Stremio. A server-only local item id is never sent.
	if (has_meta_ && !meta_other_show_) {
		const std::string id = meta_.id.empty() ? target_.meta_id : meta_.id;
		if (media_resolver::valid_imdb_id(id)) stremio().set_watched(id, video_id_, watched);
	}
	bool played_direct = false;
	for (const CardSource &source : native_sources_) {
		if (const providers::Connection *connection = providers::store().find(source.provider_id)) {
			jellyfin::set_played(*connection, source.item_id, watched);
			played_direct = played_direct || (source.provider_id == target_.provider_id && source.item_id == target_.item_id);
		}
	}
	if (!played_direct && !target_.provider_id.empty() && !target_.item_id.empty()) {
		if (const providers::Connection *connection = providers::store().find(target_.provider_id))
			jellyfin::set_played(*connection, target_.item_id, watched);
	}
	toast_.show(watched ? "Marked watched" : "Marked unwatched");
}

void DetailsScreen::update(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		play_best_pending_ = false;
		native_launch_guard_.reset();
		nav_.pop();
		return;
	}
	{
		const std::string policy = access_policy::fingerprint(profile_controls::current());
		if (policy_signature_.empty()) {
			policy_signature_ = policy;
		} else if (policy != policy_signature_) {
			policy_signature_ = policy;
			native_launch_guard_.reset();
			native_launch_pending_ = false;
			resolve_native(); // servers only: Stremio streams carry no per-copy rule
		}
	}
	if (maybe_autoplay() || native_launch_pending_) return;
	// 2.0.6: not on the press that asked for it. A mouse click reaches this
	// frame as Accept, and clearing here cancelled the wait it had just set, so
	// Play Best pressed before the sources arrived never played anything.
	if (play_best_pending_ && pressed != 0 && platform::now() > play_best_at_ + 0.2 &&
			!(pressed & platform::BUTTON_TRIANGLE))
		play_best_pending_ = false;
	if (pressed & platform::BUTTON_TRIANGLE) { play_best(); return; }
	if (pressed & platform::BUTTON_OPTIONS) {
		if (!provider_error_.empty()) toast_.show(provider_error_, true);
		else if (column_ == 1) {
			// streams_list_.selected counts the server rows first, like the list.
			const int row = streams_list_.selected - static_cast<int>(native_sources_.size());
			if (row >= 0 && row < static_cast<int>(visible_.size())) {
				const auto &stream = streams_[visible_[row]];
				const auto details = clean(stream.details());
				if (!details.empty()) toast_.show(details);
			}
		}
	}
	const bool has_episodes = has_meta_ && meta_.videos.size() > 1;
	if (!has_episodes) column_ = 1;
	const int filters = 6;
	// L1 / R1 switch the secondary add-on/provider filter from anywhere; the
	// D-pad owns the resolution row.
	if ((pressed & (platform::BUTTON_L1 | platform::BUTTON_R1)) && addons_.size() > 1) {
		const int count = (int)addons_.size() + 1;
		addon_filter_ = (addon_filter_ + ((pressed & platform::BUTTON_R1) ? 1 : -1) + count) % count;
		stream_selection_moved_ = false;
		refilter();
		toast_.show(addon_filter_ == 0 ? "Sources: all add-ons"
											 : "Sources: " + clean(addons_[addon_filter_ - 1]));
	}
	if (actions_focused_) {
		action_ = std::clamp(action_, 0, action_count() - 1);
		if (pressed & platform::BUTTON_LEFT) action_ = std::max(0, action_ - 1);
		if (pressed & platform::BUTTON_RIGHT) action_ = std::min(action_count() - 1, action_ + 1);
		if (pressed & (platform::BUTTON_DOWN)) {
			actions_focused_ = false;
			if (has_filter()) filter_focused_ = true;
			else column_ = has_episodes && visible_.empty() ? 0 : 1;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (action_ == 0) {
				play_best();
			} else if (action_ == 1) {
				actions_focused_ = false;
				column_ = source_row_count() > 0 ? 1 : (has_episodes ? 0 : 1);
				if (source_row_count() == 0) {
					if (!native_sources_.empty()) open_native_sources();
					else toast_.show(streams_loading_ ? "Sources are still loading\xE2\x80\xA6"
																					 : "No sources yet. Play Best will rank what arrives.", true);
				}
			} else if (action_ == 2) {
				toggle_collection(false);
			} else if (action_ == 3) {
				toggle_collection(true);
			} else if (action_ == 4) {
				toggle_collection(false, true);
			} else if (action_ == 5) {
				toggle_watched();
			} else if (action_ == 6) {
				collections::add(collections::Kind::HiddenProgress, collection_entry());
				toast_.show("Removed from Continue watching");
			}
		}
	} else if (filter_focused_) {
		if (pressed & platform::BUTTON_LEFT) {
			if (filter_ > 0) set_filter(filter_ - 1);
			else {
				actions_focused_ = true;
				filter_focused_ = false;
			}
		}
		if ((pressed & platform::BUTTON_RIGHT) && filter_ < filters - 1) set_filter(filter_ + 1);
		if (pressed & platform::BUTTON_UP) {
			actions_focused_ = true;
			filter_focused_ = false;
		}
		if ((pressed & (platform::BUTTON_DOWN | platform::BUTTON_ACCEPT)) && !visible_.empty()) filter_focused_ = false;
	} else {
		ListState &list = column_ == 0 ? episodes_list_ : streams_list_;
		if (column_ == 1 && (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN))) stream_selection_moved_ = true;
		if (column_ == 1 && (pressed & platform::BUTTON_SQUARE)) {
			if (smart_settings_.hide_unsupported) {
				show_unsupported_ = !show_unsupported_;
				refilter();
				toast_.show(show_unsupported_ ? "Showing unsupported streams" : "Unsupported streams hidden");
			} else if (!provider_error_.empty()) {
				toast_.show(provider_error_, true);
			}
		}
		const int count = column_ == 0 ? (int)meta_.videos.size() : source_row_count();
		// A pad press takes the list back from the pointer.
		if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) list.wheel = 0;
		if (pressed & platform::BUTTON_UP) {
			if (column_ == 1 && list.selected == 0 && has_filter()) filter_focused_ = true;
			else if (list.selected == 0) actions_focused_ = true;
			list.selected = std::max(0, list.selected - 1);
		}
		if (pressed & platform::BUTTON_DOWN) list.selected = std::max(0, std::min(count - 1, list.selected + 1));
		if ((pressed & platform::BUTTON_LEFT) && has_episodes) column_ = 0;
		if ((pressed & platform::BUTTON_RIGHT) && source_row_count() > 0) column_ = 1;
		if (pressed & platform::BUTTON_ACCEPT) {
			if (column_ == 0 && count > 0) {
				const std::string id = meta_.videos[episodes_list_.selected].id;
				if (id != video_id_) {
					play_best_pending_ = false; // an episode press is a choice, not a one-click
					load_streams(id);
				}
				column_ = 1;
			} else if (column_ == 1 && count > 0) {
				stream_selection_moved_ = true;
				if (streams_list_.selected < (int)native_sources_.size())
					play_native_source(streams_list_.selected);
				else
					play(static_cast<size_t>(visible_[streams_list_.selected - (int)native_sources_.size()]));
			}
		}
	}
	// Animations.
	streams_list_.selected = std::clamp(streams_list_.selected, 0, std::max(0, source_row_count() - 1));
	streams_list_.focus.resize(source_row_count(), 0.0f);
	for (int c = 0; c < 2; c++) {
		ListState &l = c == 0 ? episodes_list_ : streams_list_;
		for (size_t i = 0; i < l.focus.size(); i++) {
			const bool focused = c == column_ && (int)i == l.selected && !actions_focused_ && !(c == 1 && filter_focused_);
			l.focus[i] = ui::approach(l.focus[i], focused ? 1.0f : 0.0f, dt);
		}
		const float view = c == 1 && has_filter() ? list_h() - filter_space() : list_h();
		l.scroll = ui::follow(l.scroll, l.selected * (row_h() + row_gap()), row_h(), view, dt);
		// The pointer offset is a position in the list, not a bonus on top of the
		// selected row. Clamped at 0 it could only travel below that row and was
		// pinned at 0 once the selection reached the end, so the list scrolled
		// down and then would not scroll back up.
		const int rows = c == 0 ? (int)meta_.videos.size() : source_row_count();
		const float content_h = rows * (row_h() + row_gap()) - row_gap();
		l.wheel = std::clamp(l.scroll + l.wheel, 0.0f, std::max(0.0f, content_h - view)) - l.scroll;
	}
	for (int i = 0; i < action_count(); i++) {
		action_focus_[i] = ui::approach(action_focus_[i], actions_focused_ && i == action_ ? 1.0f : 0.0f, dt);
	}
	filter_focus_.resize(filters, 0.0f);
	for (int i = 0; i < filters; i++) {
		filter_focus_[i] = ui::approach(filter_focus_[i], (filter_focused_ && i == filter_) ? 1.0f : 0.0f, dt);
	}
	if (has_filter()) { // keep the current chip inside the box when they overflow it
		const std::vector<float> w = filter_widths();
		float start = 0;
		for (int i = 0; i < filter_; i++) start += w[i];
		const float sx = has_episodes ? MARGIN + S(520) + S(48) : MARGIN;
		const float view = W - MARGIN - sx - caps_w() - 2 * box_pad();
		filter_scroll_ = ui::follow(filter_scroll_, start, w[filter_], view, dt);
	}
	toast_.update(dt);
}

void DetailsScreen::draw_list(Renderer &r, ListState &list, const std::vector<ListRow> &rows, int active, float x,
		float y, float w, float h, int mouse_base) {
	const float R = theme::radius_field(), pad = S(22);
	for (size_t i = 0; i < rows.size(); i++) {
		const float ry = y + i * (row_h() + row_gap()) - list.scroll - list.wheel;
		if (ry < y - S(6) || ry + row_h() > y + h + S(6)) continue; // only whole rows (the hint line is below)
#if !defined(STREMIO_PS4)
		ui::mouse_target(mouse_base + (int)i, x, ry, w, row_h());
#endif
		const ListRow &row = rows[i];
		const float f = i < list.focus.size() ? list.focus[i] : 0.0f;
		ui::begin_focus(r, x, ry, w, row_h(), R, f, 1.02f);
		prism::glass(r, x, ry, w, row_h(), R, 0.52f + 0.26f * f, 0.30f * f, theme::PRIMARY, 0.20f + 0.20f * f);
		float tx = x + pad;
		if ((int)i == active) { // e.g. the episode whose streams are listed
			ui::status(r, tx + S(6), ry + row_h() / 2);
			tx += S(26);
		}
		float tw = w - (tx - x) - pad;
		const Color title = row.muted ? theme::BASE_CONTENT_MUTED : theme::BASE_CONTENT;
		if (!row.badge.empty()) { // right end of the first line
			const float bw = ui::badge_width(fonts_.small, row.badge), bh = ui::badge_height(fonts_.small);
			const float by = (row.line2.empty() ? ry + row_h() / 2 : ry + S(38) - fonts_.card_title.size() * 0.36f) - bh / 2;
			ui::badge(r, fonts_.small, row.badge, x + w - pad - bw, by, row.badge_bg, theme::BASE_100);
			tw -= bw + S(16);
		}
		if (!row.note.empty()) {
			const float nw = fonts_.small.measure(row.note);
			r.text(fonts_.small, row.note, tx + tw - nw, row.line2.empty() ? ry + row_h() / 2 + S(8) : ry + S(38),
					theme::BASE_CONTENT_MUTED);
			tw -= nw + S(16);
		}
		if (!row.line2.empty()) {
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.line1, tw), tx, ry + S(38), title);
			float lx = tx;
			float lw = w - (tx - x) - pad;
			if (!row.tag.empty()) {
				const float bh = ui::badge_height(fonts_.small);
				const float by = ry + S(66) - bh / 2;
				const float bw = ui::badge(r, fonts_.small, row.tag, lx, by, row.tag_bg, row.tag_fg);
				lx += bw + S(14);
				lw -= bw + S(14);
			}
			r.text(fonts_.small, fonts_.small.ellipsize(row.line2, lw), lx, ry + S(74), theme::BASE_CONTENT_MUTED);
		} else {
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.line1, tw), tx, ry + row_h() / 2 + S(9), title);
		}
		ui::end_focus(r, x, ry, w, row_h(), R, f);
	}
}

void DetailsScreen::draw_filter(Renderer &r, float x, float y, float w) {
	const std::vector<float> widths = filter_widths();
	float total = 0;
	for (float cw : widths) total += cw;
	const float box_w = std::min(total + 2 * box_pad(), w - caps_w());
	const float scroll = total + 2 * box_pad() > box_w ? filter_scroll_ : 0;
	r.rounded_rect(x, y, box_w, box_h(), theme::radius_selector(), theme::BASE_200.with_alpha(0.72f));
	// The focused chip last, so its ring isn't covered by its neighbours.
	for (int pass = 0; pass < 2; pass++) {
		float cx = x + box_pad() - scroll;
		for (size_t i = 0; i < widths.size(); i++) {
			const float f = i < filter_focus_.size() ? filter_focus_[i] : 0.0f;
			const bool inside = cx >= x + box_pad() - 1 && cx + widths[i] <= x + box_w - box_pad() + 1; // only whole chips
			if (inside && (pass == 0) != (f > 0.5f)) {
				ui::chip(r, fonts_.body, RESOLUTION_LABELS[i], cx, y + box_pad(), widths[i], chip_h(),
						(int)i == filter_, f, theme::BASE_200);
#if !defined(STREMIO_PS4)
				ui::mouse_target(DETAILS_MOUSE_FILTER_BASE + (int)i, cx, y + box_pad(), widths[i], chip_h());
#endif
			}
			cx += widths[i];
		}
	}
	const float hy = y + box_h() / 2 + fonts_.small.size() * 0.36f;
	const float kx = x + box_w + S(18);
	// 2.0.6: the names of these keys follow the prompt set, so a keyboard reads
	// Q and E and never L1 and R1. The console keeps its own names.
	const std::string l1 = ui::prompt_name(ui::Prompt::L1);
	const std::string r1 = ui::prompt_name(ui::Prompt::R1);
	ui::kbd(r, fonts_.small, r1, kx + ui::kbd_width(fonts_.small, l1) + S(8), hy);
	ui::kbd(r, fonts_.small, l1, kx, hy);
	if (addons_.size() > 1) {
		const std::string addon = "Add-on: " + (addon_filter_ == 0 ? std::string("All")
																			: clean(addons_[addon_filter_ - 1]));
		// The L1/R1 keys are the focus indicator for this secondary row. Cap
		// the label to the space the keys leave, so it never runs off-screen.
		const float note_x = kx + caps_w() + S(20);
		const float note_w = x + w - note_x;
		if (note_w > S(80)) {
			r.text(fonts_.small, fonts_.small.ellipsize(addon, note_w), note_x, hy,
					theme::BASE_CONTENT_MUTED);
		}
	}
}

void DetailsScreen::draw_actions(Renderer &r, float x, float y) {
	const float h = action_h();
	const std::string labels[7] = { action_label(0), action_label(1), action_label(2), action_label(3),
		action_label(4), action_label(5), action_label(6) };
	const float available = W - 2 * MARGIN;
	float gap = S(16);
	float widths[7] = {};
	auto natural = [&](int i, float pad) {
		const float text = fonts_.card_title.measure(i == 0 ? "Finding best\xE2\x80\xA6" : labels[i]);
		return std::max(S(50), text + pad);
	};
	auto total_width = [&]() {
		float total = 0;
		for (int i = 0; i < action_count(); i++) total += widths[i];
		return total + gap * std::max(0, action_count() - 1);
	};
	for (int i = 0; i < action_count(); i++) widths[i] = natural(i, i == 0 ? S(86) : S(50));
	// At 130% UI scale the seven buttons no longer fit the content margin.
	// Tighten the padding first, then shrink proportionally so the last action
	// is never pushed off-screen.
	if (total_width() > available) {
		gap = S(6);
		for (int i = 0; i < action_count(); i++) widths[i] = natural(i, i == 0 ? S(50) : S(16));
	}
	if (const float total = total_width(); total > available) {
		const float scale = (available - gap * std::max(0, action_count() - 1)) / total;
		for (int i = 0; i < action_count(); i++) widths[i] *= scale;
	}
	float bx = x;
	for (int i = 0; i < action_count(); i++) {
		const float bw = widths[i];
		const float label_w = std::max(S(40), bw - (i == 0 ? S(70) : S(16)));
		const std::string label = fonts_.card_title.ellipsize(labels[i], label_w);
		const float f = action_focus_[i];
		const float R = theme::radius_selector();
		ui::begin_focus(r, bx, y, bw, h, R, f, 1.03f);
		if (i == 0) {
			// Play Best is the one bright control on the page.
			const Color fill = mix(theme::PRIMARY, theme::SECONDARY, 0.16f + 0.14f * f);
			r.rounded_rect(bx, y, bw, h, R, fill.with_alpha(0.92f + 0.08f * f));
			r.vertical_fade(bx + h / 2, y + 1, std::max(0.0f, bw - h), h * 0.5f, theme::HIGHLIGHT, 0.22f, 0.0f);
			const float cy = y + h / 2;
			r.triangle(bx + S(26), cy - S(9), bx + S(26), cy + S(9), bx + S(40), cy, theme::PRIMARY_CONTENT);
			r.text(fonts_.card_title, label, bx + S(54), cy + fonts_.card_title.size() * 0.36f, theme::PRIMARY_CONTENT);
		} else {
			prism::glass(r, bx, y, bw, h, R, 0.55f + 0.20f * f, 0.22f * f, theme::SECONDARY, 0.22f + 0.20f * f);
			r.text(fonts_.card_title, label, bx + (bw - fonts_.card_title.measure(label)) / 2,
					y + h / 2 + fonts_.card_title.size() * 0.36f, theme::BASE_CONTENT);
		}
		ui::end_focus(r, bx, y, bw, h, R, f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(i, bx, y, bw, h);
#endif
		bx += bw + gap;
	}
}

void DetailsScreen::draw(Renderer &r) {
	// The title's own artwork, edge to edge, under the cinematic scrims.
	prism::backdrop(r, target_.images, MARGIN, 1.0f, target_.image_headers);
	r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.16f));

	// Rating badge above the title, as on the Home hero.
	if (has_meta_ && meta_.imdb_rating > 0) {
		char rating[32];
		snprintf(rating, sizeof rating, "IMDb %.1f", meta_.imdb_rating);
		ui::badge(r, fonts_.small, rating, MARGIN, S(62), theme::ACCENT, theme::ACCENT_CONTENT);
	}
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, W - 2 * MARGIN), MARGIN, S(148), theme::BASE_CONTENT);
	std::string info = target_.type.empty() ? "" : type_label(target_.type);
	const std::string detail = has_meta_ ? meta_.info_line() : std::string();
	const std::string line = detail.empty() ? target_.release_info : detail;
	if (!line.empty()) info += "  \xC2\xB7  " + line;
	const float info_w = r.text(fonts_.body, fonts_.body.ellipsize(info, S(1100)), MARGIN, S(192), theme::BASE_CONTENT_MUTED);
	if (stremio().in_library(target_.meta_id)) {
		const float bx = MARGIN + info_w + (info.empty() ? 0 : S(20));
		const float by = S(192) - fonts_.body.size() * 0.36f - ui::badge_height(fonts_.small) / 2;
		ui::badge(r, fonts_.small, "In library", bx, by, theme::ACCENT, theme::ACCENT_CONTENT);
	}
	if (!meta_error_.empty() && !has_meta_ && target_.provider_id.empty() && native_sources_.empty()) {
		r.text(fonts_.body, "Couldn't load details: " + meta_error_, MARGIN, S(236), theme::ERROR);
	}
	const std::string &synopsis = description_.empty() ? native_card_.overview : description_;
	float sy = S(232);
	for (const std::string &line : fonts_.body.wrap(synopsis, S(980), 3)) {
		r.text(fonts_.body, line, MARGIN, sy, theme::fade(theme::BASE_CONTENT, 0.94f));
		sy += S(31);
	}

	draw_actions(r, MARGIN, actions_top());

	const bool has_episodes = has_meta_ && meta_.videos.size() > 1;
	float streams_x = MARGIN;
	if (has_episodes) {
		const float ew = S(520);
		r.text(fonts_.section, "Episodes", MARGIN, lists_top(), theme::BASE_CONTENT);
		std::vector<ListRow> rows;
		int active = -1;
		for (size_t i = 0; i < meta_.videos.size(); i++) {
			rows.push_back({ clean(MetaItem::video_label(meta_.videos[i])) });
			if (meta_.videos[i].id == video_id_) active = (int)i;
		}
		draw_list(r, episodes_list_, rows, active, MARGIN, list_y(), ew, list_h(), DETAILS_MOUSE_EPISODE_BASE);
		streams_x = MARGIN + ew + S(48);
	}

	// Sources: a count, and whether filtering is hiding anything.
	int hidden = 0;
	for (const auto &a : assessments_) hidden += a.rating == smart::Rating::Unsupported;
	const std::string sources_title = "Sources  \xC2\xB7  " + std::to_string(source_row_count()) +
			(hidden > 0 && !show_unsupported_ ? " shown, " + std::to_string(hidden) + " unsupported hidden" : " sources");
	const float sw = W - MARGIN - streams_x;
	r.text(fonts_.section, fonts_.section.ellipsize(sources_title, sw), streams_x, lists_top(), theme::BASE_CONTENT);
	const std::string ranked = 
#if defined(STREMIO_PS4)
			"Ranked for this PS4";
#else
			"Ranked for this PC";
#endif
	r.text(fonts_.small, ranked, streams_x + sw - fonts_.small.measure(ranked), lists_top(),
			theme::BASE_CONTENT_MUTED);
	// Anything printed under the "Sources" title takes room from the list: the
	// rows used to start at a fixed y and print over the episode line.
	float header_extra = 0.0f;
	if (has_meta_ && target_.type == "series") {
		if (const Video *v = meta_.find_video(video_id_)) {
			const std::string ep = clean(MetaItem::video_label(*v));
			r.text(fonts_.small, fonts_.small.ellipsize(ep, sw), streams_x, lists_top() + S(34), theme::PRIMARY);
			header_extra += S(30);
		}
	}
	if (!streams_status_.empty() && !streams_.empty()) { // when nothing came back the panel below says it
		r.text(fonts_.body, fonts_.body.ellipsize(streams_status_, sw), streams_x, lists_top() + S(34) + header_extra,
				theme::WARNING);
		header_extra += S(30);
	}
	float streams_y = list_y() + header_extra, streams_h = list_h() - header_extra;
	if (has_filter()) {
		draw_filter(r, streams_x, streams_y, sw);
		streams_y += filter_space();
		streams_h -= filter_space();
	}
	std::vector<ListRow> rows;
	// The owner's own copies first, on the same list as the add-on streams, so
	// choosing a source never means guessing which of two screens has it.
	for (int n = 0; n < (int)native_sources_.size(); n++) {
		const CardSource &source = native_sources_[n];
		ListRow row;
		row.line1 = source.label;
		row.line2 = "Native source";
		const int minutes = video::resume_minutes(source.resume_ticks);
		if (minutes > 0) row.line2 += "  \xC2\xB7  Resumes at " + std::to_string(minutes) + " min";
		row.tag = n < (int)native_sources_.size() - native_title_only_ ? "On your server" : "Title match";
		row.tag_bg = theme::ACCENT;
		row.tag_fg = theme::ACCENT_CONTENT;
		rows.push_back(std::move(row));
	}
	for (int i : visible_) {
		const StreamItem &s = streams_[i];
		const auto &assessment = assessments_[i];
		const bool playable = assessment.rating != smart::Rating::Unsupported;
		// Add-ons often start the name with their own name ("Torrentio\n1080p").
		std::string name = s.name;
		if (name.rfind(s.addon_name, 0) == 0) name.erase(0, s.addon_name.size());
		// The add-on usually puts its own name on the first line and the stream
		// label on the next; after removing it the remainder starts with a line
		// break, which used to print as "/ · 1080p".
		const std::string tail = clean(name);
		const std::string addon = clean(s.addon_name);
		ListRow row{ tail.empty() ? addon : addon + "  /  " + tail, clean(assessment.reason), !playable };
		// Only the source Play Best would start is "Best Match"; the other
		// compatible ones read "Compatible", so the ranked order is visible at a
		// glance instead of every row claiming to be the best.
		if (i == best_stream_) {
			row.tag = "Best Match";
			rating_colours(smart::Rating::Recommended, row.tag_bg, row.tag_fg);
		} else if (assessment.rating == smart::Rating::Recommended) {
			row.tag = "Compatible";
			rating_colours(smart::Rating::Compatible, row.tag_bg, row.tag_fg);
		} else {
			row.tag = smart::label(assessment.rating);
			rating_colours(assessment.rating, row.tag_bg, row.tag_fg);
		}
		if (playable) {
			seeders_badge(s.seeders, row.badge, row.badge_bg);
			row.note = clean(s.size_label);
		}
		rows.push_back(row);
	}
	if (rows.empty()) {
		// Empty state instead of a bare status line: say what happened, why it
		// can happen, and what to try next.
		const float ph = S(200);
		prism::glass(r, streams_x, streams_y, sw, ph, theme::radius_box(), 0.62f, 0.0f);
		r.text(fonts_.section, "No playable sources",
				streams_x + (sw - fonts_.section.measure("No playable sources")) / 2, streams_y + S(58), theme::BASE_CONTENT);
		const std::string why = play_best_note_.empty() ? (streams_status_.empty() ? "Your add-ons returned nothing for this selection."
				: clean(streams_status_)) : play_best_note_;
		const std::string why_shown = fonts_.body.ellipsize(why, sw - S(48));
		r.text(fonts_.body, why_shown, streams_x + (sw - fonts_.body.measure(why_shown)) / 2, streams_y + S(106),
				theme::BASE_CONTENT_MUTED);
		const std::string next = has_episodes ? "Pick another episode, or check Settings \xE2\x86\x92 Add-ons & Catalogs"
				: "Check Settings \xE2\x86\x92 Add-ons & Catalogs";
		r.text(fonts_.small, next, streams_x + (sw - fonts_.small.measure(next)) / 2, streams_y + S(150),
				theme::BASE_CONTENT_MUTED);
	} else {
		draw_list(r, streams_list_, rows, -1, streams_x, streams_y, sw, streams_h, DETAILS_MOUSE_STREAM_BASE);
	}

	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", actions_focused_ ? action_label(action_) : column_ == 0 ? "Episode" : "Play" },
				{ "\xE2\x96\xA1", show_unsupported_ ? "Hide unsupported" : "Show all" },
				// 2.0.6: Play Best is the Triangle button (T on a keyboard), so the
				// chip names that button instead of a square it never used.
				ui::Hint(ui::Prompt::Triangle, "Play Best"),
				{ "\xE2\x97\x8B", "Back" } },
			MARGIN, H - S(36));
	toast_.draw(r, fonts_.body, W / 2, H - S(120));
}
