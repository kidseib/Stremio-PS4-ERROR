#include "view_all_screen.h"

#include "../core/access_policy.h"
#include "../core/collections.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../core/unified.h"
#include "../providers/jellyfin.h"
#include "../platform/platform.h"
#include "../providers/provider.h"
#include "components.h"
#include "nav_policy.h"
#include "provider_details_screen.h"
#include "source_picker.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

using theme::S;

// The window's own width: a rect or toast placed from it never falls outside
// a small window, whatever the interface scale.
float W() { return theme::canvas_w(); }
const int PAGE = 24; // titles per request; the cursor advances by what arrived
// The page has no rail, so its margin follows the window: never more than a
// sixteenth of it, and never so wide that the grid has no room.
float margin_x() { return std::min(S(96), W() * 0.0625f); }
float view_w() { return W() - margin_x() * 2; }
float title_baseline() { return S(74); }
float grid_top() { return S(142); }
float bottom() { return theme::canvas_h() - S(64); }
float view_h() { return bottom() - grid_top(); }
float gap() { return S(28); }
float row_gap() { return S(20); }
float caption_h() { return S(84); }
// The same rule as the poster grid: whole cards that follow the scale, centred.
theme::Grid grid() { return theme::grid(view_w(), S(150), gap(), S(420)); }
int columns() { return grid().columns; }
float card_w() { return grid().card_w; }
float grid_left() { return margin_x() + (view_w() - grid().used) / 2; }
float card_h() { return card_w() * 1.5f; }
float cell_h() { return card_h() + caption_h(); }
float pitch() { return cell_h() + row_gap(); }

int video_part(const std::string &id, int part) {
	size_t start = 0;
	for (int i = 0; i < part; i++) {
		size_t colon = id.find(':', start);
		if (colon == std::string::npos) return -1;
		start = colon + 1;
	}
	try {
		return std::stoi(id.substr(start));
	} catch (...) {
		return -1;
	}
}

unified::Item stremio_entry(const LibraryItem &item) {
	unified::Item entry;
	entry.kind = unified::Kind::STREMIO;
	entry.connection_label = "Stremio";
	entry.item_id = item.id;
	entry.meta_id = item.id;
	entry.video_id = item.resume_video_id();
	entry.title = item.name;
	entry.subtitle = item.episode_label();
	entry.type = item.type;
	entry.progress = item.progress();
	entry.age_rating = access_policy::effective_certification(item.id, item.certification);
	if (item.id.rfind("tt", 0) == 0) entry.imdb_id = item.id;
	if (item.type == "series" && !entry.video_id.empty()) {
		entry.season = video_part(entry.video_id, 1);
		entry.episode = video_part(entry.video_id, 2);
	}
	const std::vector<std::string> images = item.poster_images();
	if (!images.empty()) entry.image_url = images.front();
	const std::vector<std::string> wide = item.landscape_images();
	if (!wide.empty()) entry.backdrop_url = wide.front();
	entry.added_at = item.temp || item.removed ? 0 : item.created_at;
	return entry;
}

unified::Item jellyfin_entry(const providers::Connection &connection, const jellyfin::Item &item) {
	unified::Item entry;
	entry.kind = unified::Kind::CONNECTION;
	entry.connection_id = connection.id;
	entry.connection_label = connection.label;
	entry.item_id = item.id;
	entry.title = item.name;
	entry.subtitle = item.episode_label();
	entry.type = item.is_episode() ? "episode" : item.is_series() ? "series" : "movie";
	entry.imdb_id = item.imdb_id;
	entry.tmdb_id = item.tmdb_id;
	entry.tvdb_id = item.tvdb_id;
	entry.series_imdb_id = item.series_imdb_id;
	entry.series_tmdb_id = item.series_tmdb_id;
	entry.series_tvdb_id = item.series_tvdb_id;
	entry.season = item.season;
	entry.episode = item.episode;
	entry.year = item.year;
	entry.progress = (float)item.progress();
	entry.age_rating = item.official_rating;
	entry.position_ticks = item.position_ticks;
	if (!item.image_tag.empty()) {
		entry.image_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 480, false,
				connection.id);
	}
	if (!item.backdrop_tag.empty()) {
		entry.backdrop_url = jellyfin::artwork_url(connection.base_url, item.id, item.backdrop_tag, 1280, true,
				connection.id);
	}
	entry.overview = item.overview;
	entry.added_at = item.date_created;
	return entry;
}

bool movie(const unified::Item &i) { return i.type == "movie"; }
bool show(const unified::Item &i) { return i.type == "series"; }

} // namespace

const char *ViewAllScreen::mode_key(Mode mode) {
	switch (mode) {
		case Mode::Recent: return "recently-added";
		case Mode::Movies: return "movies";
		case Mode::Shows: return "shows";
		case Mode::Continue: return "continue-watching";
		case Mode::WatchLater: return "watch-later";
		case Mode::Favorites: return "favorites";
	}
	return "recently-added";
}

ViewAllScreen::Mode ViewAllScreen::mode_from_key(const std::string &key) {
	if (key == "movies") return Mode::Movies;
	if (key == "shows") return Mode::Shows;
	if (key == "continue-watching") return Mode::Continue;
	if (key == "watch-later") return Mode::WatchLater;
	if (key == "favorites") return Mode::Favorites;
	return Mode::Recent;
}

ViewAllScreen::ViewAllScreen(Fonts &fonts, Navigator &nav, std::string title, Mode mode)
	: fonts_(fonts), nav_(nav), title_(std::move(title)), mode_(mode) {
	policy_signature_ = access_policy::fingerprint(profile_controls::current());
	seed_local();
	if (mode_ != Mode::WatchLater && mode_ != Mode::Favorites) {
		if (mode_ == Mode::Continue) seed_resume();
		else seed_provider_views();
	}
	finished_seeding_ = true;
	rebuild_cards(false);
	pump();
}

#if !defined(STREMIO_PS4)
namespace {
const int VIEW_ALL_MOUSE_CARD_BASE = 1000;
}

void ViewAllScreen::mouse_hover(int target) {
	if (menu_.active()) {
		menu_.mouse_hover(target);
		return;
	}
	if (target < VIEW_ALL_MOUSE_CARD_BASE) return;
	const int i = target - VIEW_ALL_MOUSE_CARD_BASE;
	if (i >= 0 && i < (int)cards_.size()) selected_ = i;
}

bool ViewAllScreen::mouse_click(int target) {
	if (menu_.active()) {
		menu_.mouse_click(target);
		return false;
	}
	if (target < VIEW_ALL_MOUSE_CARD_BASE) return false;
	mouse_hover(target);
	return selected_ >= 0 && selected_ < (int)cards_.size();
}

void ViewAllScreen::mouse_wheel(float delta) {
	if (delta == 0 || cards_.empty()) return;
	const int rows = ((int)cards_.size() + columns() - 1) / columns();
	const float content_h = rows * pitch() - (pitch() - cell_h());
	const float max_extra = std::max(0.0f, content_h - view_h() - scroll_);
	wheel_scroll_ = std::clamp(wheel_scroll_ - delta * S(90), 0.0f, max_extra);
}
#endif

bool ViewAllScreen::accepts(const unified::Item &item) const {
	const profile_controls::Settings &rules = profile_controls::current();
	if (!access_policy::rating_allowed(rules, access_policy::effective_certification(item.meta_id, item.age_rating))) return false;
	if (item.kind == unified::Kind::STREMIO && !access_policy::stremio_allowed(rules)) return false;
	if (item.kind == unified::Kind::CONNECTION && !item.connection_id.empty() &&
			!rules.can_open_service(item.connection_id))
		return false;
	if (mode_ == Mode::Movies) return movie(item);
	if (mode_ == Mode::Shows) return show(item);
	return true;
}

std::string ViewAllScreen::empty_text() const {
	switch (mode_) {
		case Mode::Movies: return "No films across your sources yet.";
		case Mode::Shows: return "No shows across your sources yet.";
		case Mode::Continue: return "Nothing is in progress across your sources.";
		case Mode::WatchLater: return "Nothing saved for later.";
		case Mode::Favorites: return "No favorites yet.";
		case Mode::Recent: break;
	}
	return "Nothing across your sources yet.";
}

void ViewAllScreen::seed_local() {
	Stremio &s = stremio();
	if (mode_ == Mode::WatchLater || mode_ == Mode::Favorites) {
		const collections::Kind kind = mode_ == Mode::WatchLater ? collections::Kind::WatchLater
																  : collections::Kind::Favorites;
		for (const collections::Entry &e : collections::list(kind)) {
			// A saved server entry cannot prove its library provenance, so it is
			// left out while a library allowlist is active.
			if (!e.provider_id.empty() && access_policy::any_library_restricted(profile_controls::current())) continue;
			unified::Item item;
			item.kind = e.provider_id.empty() ? unified::Kind::STREMIO : unified::Kind::CONNECTION;
			item.connection_id = e.provider_id;
			item.connection_label = e.provider_id.empty() ? "Stremio" : "Saved";
			item.item_id = e.item_id.empty() ? e.meta_id : e.item_id;
			item.meta_id = e.meta_id;
			item.title = e.title;
			item.type = e.type;
			item.year = e.year;
			item.age_rating = e.rating;
			item.image_url = e.poster;
			if (!accepts(item)) continue;
			items_.push_back(std::move(item));
		}
		return;
	}
	if (!s.logged_in() || !access_policy::stremio_allowed(profile_controls::current())) return;
	if (mode_ == Mode::Continue) {
		for (const LibraryItem *item : s.continue_watching()) {
			unified::Item entry = stremio_entry(*item);
			if (accepts(entry)) items_.push_back(std::move(entry));
		}
		return;
	}
	for (const LibraryItem *item : s.library("", Stremio::LibrarySort::LAST_WATCHED)) {
		if (item->is_in_continue_watching()) continue;
		unified::Item entry = stremio_entry(*item);
		if (accepts(entry)) items_.push_back(std::move(entry));
	}
}

void ViewAllScreen::seed_resume() {
	std::weak_ptr<int> weak = alive_;
	const int gen = generation_;
	// The guard drops everything from a replaced request.
	auto done = [this, weak, gen](const providers::Connection &connection, bool ok,
						 std::vector<jellyfin::Item> &items) {
		if (weak.expired() || gen != generation_) return;
		if (!ok) return;
		std::vector<unified::Item> batch;
		for (const jellyfin::Item &item : items) {
			unified::Item entry = jellyfin_entry(connection, item);
			if (accepts(entry)) batch.push_back(std::move(entry));
		}
		append(std::move(batch));
		rebuild_cards(true);
	};
	for (const providers::Connection &connection : providers::store().all()) {
		const profile_controls::Settings settings = profile_controls::current();
		if (!providers::supports(connection, providers::CAP_PROGRESS) ||
				!unified::included(connection, settings))
			continue;
		jellyfin::fetch_resume(connection, 60,
				[connection, done](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
					done(connection, ok, items);
				});
	}
}

void ViewAllScreen::seed_provider_views() {
	std::weak_ptr<int> weak = alive_;
	const int gen = generation_;
	const profile_controls::Settings settings = profile_controls::current();
	int watching = 0;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!providers::supports(connection, providers::CAP_BROWSE) || !unified::included(connection, settings))
			continue;
		watching++;
		jellyfin::fetch_views(connection,
				[this, weak, gen, settings, connection](bool ok, std::vector<jellyfin::Library> &views,
						const std::string &error) {
					if (weak.expired() || gen != generation_) return;
					if (!ok) {
						status_ = error.empty() ? "A server's libraries could not be listed." : error;
						status_is_error_ = true;
						return;
					}
					for (const jellyfin::Library &view : views) {
						if (!view.browsable()) continue;
						if (!access_policy::library_allowed(profile_controls::current(),
									access_policy::library_key(connection.id, view.id))) continue;
						Feed feed;
						feed.connection = connection;
						feed.label = connection.label + "  \xC2\xB7  " + view.name;
						feed.view_id = view.id;
						feeds_.push_back(std::move(feed));
					}
					if (feeds_.empty() && finished_seeding_) status_ = empty_text();
					pump();
				});
	}
	if (!watching && finished_seeding_) status_ = empty_text();
}

void ViewAllScreen::request_page(int feed_index) {
	if (feed_index < 0 || feed_index >= (int)feeds_.size()) return;
	Feed &feed = feeds_[feed_index];
	feed.requesting = true;
	inflight_++;
	std::weak_ptr<int> weak = alive_;
	const int gen = generation_;
	const std::string type = mode_ == Mode::Movies ? "Movie" : mode_ == Mode::Shows ? "Series" : "";
	const int offset = feed.offset;
	auto finish = [this, weak, gen, feed_index, offset](bool ok, std::vector<jellyfin::Item> &items,
			const std::string &error) {
				inflight_ = std::max(0, inflight_ - 1);
				if (weak.expired() || gen != generation_) return;
				if (feed_index >= (int)feeds_.size()) return;
				Feed &feed = feeds_[feed_index];
				feed.requesting = false;
				if (!ok) {
					feed.failed = true;
					status_ = error.empty() ? "A library page could not be loaded." : error;
					status_is_error_ = true;
					return;
				}
				feed.offset = offset + (int)items.size();
				if ((int)items.size() < PAGE) feed.exhausted = true;
				std::vector<unified::Item> batch;
				const profile_controls::Settings &rules = profile_controls::current();
			for (const jellyfin::Item &item : items) {
				if (!access_policy::library_id_allowed(rules, feed.connection.id, item.library_id)) continue;
				if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
					unified::Item entry = jellyfin_entry(feed.connection, item);
					if (!accepts(entry)) continue;
					batch.push_back(std::move(entry));
				}
				append(std::move(batch));
				rebuild_cards(true);
				status_is_error_ = false;
				if (demand_ || cards_.size() < (std::size_t)PAGE) {
					demand_ = false;
					pump();
				}
		};
	// Recently Added must page in addition-date order. Every other mode keeps
	// the server's stable title order so Continue Watching and Browse do not
	// reshuffle between pages.
	if (mode_ == Mode::Recent) {
		jellyfin::fetch_latest_page(feed.connection, feed.view_id, offset, PAGE, finish);
		return;
	}
	jellyfin::fetch_items_typed(feed.connection, feed.view_id, type, offset, PAGE, finish);
}

void ViewAllScreen::pump() {
	int guard = 0;
	while (inflight_ < 2 && guard++ < 8) {
		int next = -1;
		for (int step = 0; step < (int)feeds_.size(); step++) {
			const int index = (start_cursor_ + step) % feeds_.size();
			const Feed &candidate = feeds_[index];
			if (!candidate.requesting && !candidate.exhausted && !candidate.failed) {
				next = index;
				start_cursor_ = (index + 1) % feeds_.size();
				break;
			}
		}
		if (next < 0) return;
		request_page(next);
	}
}

void ViewAllScreen::append(std::vector<unified::Item> items) {
	std::set<std::string> seen;
	for (const unified::Item &existing : items_) {
		if (!existing.connection_id.empty()) seen.insert(existing.connection_id + "\n" + existing.item_id);
		else seen.insert("stremio\n" + existing.item_id);
	}
	for (unified::Item &item : items) {
		const std::string key = (item.connection_id.empty() ? "stremio" : item.connection_id) + "\n" + item.item_id;
		if (!seen.insert(key).second) continue;
		items_.push_back(std::move(item));
	}
}

Card ViewAllScreen::card_for(const unified::Group &group) const {
	Card card;
	card.title = group.primary.title;
	card.subtitle = group.primary.subtitle;
	for (const unified::Item &source : group.sources) {
		if (source.progress > card.progress) card.progress = source.progress;
	}
	if (group.sources.size() == 1) {
		card.subtitle = group.primary.connection_label +
				(group.primary.subtitle.empty() ? "" : "  \xC2\xB7  " + group.primary.subtitle);
	} else {
		card.badge = std::to_string(group.sources.size()) + " sources";
	}
	if (!group.primary.image_url.empty()) {
		card.images.push_back(group.primary.image_url);
		if (const providers::Connection *c = providers::store().find(group.primary.connection_id)) {
			card.image_headers = jellyfin::auth_headers(*c);
		}
	}
	card.meta_id = group.primary.meta_id;
	card.imdb_id = group.primary.imdb_id;
	for (const unified::Item &member : group.sources) {
		if (card.meta_id.empty()) card.meta_id = member.meta_id;
		if (card.imdb_id.empty()) card.imdb_id = member.imdb_id;
	}
	if (card.meta_id.empty()) card.meta_id = card.imdb_id;
	std::string backdrop_url = group.primary.backdrop_url, overview = group.primary.overview;
	std::string art_connection = group.primary.connection_id;
	for (const unified::Item &source : group.sources) {
		if (backdrop_url.empty() && !source.backdrop_url.empty()) {
			backdrop_url = source.backdrop_url;
			art_connection = source.connection_id;
		}
		if (overview.empty()) overview = source.overview;
		if (card.meta_id.empty()) card.meta_id = source.meta_id;
		if (card.imdb_id.empty()) card.imdb_id = source.imdb_id;
	}
	if (!backdrop_url.empty()) {
		card.backdrop.push_back(backdrop_url);
		if (const providers::Connection *c = providers::store().find(art_connection)) {
			card.backdrop_headers = jellyfin::auth_headers(*c);
		}
	}
	card.overview = overview;
	card.type = group.primary.type;
	card.poster = group.primary.image_url;
	card.age_rating = group.primary.age_rating;
	for (const unified::Item &source : group.sources) {
		CardSource entry;
		entry.provider_id = source.connection_id;
		entry.item_id = source.item_id;
		entry.label = source.connection_label;
		entry.meta_id = source.meta_id;
		entry.video_id = source.video_id;
		entry.type = source.type;
		entry.season = source.season >= 0 ? source.season : group.primary.season;
		entry.episode = source.episode > 0 ? source.episode : group.primary.episode;
		entry.series_id = source.type == "series" ? source.item_id : source.series_id;
		entry.series_name = source.type == "series" ? source.title : std::string();
		entry.resume_ticks = source.position_ticks;
		card.sources.push_back(std::move(entry));
	}
	return card;
}

void ViewAllScreen::rebuild_cards(bool keep_selection) {
	if (mode_ == Mode::Recent) {
		// The same contract as Home: real addition dates only, newest first.
		// Undated entries are omitted rather than stamped with an invented
		// time or pushed into a shelf that claims to be chronological.
		items_.erase(std::remove_if(items_.begin(), items_.end(),
				[](const unified::Item &item) { return item.added_at <= 0; }), items_.end());
		std::stable_sort(items_.begin(), items_.end(), [](const unified::Item &a, const unified::Item &b) {
			if ((a.added_at > 0) != (b.added_at > 0)) return a.added_at > 0;
			if (a.added_at != b.added_at) return a.added_at > b.added_at;
			return a.title < b.title;
		});
	}
	groups_ = unified::group(items_, items_.size());
	std::string kept;
	if (keep_selection && selected_ >= 0 && selected_ < (int)cards_.size())
		kept = cards_[selected_].meta_id + "\n" + cards_[selected_].type;
	cards_.clear();
	for (const unified::Group &group : groups_) cards_.push_back(card_for(group));
	if (!cards_.empty()) {
		status_.clear();
		status_is_error_ = false;
	}
	else if (finished_seeding_ && inflight_ == 0) status_ = status_.empty() ? empty_text() : status_;
	selected_ = 0;
	if (!kept.empty()) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if (cards_[i].meta_id + "\n" + cards_[i].type == kept) {
				selected_ = i;
				break;
			}
		}
	}
	selected_ = std::clamp(selected_, 0, std::max(0, (int)cards_.size() - 1));
	focus_.assign(cards_.size(), 0.0f);
}

void ViewAllScreen::move(int dx, int dy) {
	wheel_scroll_ = 0; // the pad takes the list back from the pointer
	const int count = (int)cards_.size();
	if (count == 0) return;
	const int cols = columns();
	const int row = selected_ / cols, last_row = (count - 1) / cols;
	if (dx < 0) selected_ = std::max(0, selected_ - 1);
	if (dx > 0) selected_ = std::min(count - 1, selected_ + 1);
	if (dy < 0) selected_ = std::max(0, selected_ - cols);
	if (dy > 0) {
		if (row < last_row) selected_ = std::min(count - 1, selected_ + cols);
	}
	// Demand: a page is requested when the owner is within one screen-row of
	// the end, and only then does the loader keep going.
	if (selected_ / cols >= last_row - 1) {
		demand_ = true;
		pump();
	}
}

void ViewAllScreen::activate() {
        if (selected_ < 0 || selected_ >= (int)cards_.size()) return;
        Card copy = cards_[selected_];
        if (copy.meta_id.empty()) copy.meta_id = copy.imdb_id;
        if (!copy.meta_id.empty()) {
                if (const LibraryItem *item = stremio().library_item(copy.meta_id)) copy.images = item->landscape_images();
        }
        open_details(copy, fonts_, nav_);
}

void ViewAllScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (menu_.active()) {
		const int choice = menu_.update(dt, pressed);
		if (choice >= 0 && choice < (int)menu_items_.size()) {
			const ui::QuickMenu::Action action = menu_items_[choice].action;
			const std::string message = card_actions::run(action, menu_card_, fonts_, nav_);
			if (!message.empty()) toast_.show(message);
			if (mode_ == Mode::WatchLater || mode_ == Mode::Favorites) {
				items_.clear();
				groups_.clear();
				seed_local();
			}
			rebuild_cards(true);
		}
		return;
	}
	const profile_controls::Settings &rules = profile_controls::current();
	if (access_policy::fingerprint(rules) != policy_signature_) {
		policy_signature_ = access_policy::fingerprint(rules);
		items_.erase(std::remove_if(items_.begin(), items_.end(),
							[this](const unified::Item &item) { return !accepts(item); }),
				items_.end());
		rebuild_cards(true);
	}
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_ACCEPT) activate();
	if ((pressed & platform::BUTTON_TRIANGLE) && selected_ < (int)cards_.size()) {
		menu_card_ = cards_[selected_];
		menu_items_ = card_actions::menu(menu_card_);
		menu_.open(menu_items_);
		return;
	}
	if (pressed & platform::BUTTON_LEFT) move(-1, 0);
	if (pressed & platform::BUTTON_RIGHT) move(1, 0);
	if (pressed & platform::BUTTON_UP) move(0, -1);
	if (pressed & platform::BUTTON_DOWN) move(0, 1);
	for (int i = 0; i < (int)focus_.size(); i++) {
		focus_[i] = ui::approach(focus_[i], i == selected_ ? 1.0f : 0.0f, dt);
	}
	const int cols = columns();
	if (!cards_.empty()) {
		scroll_ = ui::follow(scroll_, (selected_ / cols) * pitch(), cell_h(), view_h(), dt);
		const int rows = ((int)cards_.size() + cols - 1) / cols;
		const float content_h = rows * pitch() - (pitch() - cell_h());
		wheel_scroll_ = std::clamp(wheel_scroll_, 0.0f, std::max(0.0f, content_h - view_h() - scroll_));
	}
}

void ViewAllScreen::draw(Renderer &r) {
	r.rect(0, 0, W(), theme::canvas_h(), theme::BASE_100);
	// The focused card is drawn last so it can overlap its neighbours.
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
			const float x = grid_left() + (i % columns()) * (card_w() + gap());
			const float y = grid_top() + (i / columns()) * pitch() - scroll_ - wheel_scroll_;
			if (y > bottom() || y + cell_h() < grid_top() - S(10)) continue;
			draw_poster(r, fonts_, cards_[i], x, y, card_w(), card_h());
#if !defined(STREMIO_PS4)
			ui::mouse_target(VIEW_ALL_MOUSE_CARD_BASE + i, x, y, card_w(), card_h());
#endif
		}
	}
	r.text(fonts_.page_header, title_, margin_x(), title_baseline(), theme::BASE_CONTENT);
	std::string meta = std::to_string(cards_.size()) + (cards_.size() == 1 ? " title" : " titles");
	if (inflight_ > 0) meta += "  \xC2\xB7  Loading more\xE2\x80\xA6";
	else if (!feeds_.empty() && std::all_of(feeds_.begin(), feeds_.end(), [](const Feed &f) { return f.exhausted; }))
		meta += "  \xC2\xB7  End of catalog";
	r.text(fonts_.small, meta, margin_x(), title_baseline() + S(34), theme::BASE_CONTENT_MUTED);
	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, view_w()), margin_x(), bottom() + S(30),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}
	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", "Play sources" }, { "\xE2\x96\xB3", "Actions" }, { "\xE2\x97\x8B", "Back" } },
			margin_x(), theme::canvas_h() - S(46));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
	menu_.draw(r, fonts_);
	toast_.draw(r, fonts_.body, W() / 2, theme::canvas_h() - S(96));
}
