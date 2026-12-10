#include "details_screen.h"

#include "../core/access_policy.h"
#include "../core/collections.h"
#include "../core/confirmed_matches.h"

#include "../core/diagnostics.h"
#include "../core/media_resolver.h"
#include "../core/profile_controls.h"
#include "../core/system_profile.h"
#include "../providers/connection_store.h"
#include "../providers/provider.h"
#include "provider_play.h"
#include "source_picker.h"

#include <cstdio>

#include "../core/failure.h"
#include "../core/stremio.h"
#include "../net/artwork.h"
#include "../net/http.h"
#include "../net/images.h"
#include "card.h"
#include "../platform/platform.h"
#include "player_screen.h"
#include "prism.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>
#include <cctype>

namespace {

using theme::S;

const float W = 1920, H = 1080;
float margin_x() {
#if defined(STREMIO_PS4)
	return 110; // no mouse rail on the console; keep the original composition
#else
	return tabs::content_left();
#endif
}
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


// "<meta id>:<season>:<episode>" (Stremio's video ids). -1 when absent.
int id_part(const std::string &id, int index) {
	int part = 0;
	size_t start = 0;
	while (start <= id.size()) {
		const size_t colon = id.find(':', start);
		const std::string piece = id.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
		if (part == index) {
			if (piece.empty()) return -1;
			for (char c : piece)
				if (c < '0' || c > '9') return -1;
			if (piece.size() > 9) return -1; // beyond INT_MAX
			return std::stoi(piece);
		}
		if (colon == std::string::npos) break;
		start = colon + 1;
		part++;
	}
	return -1;
}
} // namespace

DetailsScreen::DetailsScreen(Fonts &fonts, Navigator &nav, const Target &target)
	: fonts_(fonts), nav_(nav), target_(target) {
	play_best_pending_ = target_.play_best;
	Stremio &s = stremio();
	if (const LibraryItem *item = s.library_item(target_.meta_id)) {
		video_id_ = item->resume_video_id();
	} else if (target_.type != "series") {
		video_id_ = target_.meta_id; // movies: the meta id is the video id
	}
	std::weak_ptr<int> alive = alive_;
	s.request_meta(target_.type, target_.meta_id, [this, alive](bool ok, const MetaItem &meta, const std::string &error) {
		if (alive.expired()) return;
		if (ok) on_meta(meta);
		else meta_error_ = error;
	});
	rebuild_art();
	if (!video_id_.empty()) {
		load_streams(video_id_);
	} else {
		streams_status_ = "Loading episodes\xE2\x80\xA6";
	}
}

void DetailsScreen::rebuild_art() {
	artwork::Item item;
	item.id = target_.meta_id;
	item.type = target_.type;
	item.title = target_.name;
	if (has_meta_) {
		item.posters = meta_.poster_images();
		item.wide = meta_.landscape_images();
		item.logos = meta_.logo_images();
		if (item.id.empty()) item.id = meta_.id;
		if (item.title.empty()) item.title = meta_.name;
	} else if (!target_.poster.empty()) {
		item.posters.push_back(target_.poster);
	}
	for (const std::string &url : target_.images) {
		if (std::find(item.wide.begin(), item.wide.end(), url) == item.wide.end()) item.wide.push_back(url);
	}
	art_ = artwork::chain(item);
	artwork::remember(item);
}

#if !defined(STREMIO_PS4)
namespace {
const int DETAILS_MOUSE_FILTER_BASE = 100;
const int DETAILS_MOUSE_EPISODE_BASE = 1000;
const int DETAILS_MOUSE_STREAM_BASE = 2000;
}

void DetailsScreen::mouse_hover(int target) {
	if (target >= ui::MOUSE_HINTS + 200 && target < ui::MOUSE_HINTS + 204) {
		hint_hover_ = target - (ui::MOUSE_HINTS + 200);
		return;
	}
	hint_hover_ = -1;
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
	// The footer chips are buttons: a click becomes the key it shows.
	if (target >= ui::MOUSE_HINTS + 200 && target < ui::MOUSE_HINTS + 204) {
		static const uint32_t keys[4] = { platform::BUTTON_ACCEPT, platform::BUTTON_SQUARE, platform::BUTTON_TRIANGLE,
			platform::BUTTON_BACK };
		hint_press_ |= keys[target - (ui::MOUSE_HINTS + 200)];
		return false;
	}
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
		// The pointer offset is a position in the list, not a bonus on top of the
		// selected row. Clamped at 0 it could only travel below that row and was
		// pinned at 0 once the selection reached the end, so the list scrolled
		// down and then would not scroll back up.
		const float max_scroll = std::max(0.0f, content_h - view);
		const float total = std::clamp(list.scroll + list.wheel - delta * S(90), 0.0f, max_scroll);
		list.wheel = total - list.scroll;
	}
}
#endif

void DetailsScreen::on_meta(const MetaItem &meta) {
	has_meta_ = true;
	meta_ = meta;
	// The meta fetch is where most titles first reveal a certification; the
	// library and row caches can then judge them without another request.
	access_policy::remember_certification(meta.id.empty() ? target_.meta_id : meta.id, meta.certification);
	description_ = clean(meta.description);
	if (!meta.name.empty()) target_.name = meta.name;
	if (!meta.release_info.empty()) target_.release_info = meta.release_info;
	if (!meta.landscape_images().empty()) target_.images = meta.landscape_images();
	if (!meta.poster.empty()) target_.poster = meta.poster;
	rebuild_art();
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
	std::string rating = has_meta_ ? meta_.certification : std::string();
	if (rating.empty()) rating = native_card_.age_rating;
	const std::string id = has_meta_ && !meta_.id.empty() ? meta_.id : target_.meta_id;
	return access_policy::rating_allowed(profile_controls::current(), access_policy::effective_certification(id, rating));
}

void DetailsScreen::load_streams(const std::string &video_id) {
	video_id_ = video_id;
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
	probing_ = false;
	probe_pending_ = 0;
	probe_order_.clear();
	probe_ok_.clear();
	++probe_gen_; // a probe for the previous episode must not start playback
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
			[this, alive, requested](const std::string &provider, std::vector<StreamItem> &streams, const std::string &error) {
				if (alive.expired() || requested != video_id_) return;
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
					// status. The label is sanitized by diagnostics; nothing else is
					// copied from the message.
					diagnostics::record_attempt(provider, (int)stage, failure::http_status(error), 0);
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
			[this, alive, requested]() {
				if (alive.expired() || requested != video_id_) return;
				streams_loading_ = false;
				streams_done_ = true;
				if (streams_.empty()) streams_status_ = provider_error_.empty() ? "No streams returned by your add-ons." : provider_error_;
				else if (visible_.empty()) streams_status_ = "No compatible results in this view. Press " +
						ui::prompt_name(ui::Prompt::Square) + " to show all.";
				maybe_autoplay();
			});
}

void DetailsScreen::set_filter(int filter) {
	if (filter == filter_) return;
	filter_ = filter;
	stream_selection_moved_ = false;
	streams_list_ = ListState();
	refilter();
}

namespace {
// True when every stream for this item is a torrent and this build has no
// torrent engine, so none of them can be opened. The screen then says so in
// words instead of letting FFmpeg report "Protocol not found".
bool only_torrents(const std::vector<StreamItem> &streams) {
#if defined(PRISM_NO_TORRENT)
	if (streams.empty()) return false;
	for (const StreamItem &s : streams) {
		if (s.source != StreamItem::TORRENT) return false;
	}
	return true;
#else
	(void)streams;
	return false;
#endif
}
} // namespace

void DetailsScreen::refilter() {
	const int prior = stream_selection_moved_ && streams_list_.selected < static_cast<int>(visible_.size())
			? visible_[streams_list_.selected] : -1;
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
	const auto still_present = std::find(visible_.begin(), visible_.end(), prior);
	streams_list_.selected = still_present == visible_.end() ? 0 : static_cast<int>(still_present - visible_.begin());
	streams_list_.focus.resize(visible_.size(), 0.0f);
	if (!streams_loading_ && !streams_.empty()) streams_status_ = visible_.empty()
			? "No compatible results in this view. Press " + ui::prompt_name(ui::Prompt::Square) + " to show all."
			: std::string();
}

int DetailsScreen::best_index() const {
	std::vector<smart::Assessment> ordered;
	ordered.reserve(visible_.size());
	for (int i : visible_) ordered.push_back(assessments_[i]);
	const int pick = smart::best_candidate(ordered, smart_settings_.preferred_height);
	return pick < 0 ? -1 : visible_[pick];
}

int DetailsScreen::native_best() const {
	// The resolver ranks identified sources first, then a saved position.
	const int identified = (int)native_sources_.size() - native_title_only_;
	return identified > 0 ? 0 : -1;
}

bool DetailsScreen::prefer_native(int stream_index) const {
	const int best = native_best();
	if (best < 0) return false;
	if (stream_index < 0) return true; // no credible add-on stream at all
	// A Recommended stream is the add-on's own top pick; otherwise the owner's
	// saved position on a server is the stronger preference, and Stremio is not
	// preferred merely for being Stremio.
	return native_sources_[best].resume_ticks > 0 && assessments_[stream_index].rating != smart::Rating::Recommended;
}

void DetailsScreen::play_best() {
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	if (streams_loading_) {
		toast_.show("Finding the best source\xE2\x80\xA6");
		return;
	}
	if (streams_.empty()) {
		if (try_native()) return;
		toast_.show(streams_status_.empty() ? std::string("No sources for this selection") : clean(streams_status_), true);
		return;
	}
	const int pick = best_index();
	if (prefer_native(pick)) {
		if (try_native()) return;
	}
	if (pick < 0) {
		play_best_note_ = only_torrents(streams_)
				? std::string("These streams are torrents, and this build has no torrent engine yet, so it cannot open them.") +
						" Pick another item, or add an add-on that gives a direct HTTP link."
				: std::string("No confidently compatible source. The list is ranked; choose one to try.");
		toast_.show(play_best_note_, true);
		actions_focused_ = false;
		filter_focused_ = false;
		column_ = 1;
		return;
	}
	begin_probe_or_play();
}

// Play Best checks a few direct links before it starts one. Fast machines
// check more (the profile's probe count); the PS4 checks none and keeps its
// old behaviour. A link the format rules reject never enters this list, and a
// link that cannot be reached never starts.
void DetailsScreen::begin_probe_or_play() {
	if (probing_) return;
	const int pick = best_index();
	if (pick < 0) return;
	auto is_http = [](const std::string &url) {
		return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
	};
	const int budget = std::max(0, system_profile::values().probe_streams);
	if (budget == 0 || !is_http(streams_[pick].playable_url())) {
		play(static_cast<size_t>(pick));
		return;
	}

	std::vector<int> order{ pick };
	std::vector<int> ranked = visible_;
	if (smart_settings_.sorting) {
		std::stable_sort(ranked.begin(), ranked.end(), [&](int a, int b) {
			return smart::preferred(assessments_[a], assessments_[b], smart_settings_.preferred_height);
		});
	}
	for (int index : ranked) {
		if ((int)order.size() >= std::max(1, budget)) break;
		if (index == pick) continue;
		if (assessments_[index].rating == smart::Rating::Unsupported) continue;
		if (!smart::credible(assessments_[index])) continue;
		if (streams_[index].playable_url().empty()) continue;
		if (std::find(order.begin(), order.end(), index) != order.end()) continue;
		order.push_back(index);
	}

	probing_ = true;
	probe_order_ = order;
	probe_ok_.clear();
	probe_pending_ = 0;
	probe_deadline_ = platform::now() + 2.5;
	const int gen = ++probe_gen_;
	const std::weak_ptr<int> alive = alive_;
	for (int index : order) {
		if (!is_http(streams_[index].playable_url())) {
			probe_ok_[index] = true; // a magnet is checked by the torrent engine
			continue;
		}
		probe_pending_++;
		http::Request request;
		request.method = "HEAD";
		request.url = streams_[index].playable_url();
		request.headers = streams_[index].request_headers;
		request.max_body = 1;
		http::send(request, [this, alive, gen, index](http::Response &response) {
			if (alive.expired() || gen != probe_gen_) return;
			probe_pending_--;
			const int status = response.status;
			bool usable = false;
			if (response.error.empty()) {
				if (status >= 200 && status < 400) usable = true;
				else if (status == 405 || status == 501) usable = true; // HEAD unsupported does not mean dead
			}
			probe_ok_[index] = usable;
			const std::string why = usable ? "reachable"
					: !response.error.empty() ? response.error : "HTTP " + std::to_string(status);
			platform::log("play best: probe %d -> %s", index, why.c_str());
			if (probe_pending_ <= 0) finish_probe();
		});
	}
	if (probe_pending_ == 0) finish_probe(); // only magnets: the engine checks them
}

void DetailsScreen::finish_probe() {
	if (!probing_) return;
	probing_ = false;
	++probe_gen_; // late answers for this batch are ignored
	for (int index : probe_order_) {
		const auto it = probe_ok_.find(index);
		if (it != probe_ok_.end() && it->second) {
			play(static_cast<size_t>(index));
			return;
		}
	}
	play_best_note_ = "No checked source answered. The list is ranked; choose one to try.";
	toast_.show(play_best_note_, true);
	actions_focused_ = false;
	filter_focused_ = false;
	column_ = 1;
}

void DetailsScreen::resolve_native() {
	const int gen = ++native_gen_;
	// Saved state is read once per title, from the profile's own collections.
	collections::Entry saved;
	saved.meta_id = target_.meta_id;
	saved.type = target_.type;
	saved.title = target_.name;
	saved_watch_later_ = collections::contains(collections::Kind::WatchLater, saved);
	saved_favorite_ = collections::contains(collections::Kind::Favorites, saved);
	native_sources_.clear();
	native_card_ = Card();
	native_loading_ = false;
	native_title_only_ = 0;
	native_note_.clear();
	// One shared resolver answers for every permitted provider, whatever the
	// title's origin: an IMDb id when there is one, otherwise the strict
	// legacy fallback the resolver applies (exact title, type and known year).
	media_resolver::Target target;
	target.meta_id = meta_.id.empty() ? target_.meta_id : meta_.id;
	target.imdb_id = meta_.id.rfind("tt", 0) == 0 ? meta_.id : "";
	target.title = meta_.name.empty() ? target_.name : meta_.name;
	target.type = target_.type;
	target.year = media_resolver::year_from_text(meta_.release_info);
	if (target.year == 0) target.year = media_resolver::year_from_text(meta_.released);
	target.season = id_part(video_id_, 1);
	target.episode = id_part(video_id_, 2);
	if (const LibraryItem *item = stremio().library_item(target_.meta_id)) {
		// A saved position (milliseconds) travels to a confidently matched
		// version, so an entry whose add-on is gone resumes where it stopped.
		target.resume_ticks = item->time_offset * 10000;
		if (target.title.empty()) target.title = item->name;
	}
	std::weak_ptr<int> alive = alive_;
	native_loading_ = true;
	media_resolver::resolve(target, alive, [this, gen, alive](media_resolver::Outcome outcome) {
		if (alive.expired() || gen != native_gen_) return; // stale answer
		native_loading_ = false;
		native_note_ = outcome.note;
		for (const media_resolver::Source &source : outcome.sources) {
			CardSource converted;
			converted.provider_id = source.connection_id;
			converted.item_id = source.item_id;
			converted.label = source.label;
			converted.type = source.type;
			converted.meta_id = source.item_id;
			converted.rating = source.rating;
			converted.library_id = source.library_id;
			converted.resume_ticks = source.resume_ticks;
			native_sources_.push_back(std::move(converted));
			if (source.confidence != media_resolver::Confidence::IDENTIFIED) native_title_only_++;
		}
		if (native_sources_.empty()) return;
		native_card_ = Card();
		native_card_.title = target_.name;
		native_card_.subtitle = meta_.release_info;
		native_card_.type = target_.type;
		native_card_.meta_id = target_.meta_id;
		for (const CardSource &source : native_sources_) {
			if (!source.rating.empty()) native_card_.age_rating = source.rating;
		}
		if (!target_.images.empty()) native_card_.images.push_back(target_.images.front());
		native_card_.sources = native_sources_;
		if (native_title_only_ == (int)native_sources_.size()) {
			toast_.show(native_sources_.size() == 1
					? "Possible match on " + native_sources_[0].label + " \xE2\x80\x94 confirm it before playing"
					: "Possible matches on " + std::to_string(native_sources_.size()) + " servers \xE2\x80\x94 confirm one",
					true);
		} else {
			toast_.show(native_sources_.size() == 1 ? "Already on " + native_sources_[0].label
															: media_resolver::describe(outcome));
		}
	});
}

void DetailsScreen::remember_native(const CardSource &source) {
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
		match.season = id_part(video_id_, 1);
		match.episode = id_part(video_id_, 2);
	}
	confirmed_matches::remember(target_.meta_id, match);
}

void DetailsScreen::play_native_source(int index) {
	if (index < 0 || index >= (int)native_sources_.size()) return;
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	remember_native(native_sources_[index]);
	provider_play::open(fonts_, nav_, native_card_, native_sources_[index],
			[this](const std::string &error) { toast_.show(error, true); }, alive_);
}

void DetailsScreen::open_native_sources() {
	if (native_sources_.empty()) return;
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	if (native_sources_.size() == 1) {
		remember_native(native_sources_[0]);
		provider_play::open(fonts_, nav_, native_card_, native_sources_[0],
				[this](const std::string &error) { toast_.show(error, true); }, alive_);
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
	if (native_sources_.size() > 1 || uncertain) {
		// Never pick one server for the owner when several hold the episode, and
		// never auto-play a title-year match without asking.
		toast_.show(uncertain ? "Matched by title only. Choose Servers to confirm the right copy."
														: std::to_string(native_sources_.size()) + " servers have this. Choose Servers to pick one.",
				true);
		actions_focused_ = true;
		action_ = 2;
		return true;
	}
	remember_native(native_sources_[0]);
	provider_play::open(fonts_, nav_, native_card_, native_sources_[0],
			[this](const std::string &error) { toast_.show(error, true); }, alive_);
	return true;
}

void DetailsScreen::maybe_autoplay() {
	if (!play_best_pending_ || !streams_done_) return;
	play_best_pending_ = false;
	const int pick = best_index();
	if (prefer_native(pick) && try_native()) return;
	if (pick >= 0) {
		begin_probe_or_play();
		return;
	}
	if (try_native()) return;
	play_best_note_ = streams_.empty() ? "No sources were returned for this title."
			: "No confidently compatible source. The list is ranked; choose one to try.";
	toast_.show(play_best_note_, true);
	actions_focused_ = false;
	filter_focused_ = false;
	column_ = 1;
}

std::vector<float> DetailsScreen::filter_widths() {
	std::vector<float> w;
	for (const char *label : RESOLUTION_LABELS)
		w.push_back(std::max(chip_min_w(), ui::chip_width(fonts_.body, label)));
	return w;
}

void DetailsScreen::play(size_t index) {
	if (!playable_rating()) {
		toast_.show("Blocked by this profile's age rating limit.", true);
		return;
	}
	probing_ = false;
	++probe_gen_; // a late probe result must not pick a different source
	const StreamItem &stream = streams_[index];
	if (assessments_[index].rating == smart::Rating::Unsupported) {
		toast_.show(assessments_[index].reason, true);
		return;
	}
	play_best_note_.clear();
	PlayerScreen::Args args;
	args.stream = stream;
	if (smart_settings_.fallback) {
		auto alternatives = visible_;
		std::stable_sort(alternatives.begin(), alternatives.end(), [&](int a, int b) {
			return smart::preferred(assessments_[a], assessments_[b], smart_settings_.preferred_height);
		});
		std::vector<std::string> seen{ stream.playable_url() };
		for (int candidate : alternatives) {
			if (assessments_[candidate].rating == smart::Rating::Unsupported) continue;
			const auto url = streams_[candidate].playable_url();
			if (url.empty() || std::find(seen.begin(), seen.end(), url) != seen.end()) continue;
			args.fallback.push_back(streams_[candidate]);
			seen.push_back(url);
			if (args.fallback.size() == 2) break;
		}
	}
	args.meta_id = target_.meta_id;
	args.type = target_.type;
	args.video_id = video_id_;
	args.title = target_.name;
	if (has_meta_) {
		args.has_meta = true;
		args.meta = meta_;
		if (const Video *v = meta_.find_video(video_id_)) {
			if (target_.type == "series") args.subtitle = MetaItem::video_label(*v);
		}
	}
	nav_.push(std::unique_ptr<Screen>(new PlayerScreen(fonts_, nav_, args)));
}

void DetailsScreen::toggle_library() {
	Stremio &s = stremio();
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
	if (index == 0) return streams_loading_ ? "Finding best\xE2\x80\xA6" : probing_ ? "Checking sources\xE2\x80\xA6" : "Play Best";
	if (index == 1) return "Sources";
	if (index == 2) return saved_watch_later_ ? "In Watch later" : "Watch later";
	if (index == 3) return saved_favorite_ ? "In Favorites" : "Favorite";
	return "Sources";
}

void DetailsScreen::toggle_collection(bool favorite) {
	collections::Entry entry;
	entry.rating = has_meta_ ? meta_.certification : std::string();
	entry.meta_id = target_.meta_id;
	entry.type = target_.type;
	entry.title = target_.name.empty() ? meta_.name : target_.name;
	entry.year = media_resolver::year_from_text(meta_.release_info);
	entry.poster = target_.poster.empty() ? meta_.poster : target_.poster;
	bool &flag = favorite ? saved_favorite_ : saved_watch_later_;
	const collections::Kind kind = favorite ? collections::Kind::Favorites : collections::Kind::WatchLater;
	if (collections::contains(kind, entry)) {
		collections::remove(kind, entry);
		flag = false;
		toast_.show(favorite ? "Removed from Favorites" : "Removed from Watch later");
	} else if (collections::add(kind, entry)) {
		flag = true;
		toast_.show(favorite ? "Saved to Favorites" : "Saved to Watch later");
	}
}

void DetailsScreen::update(double dt, uint32_t pressed) {
	pressed |= hint_press_;
	hint_press_ = 0;
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (probing_ && platform::now() >= probe_deadline_) finish_probe();
	{
		const std::string policy = access_policy::fingerprint(profile_controls::current());
		if (policy_signature_.empty()) {
			policy_signature_ = policy;
		} else if (policy != policy_signature_) {
			policy_signature_ = policy;
			resolve_native(); // servers only: Stremio streams carry no per-copy rule
		}
	}
	if (pressed & platform::BUTTON_TRIANGLE) play_best();
	if (pressed & platform::BUTTON_OPTIONS) {
		if (!provider_error_.empty()) toast_.show(provider_error_, true);
		else if (column_ == 1 && !visible_.empty()) {
			const auto &stream = streams_[visible_[streams_list_.selected]];
			const auto details = clean(stream.details());
			if (!details.empty()) toast_.show(details);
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
		const int count = c == 0 ? (int)meta_.videos.size() : source_row_count();
		const float content_h = count > 0 ? count * (row_h() + row_gap()) - row_gap() : 0;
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
		const float sx = has_episodes ? margin_x() + S(520) + S(48) : margin_x();
		const float view = W - margin_x() - sx - caps_w() - 2 * box_pad();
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
#if !defined(STREMIO_PS4)
		if (mouse_base >= 0) ui::mouse_target(mouse_base + (int)i, x, ry, w, row_h());
#endif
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
			const float f = (int)i == hover_filter_ ? 1.0f
					: (i < filter_focus_.size() ? filter_focus_[i] : 0.0f);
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
	ui::kbd(r, fonts_.small, ui::Prompt::R1, kx + ui::kbd_width(fonts_.small, ui::Prompt::L1) + S(8), hy);
	ui::kbd(r, fonts_.small, ui::Prompt::L1, kx, hy);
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
	const float gap = S(16);
	const std::string labels[4] = { action_label(0), action_label(1), action_label(2), action_label(3) };
	const float widths[4] = {
		std::max(S(250), fonts_.card_title.measure("Finding best\xE2\x80\xA6") + S(86)),
		std::max(S(196), fonts_.card_title.measure("Sources") + S(64)),
		std::max(S(196), fonts_.card_title.measure(labels[2]) + S(56)),
		std::max(S(180), fonts_.card_title.measure(labels[3]) + S(56)),
	};
	float bx = x;
	for (int i = 0; i < action_count(); i++) {
		const float bw = widths[i];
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
			r.text(fonts_.card_title, action_label(0), bx + S(54), cy + fonts_.card_title.size() * 0.36f, theme::PRIMARY_CONTENT);
		} else {
			prism::glass(r, bx, y, bw, h, R, 0.55f + 0.20f * f, 0.22f * f, theme::SECONDARY, 0.22f + 0.20f * f);
			r.text(fonts_.card_title, action_label(i), bx + (bw - fonts_.card_title.measure(action_label(i))) / 2,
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
	// The title's own artwork, edge to edge, under the cinematic scrims. When
	// there is none at all, the title's generated tile stands in for it: never
	// a black screen, never a broken picture.
	if (!prism::backdrop(r, art_, margin_x(), 1.0f)) {
		// No art anywhere: the themed wash stays, and a poster-shaped generated
		// tile sits beside the text where the backdrop would have been.
		const float tile_w = S(400), tile_h = tile_w * 1.5f;
		draw_title_tile(r, fonts_, target_.name, W - tile_w - S(120), S(120), tile_w, tile_h);
	}
	r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.16f));

	// Rating badge above the title, as on the Home hero.
	if (has_meta_ && meta_.imdb_rating > 0) {
		char rating[32];
		snprintf(rating, sizeof rating, "IMDb %.1f", meta_.imdb_rating);
		ui::badge(r, fonts_.small, rating, margin_x(), S(62), theme::ACCENT, theme::ACCENT_CONTENT);
	}
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(target_.name, W - 2 * margin_x()), margin_x(), S(148), theme::BASE_CONTENT);
	std::string info = target_.type.empty() ? "" : type_label(target_.type);
	const std::string detail = has_meta_ ? meta_.info_line() : std::string();
	const std::string line = detail.empty() ? target_.release_info : detail;
	if (!line.empty()) info += "  \xC2\xB7  " + line;
	const float info_w = r.text(fonts_.body, fonts_.body.ellipsize(info, S(1100)), margin_x(), S(192), theme::BASE_CONTENT_MUTED);
	if (stremio().in_library(target_.meta_id)) {
		const float bx = margin_x() + info_w + (info.empty() ? 0 : S(20));
		const float by = S(192) - fonts_.body.size() * 0.36f - ui::badge_height(fonts_.small) / 2;
		ui::badge(r, fonts_.small, "In library", bx, by, theme::ACCENT, theme::ACCENT_CONTENT);
	}
	if (!meta_error_.empty() && !has_meta_) {
		r.text(fonts_.body, "Couldn't load details: " + meta_error_, margin_x(), S(236), theme::ERROR);
	}
	float sy = S(232);
	for (const std::string &line : fonts_.body.wrap(description_, S(980), 3)) {
		r.text(fonts_.body, line, margin_x(), sy, theme::fade(theme::BASE_CONTENT, 0.94f));
		sy += S(31);
	}

	draw_actions(r, margin_x(), actions_top());

	const bool has_episodes = has_meta_ && meta_.videos.size() > 1;
	float streams_x = margin_x();
	if (has_episodes) {
		const float ew = S(520);
		r.text(fonts_.section, "Episodes", margin_x(), lists_top(), theme::BASE_CONTENT);
		std::vector<ListRow> rows;
		int active = -1;
		for (size_t i = 0; i < meta_.videos.size(); i++) {
			rows.push_back({ clean(MetaItem::video_label(meta_.videos[i])) });
			if (meta_.videos[i].id == video_id_) active = (int)i;
		}
					draw_list(r, episodes_list_, rows, active, margin_x(), list_y(), ew, list_h(),
#if !defined(STREMIO_PS4)
					DETAILS_MOUSE_EPISODE_BASE
#else
					-1
#endif
			);
		streams_x = margin_x() + ew + S(48);
	}

	// Sources: a count, and whether filtering is hiding anything.
	int hidden = 0;
	for (const auto &a : assessments_) hidden += a.rating == smart::Rating::Unsupported;
	const std::string sources_title = "Sources  \xC2\xB7  " + std::to_string(source_row_count()) +
			(hidden > 0 && !show_unsupported_ ? " shown, " + std::to_string(hidden) + " unsupported hidden" : " sources");
	// The short form is used when the long one would have to be cut off.
	const std::string sources_short = "Sources  \xC2\xB7  " + std::to_string(source_row_count()) +
			(hidden > 0 && !show_unsupported_ ? " \xC2\xB7  " + std::to_string(hidden) + " hidden" : " sources");
	const float sw = W - margin_x() - streams_x;
	// The ranking note sits at the right end of the same line, so the title is
	// measured against the space that is left. Without this the two printed on
	// top of each other whenever the title was long.
#if defined(STREMIO_PS4)
	const std::string ranked = "Ranked for this PS4";
#else
	const std::string ranked = "Ranked for this PC";
#endif
	const float ranked_w = fonts_.small.measure(ranked);
	const float title_room = std::max(S(120), sw - ranked_w - S(18));
	const std::string shown_title = fonts_.section.measure(sources_title) > title_room ? sources_short : sources_title;
	r.text(fonts_.section, fonts_.section.ellipsize(shown_title, title_room), streams_x, lists_top(), theme::BASE_CONTENT);
	r.text(fonts_.small, ranked, streams_x + sw - ranked_w, lists_top(), theme::BASE_CONTENT_MUTED);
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
		const int minutes = (int)(source.resume_ticks / 600000);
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
		if (i == best_index()) {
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
		const std::string title = only_torrents(streams_) ? "Torrent streams only" : "No playable sources";
		r.text(fonts_.section, title, streams_x + (sw - fonts_.section.measure(title)) / 2, streams_y + S(58),
				theme::BASE_CONTENT);
		const std::string why = only_torrents(streams_)
				? std::string("This build cannot play torrents: the torrent engine is not built for Windows yet.")
				: play_best_note_.empty() ? (streams_status_.empty() ? "Your add-ons returned nothing for this selection."
				: clean(streams_status_)) : play_best_note_;
		const std::string why_shown = fonts_.body.ellipsize(why, sw - S(48));
		r.text(fonts_.body, why_shown, streams_x + (sw - fonts_.body.measure(why_shown)) / 2, streams_y + S(106),
				theme::BASE_CONTENT_MUTED);
		const std::string next = has_episodes ? "Pick another episode, or check Settings \xE2\x86\x92 Add-ons & Catalogs"
				: "Check Settings \xE2\x86\x92 Add-ons & Catalogs";
		r.text(fonts_.small, next, streams_x + (sw - fonts_.small.measure(next)) / 2, streams_y + S(150),
				theme::BASE_CONTENT_MUTED);
	} else {
		draw_list(r, streams_list_, rows, -1, streams_x, streams_y, sw, streams_h,
#if !defined(STREMIO_PS4)
				DETAILS_MOUSE_STREAM_BASE
#else
				-1
#endif
		);
	}

	const bool saved = stremio().in_library(target_.meta_id);
	ui::hint_buttons(r, fonts_.small,
			{ { ui::Prompt::Accept, actions_focused_ ? action_label(action_) : column_ == 0 ? "Episode" : "Play" },
				{ ui::Prompt::Square, show_unsupported_ ? "Hide unsupported" : "Show all" },
				{ ui::Prompt::Triangle, saved ? "Remove from library" : "Add to library" },
				{ ui::Prompt::Back, "Back" } },
			margin_x(), H - S(36), ui::MOUSE_HINTS + 200, hint_hover_);
	toast_.draw(r, fonts_.body, W / 2, H - S(120));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
}
