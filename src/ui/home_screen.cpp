#include "home_screen.h"

#include "../core/collections.h"
#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "components.h"
#include "nav_policy.h"
#include "prism.h"
#include "provider_details_screen.h"
#include "provider_play.h"
#include "source_picker.h"
#include "theme.h"
#include "view_all_screen.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>

namespace {

using theme::S;

const float W = 1920;
const float HERO_EXPANDED = 460; // base px, scaled with S()
const float HERO_COLLAPSED = 96;
const float HERO_DELAY = 0.22f; // seconds before fetching the focused title's meta

// A stable hero-cache key. Native cards have no Stremio meta id, so using the
// empty string would make every server title share one panel (and one failed
// metadata request).
std::string hero_key(const Card &c) {
	if (!c.meta_id.empty()) return c.meta_id;
	if (!c.sources.empty()) return c.sources[0].provider_id + ":" + c.sources[0].item_id;
	return c.title + "|" + c.type;
}

float left() { return tabs::content_left(); }
float footer_top() { return 1080 - S(56); }
float view_w() { return tabs::content_right() - left(); }
float gap() { return S(22); }
// Seven posters at 100% with the rail open; the count follows the real content
// width, so collapsing the rail adds a column instead of stretching posters.
int columns() {
	const float target = S(170);
	return std::clamp((int)std::lround((view_w() + gap()) / (target + gap())), 5, 9);
}
float card_w() { return (view_w() - (columns() - 1) * gap()) / columns(); }
float card_h() { return card_w() * 1.5f; }
float row_title_h() { return S(38); }
float status_h() { return S(64); }
float row_gap() { return S(34); }
float pitch() { return row_title_h() + card_h() + poster_tile_caption_h() + row_gap(); }
// An opaque colour faded toward the canvas (PS4 text ignores fill alpha).
Color fade(const Color &c, float alpha) { return mix(theme::BASE_100, c, alpha); }

// Catalog rows arrive from an add-on before any screen policy is applied. Keep
// a restricted profile from seeing a poster it could not open, even while the
// row itself still loads or shows an error.
void filter_row_age(CardRow &row, const profile_controls::Settings &rules) {
	row.cards.erase(std::remove_if(row.cards.begin(), row.cards.end(),
							[&rules](const Card &card) {
								return !access_policy::rating_allowed(rules, access_policy::effective_certification(card.meta_id, card.age_rating));
							}),
			row.cards.end());
	if (row.selected >= (int)row.cards.size()) row.selected = row.cards.empty() ? 0 : (int)row.cards.size() - 1;
	if (row.cards.empty() && row.status.empty()) row.status = "Nothing here matches this profile's age limit.";
}

} // namespace

HomeScreen::HomeScreen(Fonts &fonts, Navigator &nav, bool stremio_only)
	: fonts_(fonts), navigator_(nav), stremio_only_(stremio_only),
		bar_(stremio_only ? tabs::TabBar(true) : tabs::TabBar(tabs::HOME)) {
	rebuild_rows();
}

HomeScreen::~HomeScreen() = default;

// --- data -> rows -----------------------------------------------------------------

void HomeScreen::rebuild_rows() {
	Stremio &s = stremio();
	seen_library_rev_ = s.library_rev;
	seen_board_rev_ = s.board_rev;
	seen_notifications_rev_ = s.notifications_rev;
	policy_signature_ = access_policy::fingerprint(profile_controls::current());
	if (stremio_only_) {
		rebuild_stremio_rows();
		return;
	}
	const std::string focused_key = focus_row_ >= 0 && focus_row_ < (int)rows_.size() ? rows_[focus_row_].key : "";

	std::map<std::string, CardRow *> previous;
	for (CardRow &row : rows_) previous.emplace(row.key, &row);
	std::vector<CardRow> rows;
	rows.reserve(s.board().size() + 3);

	// Prism's Home: categories belong to the app, not to one provider. The rows
	// below interleave every included source and merge confident duplicates.
	rebuild_prism_grouping();
	struct Category {
		std::string key, title, empty;
	};
	// 1.9.0: exactly four built-in rows, in this order. Movies and Shows were
	// artificial splits of the same library and are gone; the user-configured
	// add-on catalogs below keep their own order and visibility.
	const Category categories[] = {
		{ "continue-watching", "Continue Watching", "Nothing is in progress on your sources." },
		{ "watch-later", "Watch Later", "Save a title with Watch Later from its details page." },
		{ "favorites", "Favorites", "Save a title with Favorite from its details page." },
		{ "recently-added", "Recently Added", "Nothing has arrived on your sources yet." },
	};
	const profile_controls::Settings home_rules = profile_controls::current();
	for (const Category &category : categories) {
		if (!home_rules.home_row_enabled(category.key)) continue;
		CardRow row;
		row.key = category.key;
		row.title = category.title;
		auto groups = category_groups_.find(category.key);
		if (groups != category_groups_.end()) {
			for (const unified::Group &group : groups->second) row.cards.push_back(prism_card(group));
		}
		if (!row.cards.empty()) {
			// Every shared category has a way past its shelf: the whole catalog,
			// paged on demand, not the first 30.
			Card all;
			all.title = "View all";
			all.subtitle = category.title;
			all.type = "view-all";
			all.meta_id = std::string("view-all:") + category.key;
			row.cards.push_back(std::move(all));
		}
		// 1.9.0: an empty built-in row is not drawn. Its View all card is absent
		// for the same reason, so a profile never sees a shelf with no titles.
		if (row.cards.empty()) continue;
		if (auto old = previous.find(row.key); old != previous.end()) carry_over(row, *old->second);
		rows.push_back(std::move(row));
	}

	const bool stremio_on = access_policy::stremio_allowed(profile_controls::current());
	if (stremio_on && (s.catalog_syncing() || !s.addons_error().empty() || !s.board_error().empty())) {
		CardRow err;
		err.key = "board-error";
		err.title = "Catalog sync";
		err.status = s.board_status().message;
		if (!s.catalog_syncing()) err.status += " Press Square to retry.";
		err.status_is_error = !s.catalog_syncing();
		rows.push_back(std::move(err));
	}
	for (const BoardRow &b : s.board()) {
		if (!stremio_on) break;
		const auto old = previous.find(b.url);
		if (old != previous.end() && old->second->revision == b.revision) {
			// Filter a copy, not the cache: a later policy change can relax the
			// limit, and the original row must still have its cards then.
			CardRow row = *old->second;
			filter_row_age(row, profile_controls::current());
			rows.push_back(std::move(row));
			continue;
		}
		CardRow row;
		if (!CardRow::from_board(b, "Loading\xE2\x80\xA6", "Couldn't load this catalog: ", row)) continue;
		filter_row_age(row, profile_controls::current());
		// Rows use portrait posters; the wide artwork is kept for the backdrop.
		for (Card &c : row.cards) c.images = poster_artwork(c.meta_id, c.poster);
		if (old != previous.end()) carry_over(row, *old->second);
		rows.push_back(std::move(row));
	}
	rows_.swap(rows);

	// Before the user has moved, focus follows the first row with cards as data
	// arrives. Afterwards it stays on the same catalog or in the rail.
	const bool was_on_rail = user_moved_ && focus_row_ < 0;
	focus_row_ = -1;
	if (user_moved_) {
		for (int i = 0; i < (int)rows_.size(); i++) {
			if (rows_[i].key == focused_key && !rows_[i].cards.empty()) {
				focus_row_ = i;
				break;
			}
		}
	}
	if (focus_row_ < 0 && !was_on_rail) focus_row_ = next_row_with_cards(rows_, -1, 1);
}

// The Stremio hub is Home restricted to Stremio itself. It reuses the same
// rows, focus handling and details/playback contract, but never asks another
// provider for data, so the hub stays independent of the Jellyfin rail pages.
void HomeScreen::rebuild_stremio_rows() {
	Stremio &s = stremio();
	const std::string focused_key = focus_row_ >= 0 && focus_row_ < (int)rows_.size() ? rows_[focus_row_].key : "";
	std::map<std::string, CardRow *> previous;
	for (CardRow &row : rows_) previous.emplace(row.key, &row);
	std::vector<CardRow> rows;

	const profile_controls::Settings policy = profile_controls::current();
	const bool stremio_on = s.logged_in() && access_policy::stremio_allowed(policy);
	CardRow watching;
	watching.key = "stremio-continue-watching";
	watching.title = "Continue watching";
	if (stremio_on) {
		for (const LibraryItem *item : s.continue_watching()) {
			if (!item || !access_policy::rating_allowed(policy, access_policy::effective_certification(item->id, item->certification))) continue;
			Card card;
			card.meta_id = item->id;
			card.type = item->type;
			card.title = item->name;
			card.subtitle = item->episode_label();
			card.progress = item->progress();
			card.poster = item->poster;
			card.images = item->poster_images();
			card.backdrop = item->landscape_images();
			card.age_rating = access_policy::effective_certification(item->id, item->certification);
			if (s.notification_count(item->id) > 0) card.badge = "New";
			watching.cards.push_back(std::move(card));
		}
	}
	if (watching.cards.empty()) {
		watching.status = !s.logged_in() ? "Sign in to Stremio to see your library."
				: !stremio_on ? "Stremio is hidden for this profile."
							 : "Nothing is in progress on Stremio.";
	}
	if (auto old = previous.find(watching.key); old != previous.end()) carry_over(watching, *old->second);
	rows.push_back(std::move(watching));

	if (stremio_on && (s.catalog_syncing() || !s.addons_error().empty() || !s.board_error().empty())) {
		CardRow err;
		err.key = "stremio-board-error";
		err.title = "Catalog sync";
		err.status = s.board_status().message;
		if (!s.catalog_syncing()) err.status += " Press Square to retry.";
		err.status_is_error = !s.catalog_syncing();
		rows.push_back(std::move(err));
	}
	for (const BoardRow &b : s.board()) {
		if (!stremio_on) break;
		const auto old = previous.find(b.url);
		if (old != previous.end() && old->second->revision == b.revision) {
			// Filter a copy, not the cache: a later policy change can relax the
			// limit, and the original row must still have its cards then.
			CardRow row = *old->second;
			filter_row_age(row, profile_controls::current());
			rows.push_back(std::move(row));
			continue;
		}
		CardRow row;
		if (!CardRow::from_board(b, "Loading\xE2\x80\xA6", "Couldn't load this catalog: ", row)) continue;
		filter_row_age(row, profile_controls::current());
		for (Card &c : row.cards) c.images = poster_artwork(c.meta_id, c.poster);
		if (old != previous.end()) carry_over(row, *old->second);
		rows.push_back(std::move(row));
	}
	rows_.swap(rows);

	const bool was_on_rail = user_moved_ && focus_row_ < 0;
	focus_row_ = -1;
	if (user_moved_) {
		for (int i = 0; i < (int)rows_.size(); i++) {
			if (rows_[i].key == focused_key && !rows_[i].cards.empty()) {
				focus_row_ = i;
				break;
			}
		}
	}
	if (focus_row_ < 0 && !was_on_rail) focus_row_ = next_row_with_cards(rows_, -1, 1);
}

// --- selective unification ---------------------------------------------------------

void HomeScreen::check_unified_selection() {
	const profile_controls::Settings settings = profile_controls::current();
	std::vector<const providers::Connection *> chosen = unified::selected(providers::store(), settings);
	const bool stremio_on = stremio().logged_in();
	const std::string wanted = unified::signature(chosen, stremio_on);
	if (!unified_checked_ || wanted != unified_signature_) {
		unified_checked_ = true;
		refresh_unified();
	}
}

namespace {

int video_part(const std::string &video_id, int index) {
	// Stremio's video ids are "<meta id>:<season>:<episode>".
	int part = 0;
	size_t start = 0;
	while (start <= video_id.size()) {
		const size_t colon = video_id.find(':', start);
		const std::string piece = video_id.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
		if (part == index) {
			if (piece.empty()) return -1;
			for (char c : piece) {
				if (c < '0' || c > '9') return -1;
			}
			return std::stoi(piece);
		}
		if (colon == std::string::npos) break;
		start = colon + 1;
		part++;
	}
	return -1;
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
	// Stremio's library modification time is a real timestamp for the entry;
	// it is what the account's own "recently added" ordering uses.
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
	entry.series_id = item.series_id;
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
		entry.image_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 480, false, connection.id);
	}
	if (!item.backdrop_tag.empty()) {
		entry.backdrop_url = jellyfin::artwork_url(connection.base_url, item.id, item.backdrop_tag, 1280, true, connection.id);
	}
	entry.overview = item.overview;
	entry.added_at = item.date_created;
	return entry;
}

} // namespace

namespace {

// Sources are interleaved before matching, so a title appears where its first
// source would have appeared rather than after one provider's whole list.
std::vector<unified::Item> interleave(const std::map<std::string, std::vector<unified::Item>> &by_source) {
	size_t longest = 0;
	for (const auto &entry : by_source) longest = std::max(longest, entry.second.size());
	std::vector<unified::Item> all;
	for (size_t i = 0; i < longest; i++) {
		for (const auto &entry : by_source) {
			if (i < entry.second.size()) all.push_back(entry.second[i]);
		}
	}
	return all;
}

unified::Item saved_entry(const collections::Entry &e) {
	unified::Item item;
	if (e.provider_id.empty()) {
		item.kind = unified::Kind::STREMIO;
		item.connection_label = "Stremio";
		item.meta_id = e.meta_id;
		item.item_id = e.meta_id;
	} else {
		item.kind = unified::Kind::CONNECTION;
		item.connection_id = e.provider_id;
		item.connection_label = "Server";
		item.item_id = e.item_id;
	}
	// Keep the shared external id even on a server entry: it is how a saved
	// title still opens after its server is removed, and how live copies merge.
	item.meta_id = e.meta_id;
	if (e.meta_id.rfind("tt", 0) == 0) item.imdb_id = e.meta_id;
	item.title = e.title;
	item.type = e.type;
	item.year = e.year;
	item.age_rating = e.rating;
	item.image_url = e.poster;
	return item;
}

} // namespace

Card HomeScreen::prism_card(const unified::Group &group) const {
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
	// A merged title can list a server first. Its Stremio id (if any) is still
	// the shared routing id, and the first real wide artwork/synopsis wins, so
	// the entry point never decides whether details or the hero are available.
	std::string backdrop_url = group.primary.backdrop_url, overview = group.primary.overview;
	std::string art_connection = group.primary.connection_id;
	card.meta_id = group.primary.meta_id;
	for (const unified::Item &source : group.sources) {
		if (backdrop_url.empty() && !source.backdrop_url.empty()) {
			backdrop_url = source.backdrop_url;
			art_connection = source.connection_id;
		}
		if (overview.empty()) overview = source.overview;
		if (card.meta_id.empty()) card.meta_id = source.meta_id;
	}
	if (!backdrop_url.empty()) {
		card.backdrop.push_back(backdrop_url);
		if (const providers::Connection *c = providers::store().find(art_connection)) {
			card.backdrop_headers = jellyfin::auth_headers(*c);
		}
	}
	card.overview = overview;
	card.type = group.primary.type;
	card.age_rating = group.primary.age_rating;
	for (const unified::Item &source : group.sources) {
		CardSource entry;
		entry.provider_id = source.connection_id;
		entry.item_id = source.item_id;
		entry.label = source.connection_label;
		entry.meta_id = source.meta_id;
		entry.video_id = source.video_id;
		entry.type = source.kind == unified::Kind::STREMIO
				? (source.type.empty() ? "series" : source.type)
				: (source.type == "episode" ? "episode" : source.type);
		// A merged show lists the server's series, while the card is about the
		// episode Stremio resumed. Carry that episode so the server streams it.
		entry.season = source.season >= 0 ? source.season : group.primary.season;
		entry.episode = source.episode > 0 ? source.episode : group.primary.episode;
		entry.series_id = source.type == "series" ? source.item_id : source.series_id;
		entry.series_name = source.type == "series" ? source.title : std::string();
		entry.resume_ticks = source.position_ticks;
		card.sources.push_back(std::move(entry));
	}
	return card;
}

void HomeScreen::rebuild_prism_grouping() {
	category_groups_.clear();
	collections_by_kind_.clear();
	const profile_controls::Settings policy = profile_controls::current();
	// A saved server entry cannot prove its library provenance, so it is left
	// out while a library allowlist is active. Fetched pool/continue rows are
	// different: they came from a library that already passed this check.
	for (const collections::Entry &e : collections::list(collections::Kind::WatchLater)) {
		if (!e.provider_id.empty() && access_policy::any_library_restricted(policy)) continue;
		collections_by_kind_["watch-later"].push_back(saved_entry(e));
	}
	for (const collections::Entry &e : collections::list(collections::Kind::Favorites)) {
		if (!e.provider_id.empty() && access_policy::any_library_restricted(policy)) continue;
		collections_by_kind_["favorites"].push_back(saved_entry(e));
	}
	auto eligible = [&policy](const std::vector<unified::Item> &items) {
		std::vector<unified::Item> out;
		for (const unified::Item &item : items) {
			if (!access_policy::rating_allowed(policy, access_policy::effective_certification(item.meta_id, item.age_rating))) continue;
			if (item.kind == unified::Kind::STREMIO && !access_policy::stremio_allowed(policy)) continue;
			if (item.kind == unified::Kind::CONNECTION && !policy.can_open_service(item.connection_id)) continue;
			out.push_back(item);
		}
		return out;
	};
	std::vector<unified::Item> watching = eligible(interleave(cw_by_source_));
	// "Remove from Continue watching" is a Prism preference, not a server edit:
	// drop the title from every source's resume shelf until it is played again.
	const std::vector<collections::Entry> hidden = collections::list(collections::Kind::HiddenProgress);
	if (!hidden.empty()) {
		watching.erase(std::remove_if(watching.begin(), watching.end(), [&hidden](const unified::Item &item) {
			collections::Entry e;
			e.meta_id = item.meta_id;
			e.provider_id = item.kind == unified::Kind::CONNECTION ? item.connection_id : "";
			e.item_id = item.kind == unified::Kind::CONNECTION ? item.item_id : "";
			for (const collections::Entry &h : hidden) {
				if (!h.meta_id.empty() && h.meta_id == e.meta_id) return true;
				if (!h.provider_id.empty() && h.provider_id == e.provider_id && h.item_id == e.item_id) return true;
			}
			return false;
		}), watching.end());
	}
	const std::vector<unified::Item> pool = eligible(interleave(pool_by_source_));
	category_groups_["continue-watching"] = unified::group(watching, watching.size());
	// Recently Added is ordered by the source's real addition time, newest
	// first. Entries whose source did not report one are left out rather than
	// stamped with the current time or dropped into an arbitrary order.
	std::vector<unified::Item> recent;
	for (const unified::Item &item : pool) {
		if (item.added_at > 0) recent.push_back(item);
	}
	std::stable_sort(recent.begin(), recent.end(), [](const unified::Item &a, const unified::Item &b) {
		if (a.added_at != b.added_at) return a.added_at > b.added_at;
		return a.title < b.title;
	});
	category_groups_["recently-added"] = unified::group(recent, recent.size());
	for (auto &entry : collections_by_kind_) {
		category_groups_[entry.first] = unified::group(eligible(entry.second), entry.second.size());
	}
}

void HomeScreen::rebuild_prism_rows() {
	rebuild_prism_grouping();
	rebuild_rows();
}

void HomeScreen::fetch_source_pool(const providers::Connection &connection, int gen) {
	std::weak_ptr<int> alive = alive_;
	// 1.8.6: every permitted library on the server, progressively. Views are
	// bounded to four and each page to 12 titles, so a large server never turns
	// into a whole-library download; each answer updates Home immediately.
	jellyfin::fetch_views(connection,
			[this, alive, gen, connection](bool ok, std::vector<jellyfin::Library> &views, const std::string &) {
				if (alive.expired() || gen != unified_gen_) return;
				std::vector<std::string> view_ids;
				if (ok) {
					for (const jellyfin::Library &view : views) {
						if (!view.browsable()) continue;
						if (!access_policy::library_allowed(profile_controls::current(),
									access_policy::library_key(connection.id, view.id))) continue;
						view_ids.push_back(view.id);
					}
				}
				std::weak_ptr<int> alive2 = alive;
				auto step = std::make_shared<std::function<void(size_t)>>();
				*step = [this, alive2, gen, connection, view_ids, step](size_t index) {
					if (alive2.expired() || gen != unified_gen_) return;
					if (index >= view_ids.size()) {
						rebuild_prism_rows();
						return;
					}
					// DateCreated-descending, not an alphabetical slice: the pool's
					// newest titles must really be the newest on the server.
					jellyfin::fetch_latest(connection, view_ids[index], 12,
							[this, alive2, gen, connection, step, index](bool ok2, std::vector<jellyfin::Item> &items,
									const std::string &) {
								if (alive2.expired() || gen != unified_gen_) return;
								std::vector<unified::Item> &pool = pool_by_source_[connection.id];
								if (pool.empty()) pool = cw_by_source_[connection.id];
								if (ok2) {
									const profile_controls::Settings &rules = profile_controls::current();
		for (const jellyfin::Item &item : items) {
			if (!access_policy::library_id_allowed(rules, connection.id, item.library_id)) continue;
			if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
										if (item.is_episode()) continue;
										bool seen = false;
										for (const unified::Item &existing : pool) seen = seen || existing.item_id == item.id;
										if (!seen) pool.push_back(jellyfin_entry(connection, item));
									}
								}
								rebuild_prism_rows();
								(*step)(index + 1);
							});
				};
				(*step)(0);
			});
}

void HomeScreen::rebuild_unified_grouping() {
	// Sources are interleaved before matching, so a merged title appears where
	// the first of its sources would have appeared rather than after one server's
	// whole list.
	std::vector<std::vector<unified::Item> *> lists;
	size_t longest = 0;
	for (UnifiedSource &source : unified_sources_) {
		lists.push_back(&unified_by_source_[source.id]);
		longest = std::max(longest, lists.back()->size());
	}
	std::vector<unified::Item> all;
	for (size_t i = 0; i < longest; i++) {
		for (std::vector<unified::Item> *list : lists) {
			if (i < list->size()) all.push_back((*list)[i]);
		}
	}
	unified_groups_ = unified::group(all, 20);
}

void HomeScreen::refresh_unified() {
	const profile_controls::Settings settings = profile_controls::current();
	std::vector<const providers::Connection *> chosen = unified::selected(providers::store(), settings);
	const bool stremio_on = stremio().logged_in() && access_policy::stremio_allowed(settings);
	unified_signature_ = unified::signature(chosen, stremio_on);
	unified_groups_.clear();
	unified_by_source_.clear();
	cw_by_source_.clear();
	pool_by_source_.clear();
	unified_sources_.clear();
	unified_status_.clear();
	provider_error_.clear();
	const int gen = ++unified_gen_;
	if (stremio_on) unified_sources_.push_back({ "stremio", "Stremio", false, false, {} });
	for (const providers::Connection *c : chosen) unified_sources_.push_back({ c->id, c->label, true, false, {} });
	if (unified_sources_.empty()) {
		rebuild_rows(); // OFF drops the row immediately and makes no requests
		return;
	}
	if (stremio_on) {
		std::vector<unified::Item> watching, all;
		for (const LibraryItem *item : stremio().continue_watching()) watching.push_back(stremio_entry(*item));
		for (const LibraryItem *item : stremio().library("", Stremio::LibrarySort::LAST_WATCHED)) {
			if (item->is_in_continue_watching()) continue;
			all.push_back(stremio_entry(*item));
		}
		cw_by_source_["stremio"] = std::move(watching);
		pool_by_source_["stremio"] = std::move(all);
	}
	unified_status_ = "Asking " + std::to_string(chosen.size()) +
			(chosen.size() == 1 ? " service\xE2\x80\xA6" : " services\xE2\x80\xA6");
	if (chosen.empty()) unified_status_ = "Loading Stremio\xE2\x80\xA6";
	rebuild_prism_rows();
	for (const providers::Connection *c : chosen) {
		const providers::Connection connection = *c;
		std::weak_ptr<int> alive = alive_;
		jellyfin::fetch_resume(connection, 8,
				[this, alive, gen, connection](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
					if (alive.expired() || gen != unified_gen_) return; // stale answer
					for (UnifiedSource &source : unified_sources_) {
						if (source.id != connection.id) continue;
						source.loading = false;
						source.error = !ok;
						source.message = error;
					}
					std::vector<unified::Item> entries;
					if (ok) {
						for (const jellyfin::Item &item : items) entries.push_back(jellyfin_entry(connection, item));
					}
					cw_by_source_[connection.id] = entries;
					// Resume and the DateCreated pool arrive independently. Merge
					// instead of replacing, so a late resume answer cannot wipe the
					// newest-titles pages that already landed.
					std::vector<unified::Item> &pool = pool_by_source_[connection.id];
					for (const unified::Item &entry : entries) {
						bool seen = false;
						for (const unified::Item &existing : pool)
							seen = seen || (existing.item_id == entry.item_id && existing.video_id == entry.video_id);
						if (!seen) pool.push_back(entry);
					}
					bool loading = false, any_ok = false;
					for (const UnifiedSource &source : unified_sources_) {
						loading = loading || source.loading;
						any_ok = any_ok || !source.error;
					}
					rebuild_prism_rows();
					if (category_groups_["continue-watching"].empty() && !loading) {
						unified_status_ = any_ok ? "Nothing is in progress on the included sources."
												 : "None of the included services answered.";
					} else {
						unified_status_.clear();
					}
					rebuild_rows();
				});
		fetch_source_pool(connection, gen);
	}
}

void HomeScreen::play_source(const Card &card, const CardSource &source) {
	provider_error_.clear();
	provider_play::open(fonts_, navigator_, card, source, [this](const std::string &error) {
		provider_error_ = error;
		rebuild_rows();
	}, alive_);
}

void HomeScreen::play_provider_card(const Card &c) {
	if (c.sources.empty()) return;
	if (c.sources.size() > 1) {
		navigator_.push(std::make_unique<SourcePickerScreen>(fonts_, navigator_, c.title, c, c.sources));
		return;
	}
	play_source(c, c.sources[0]);
}

void HomeScreen::open_native_details(const Card &c) {
	if (c.sources.empty() || c.sources[0].provider_id.empty()) return;
	const providers::Connection *connection = providers::store().find(c.sources[0].provider_id);
	if (!connection) {
		provider_error_ = "That service is no longer connected.";
		return;
	}
	const CardSource &source = c.sources[0];
	jellyfin::Item item;
	item.id = source.item_id;
	item.name = c.title;
	item.type = source.type == "episode" ? "Episode" : source.type == "series" ? "Series" : "Movie";
	item.position_ticks = source.resume_ticks;
	item.official_rating = c.age_rating;
	navigator_.push(std::make_unique<ProviderDetailsScreen>(fonts_, navigator_, *connection, item, true));
}

// --- layout -----------------------------------------------------------------------

float HomeScreen::row_top(int index) const {
	float y = 0;
	for (int i = 0; i < index; i++) {
		y += rows_[i].cards.empty() ? row_title_h() + status_h() + row_gap() : pitch();
	}
	return y;
}

const Card *HomeScreen::shown_card() const {
	if (const Card *c = focused_card()) return c;
	return has_rail_card_ ? &rail_card_ : nullptr;
}

const Card *HomeScreen::focused_card() const {
	if (focus_row_ < 0 || focus_row_ >= (int)rows_.size()) return nullptr;
	const CardRow &row = rows_[focus_row_];
	if (row.selected < 0 || row.selected >= (int)row.cards.size()) return nullptr;
	return &row.cards[row.selected];
}

// --- featured panel metadata ------------------------------------------------------

const HomeScreen::Hero &HomeScreen::hero_for(const Card &c) {
	auto it = hero_cache_.find(hero_key(c));
	if (it != hero_cache_.end()) return it->second;
	Hero empty;
	empty.meta.id = c.meta_id;
	empty.meta.type = c.type;
	empty.meta.name = c.title;
	empty.meta.release_info = c.release_info;
	empty.meta.poster = c.poster;
	empty.meta.description = c.overview;
	return hero_cache_.emplace(hero_key(c), empty).first->second;
}

void HomeScreen::request_hero_meta(const Card &c) {
	// draw() pre-fills the entry with what the card already knows, so the
	// check is on the fetch state, not on the entry existing.
	Hero &h = hero_cache_[hero_key(c)];
	if (h.loaded || h.pending) return;
	h.meta.id = c.meta_id;
	h.meta.type = c.type;
	h.meta.name = c.title;
	h.meta.release_info = c.release_info;
	h.meta.poster = c.poster;
	h.meta.description = c.overview;
	// A native card carries its own synopsis and wide artwork; there is no
	// Stremio meta to ask for, and asking with an empty id only wasted a
	// request and left the hero blank.
	if (c.meta_id.empty()) {
		h.loaded = true;
		return;
	}
	h.pending = true;
	const int gen = ++hero_gen_;
	std::weak_ptr<int> alive = alive_;
	const std::string id = hero_key(c);
	stremio().request_meta(c.type, c.meta_id,
			[this, alive, gen, id](bool ok, const MetaItem &meta, const std::string &) {
				if (alive.expired()) return;
				Hero &h = hero_cache_[id];
				if (gen != hero_gen_) { // superseded by another card: drop the answer
					h.pending = false;
					return;
				}
				h.pending = false;
				if (ok) {
					h.meta = meta;
					h.loaded = true;
					h.failed = false;
				} else {
					h.failed = true;
				}
			});
}

// --- input ------------------------------------------------------------------------

// Back and the left edge of the first card both hand over to the rail. The
// selected title keeps the artwork on screen and the exact scroll position, so
// returning to the content lands where the user was.
void HomeScreen::enter_rail() {
	if (const Card *c = focused_card()) {
		rail_card_ = *c;
		has_rail_card_ = true;
		rail_card_id_ = c->meta_id;
		rail_card_type_ = c->type;
	}
	if (focus_row_ >= 0) rail_from_row_ = focus_row_;
	// One focus, visibly: the card stops glowing while the rail has the keys.
	for (CardRow &row : rows_) {
		for (Card &card : row.cards) card.focus = 0.0f;
	}
	focus_row_ = -1;
	user_moved_ = true;
}

void HomeScreen::move(int dx, int dy) {
	if (focus_row_ < 0) return; // the rail handles its own keys
	CardRow &row = rows_[focus_row_];
	if (dx < 0 && row.selected == 0) { // left off the first card: the rail
		enter_rail();
		return;
	}
	if (dx != 0) {
		row.selected = std::clamp(row.selected + dx, 0, (int)row.cards.size() - 1);
		return;
	}
	// Each row keeps its own position (like Stremio): moving up/down doesn't
	// carry the column over.
	int target = next_row_with_cards(rows_, focus_row_, dy);
	if (target < 0 && dy < 0) return; // up from the first row: stay
	focus_row_ = target;
}

void HomeScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (card_menu_.active()) {
		const int choice = card_menu_.update(dt, pressed);
		if (choice >= 0) card_menu_action(choice, card_menu_card_);
		return;
	}
	Stremio &s = stremio();
	if (s.library_rev != seen_library_rev_ || s.board_rev != seen_board_rev_ ||
			s.notifications_rev != seen_notifications_rev_) {
		rebuild_rows();
	}
	// The selection is re-read a few times a second, not every frame: a profile
	// switch, an opt-in or a block must take effect promptly without rebuilding
	// strings on every draw.
	unified_check_ += (float)dt;
	if (unified_check_ >= 0.5f) {
		unified_check_ = 0;
		// A profile edit or a profile switch invalidates every cached row, not
		// only the unified source selection.
		if (access_policy::fingerprint(profile_controls::current()) != policy_signature_) rebuild_rows();
		if (!stremio_only_) check_unified_selection();
	}
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	// Back hands the focus to the rail. The rows keep their catalog, card and
	// scroll position, so accepting Home again returns to exactly this spot.
	if ((pressed & platform::BUTTON_BACK) && nav::focuses_rail({ focus_row_ < 0 })) {
		enter_rail();
		pressed &= ~platform::BUTTON_BACK;
	}
	if (focus_row_ < 0) {
		// Right returns to the row the rail was entered from, not the first one:
		// the same catalog, card and scroll position are still there.
		if (pressed & platform::BUTTON_RIGHT) {
			int back = -1, card = -1;
			// Prefer the exact title: rows can be rebuilt and reordered while the
			// rail has focus (library/board refresh, add-ons answering late).
			if (!rail_card_id_.empty()) {
				for (int r = 0; r < (int)rows_.size() && back < 0; r++) {
					for (int i = 0; i < (int)rows_[r].cards.size(); i++) {
						if (rows_[r].cards[i].meta_id == rail_card_id_ && rows_[r].cards[i].type == rail_card_type_) {
							back = r;
							card = i;
							break;
						}
					}
				}
			}
			if (back < 0) back = rail_from_row_ >= 0 && rail_from_row_ < (int)rows_.size() &&
							   !rows_[rail_from_row_].cards.empty() ? rail_from_row_
																		   : next_row_with_cards(rows_, -1, 1);
			if (back >= 0) {
				focus_row_ = back;
				if (card >= 0) rows_[back].selected = card;
				user_moved_ = true;
				return;
			}
		}
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
	} else {
		if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT | platform::BUTTON_UP | platform::BUTTON_DOWN)) {
			move((pressed & platform::BUTTON_LEFT) ? -1 : (pressed & platform::BUTTON_RIGHT) ? 1 : 0,
					(pressed & platform::BUTTON_UP) ? -1 : (pressed & platform::BUTTON_DOWN) ? 1 : 0);
			user_moved_ = true;
		}
		if ((pressed & platform::BUTTON_ACCEPT) && focused_card()) {
			Card c = *focused_card();
			if (c.type == "view-all") {
				const std::string key = c.meta_id.substr(c.meta_id.find(':') + 1);
				navigator_.push(std::unique_ptr<Screen>(new ViewAllScreen(fonts_, navigator_, c.subtitle,
						ViewAllScreen::mode_from_key(key))));
			} else if (!c.meta_id.empty()) {
				// A title with a Stremio id uses the shared details page, keeping
				// its native sources on the same All sources list.
				if (!c.backdrop.empty()) c.images = c.backdrop; // details wants wide artwork
				open_details(c, fonts_, navigator_);
			} else if (!c.sources.empty()) {
				open_native_details(c);
			} else {
				open_details(c, fonts_, navigator_);
			}
		}
		// Triangle opens the universal action menu. It is the same menu on every
		// screen, so managing a title never depends on where it was found.
		if ((pressed & platform::BUTTON_TRIANGLE) && focused_card()) {
			Card c = *focused_card();
			if (c.type == "view-all") {
				const std::string key = c.meta_id.substr(c.meta_id.find(':') + 1);
				navigator_.push(std::unique_ptr<Screen>(new ViewAllScreen(fonts_, navigator_, c.subtitle,
						ViewAllScreen::mode_from_key(key))));
			} else {
				open_card_menu(c);
			}
		}
	}
	if (pressed & platform::BUTTON_SQUARE) s.refresh_catalogs();

	// The featured panel follows the selected card; its details are fetched
	// once the selection has settled, so browsing quickly doesn't spam add-ons.
	if (const Card *c = focused_card()) {
		// Only a Stremio-identified card is worth asking an add-on about. A
		// service card's id is local to its server, so its panel uses the
		// backdrop, synopsis and resume state that came with the card.
		if (!c->meta_id.empty()) {
			if (c->meta_id != pending_hero_id_) {
				pending_hero_id_ = c->meta_id;
				pending_hero_time_ = HERO_DELAY;
				hero_retry_ = 0;
			}
			if (pending_hero_time_ > 0) {
				pending_hero_time_ -= (float)dt;
				if (pending_hero_time_ <= 0) request_hero_meta(*c);
			}
			// A request made before the add-ons arrived (or one that failed) is
			// retried, a little less often each time, so the panel fills in.
			hero_retry_ += (float)dt;
							auto cached = hero_cache_.find(hero_key(*c));
			if (pending_hero_time_ <= 0 && cached != hero_cache_.end() && !cached->second.loaded &&
					!cached->second.pending && s.addons_loaded() && hero_retry_ > 2.0f) {
				hero_retry_ = 0;
				request_hero_meta(*c);
			}
		}
	}
	// The panel gives way to the rows as the user browses deeper; while the rail
	// has the focus it keeps the height the page had, so nothing shifts under
	// the user just because Back was pressed.
	const int hero_row = focus_row_ >= 0 ? focus_row_ : rail_from_row_ >= 0 ? rail_from_row_ : 0;
	const float target_hero = hero_row <= 0 ? S(HERO_EXPANDED) : S(HERO_COLLAPSED);
	hero_h_ = ui::approach(hero_h_, target_hero, dt);

	const float view = footer_top() - hero_h_ - S(40) - row_title_h();
	const float row_layout_h = pitch();
	float y = hero_h_ + S(40) - content_scroll_;
	for (int r = 0; r < (int)rows_.size(); r++) {
		const float h = rows_[r].cards.empty() ? row_title_h() + status_h() + row_gap() : row_layout_h;
		if (r == focus_row_ || (y < tabs::content_bottom() && y + h > 0)) {
			update_row(rows_[r], r == focus_row_, { card_w(), card_h(), gap(), row_title_h(), pitch(), row_title_h() + status_h() },
					view_w(), dt);
		}
		y += h;
	}
	bar_.update(dt, focus_row_ < 0);
	if (focus_row_ >= 0) {
		content_scroll_ = ui::follow(content_scroll_, row_top(focus_row_),
				rows_[focus_row_].cards.empty() ? row_title_h() + status_h() : row_layout_h, view, dt);
		// The rows may never scroll up into the hero panel, and never past their own
		// top: with the panel open a single row is taller than the space below it,
		// and the list used to ride up with it, printing the first row title over
		// the hero's progress bar.
		content_scroll_ = std::clamp(content_scroll_, 0.0f, row_top(focus_row_));
	}

#if defined(STREMIO_DEV)
	fps_frames_++;
	fps_time_ += dt;
	if (fps_time_ >= 1.0) {
		fps_ = fps_frames_;
		fps_frames_ = 0;
		fps_time_ = 0;
	}
#endif
}

// --- drawing -----------------------------------------------------------------------

void HomeScreen::open_card_menu(const Card &c) {
        const collections::Entry entry = collection_entry(c);
        std::vector<ui::QuickMenu::Item> items;
        items.push_back({ ui::QuickMenu::Action::PlayBest, "Play Best", false, true });
        const bool later = collections::contains(collections::Kind::WatchLater, entry);
        items.push_back({ ui::QuickMenu::Action::WatchLater, later ? "Remove from Watch Later" : "Add to Watch Later", later, true });
        const bool favorite = collections::contains(collections::Kind::Favorites, entry);
        items.push_back({ ui::QuickMenu::Action::Favorites, favorite ? "Remove from Favorites" : "Add to Favorites", favorite, true });
        const bool saved = collections::contains(collections::Kind::Library, entry);
        items.push_back({ ui::QuickMenu::Action::Library, saved ? "Remove from Library" : "Add to Library", saved, true });
        if (c.progress > 0) items.push_back({ ui::QuickMenu::Action::RemoveProgress, "Remove from Continue Watching", false, true });
        const bool watched = collections::contains(collections::Kind::Watched, entry);
        items.push_back({ ui::QuickMenu::Action::Watched, watched ? "Mark Unwatched" : "Mark Watched", watched, true });
        items.push_back({ ui::QuickMenu::Action::Details, "View Details", false, true });
        items.push_back({ ui::QuickMenu::Action::Sources, "View All Sources", false, !c.sources.empty() || !c.meta_id.empty() });
        card_menu_card_ = c;
        card_menu_items_ = items;
        card_menu_.open(std::move(items));
}

void HomeScreen::card_menu_action(int index, const Card &c) {
        const collections::Entry entry = collection_entry(c);
        if (index < 0 || index >= (int)card_menu_items_.size()) return;
        const ui::QuickMenu::Action action = card_menu_items_[index].action;
        auto toggle = [&](collections::Kind kind, const char *on, const char *off) {
                if (collections::contains(kind, entry)) {
                        collections::remove(kind, entry);
                        toast_.show(off);
                } else {
                        collections::add(kind, entry);
                        toast_.show(on);
                }
        };
        switch (action) {
                case ui::QuickMenu::Action::PlayBest:
                        if (!c.sources.empty() && c.sources.size() == 1 && !c.sources[0].provider_id.empty() && c.meta_id.empty()) {
                                play_provider_card(c);
                        } else if (!c.sources.empty() && c.meta_id.empty()) {
                                play_provider_card(c);
                        } else {
                                Card play = c;
                                if (!play.backdrop.empty()) play.images = play.backdrop;
                                open_details(play, fonts_, navigator_, true);
                        }
                        break;
                case ui::QuickMenu::Action::WatchLater: toggle(collections::Kind::WatchLater, "Saved to Watch later", "Removed from Watch later"); break;
                case ui::QuickMenu::Action::Favorites: {
                        const bool saved = !collections::contains(collections::Kind::Favorites, entry);
                        if (saved) collections::add(collections::Kind::Favorites, entry);
                        else collections::remove(collections::Kind::Favorites, entry);
                        for (const CardSource &source : c.sources) {
                                if (const providers::Connection *connection = providers::store().find(source.provider_id))
                                        jellyfin::set_favorite(*connection, source.item_id, saved);
                        }
                        toast_.show(saved ? "Saved to Favorites" : "Removed from Favorites");
                        break;
                }
                case ui::QuickMenu::Action::Library: {
                        const bool saved = !collections::contains(collections::Kind::Library, entry);
                        if (saved) collections::add(collections::Kind::Library, entry);
                        else collections::remove(collections::Kind::Library, entry);
                        if (stremio().logged_in() && !c.meta_id.empty()) {
                                bool stremio_route = c.meta_id.rfind("tt", 0) == 0;
                                for (const CardSource &source : c.sources) stremio_route = stremio_route || source.provider_id.empty();
                                if (stremio_route) {
                                        if (saved) {
                                                MetaItem meta;
                                                meta.id = c.meta_id;
                                                meta.type = c.type;
                                                meta.name = c.title;
                                                meta.poster = c.images.empty() ? c.poster : c.images.front();
                                                meta.description = c.overview;
                                                meta.release_info = c.release_info;
                                                stremio().add_to_library(meta);
                                        } else {
                                                stremio().remove_from_library(c.meta_id);
                                        }
                                }
                        }
                        toast_.show(saved ? "Saved to Library" : "Removed from Library");
                        break;
                }
                case ui::QuickMenu::Action::RemoveProgress:
                        collections::add(collections::Kind::HiddenProgress, entry);
                        toast_.show("Removed from Continue watching");
                        rebuild_rows();
                        break;
                case ui::QuickMenu::Action::Watched: {
                        const bool watched = !collections::contains(collections::Kind::Watched, entry);
                        if (watched) collections::add(collections::Kind::Watched, entry);
                        else collections::remove(collections::Kind::Watched, entry);
                        for (const CardSource &source : c.sources) {
                                if (source.provider_id.empty()) {
                                        if (!source.meta_id.empty()) stremio().set_watched(source.meta_id, source.video_id, watched);
                                } else if (const providers::Connection *connection = providers::store().find(source.provider_id)) {
                                        jellyfin::set_played(*connection, source.item_id, watched);
                                }
                        }
                        toast_.show(watched ? "Marked watched" : "Marked unwatched");
                        break;
                }
                case ui::QuickMenu::Action::Details:
                case ui::QuickMenu::Action::Sources:
                        if (c.meta_id.empty() && !c.sources.empty()) open_native_details(c);
                        else {
                                Card detail = c;
                                if (!detail.backdrop.empty()) detail.images = detail.backdrop;
                                open_details(detail, fonts_, navigator_);
                        }
                        break;
        }
}

void HomeScreen::draw(Renderer &r) {
	const float x = left();
	const float w = view_w();
	const float rows_top = hero_h_ + S(40) - content_scroll_;

	const Card *card = shown_card();
	const float collapse = std::clamp((hero_h_ - S(HERO_COLLAPSED)) / (S(HERO_EXPANDED) - S(HERO_COLLAPSED)), 0.0f, 1.0f);

	// Artwork behind everything: the focused title's own backdrop, edge to edge
	// behind the rail, hero and rows, with scrims that keep text legible.
	if (card && !card->backdrop.empty()) {
		prism::backdrop(r, card->backdrop, x, 0.78f + 0.22f * collapse, card->backdrop_headers);
	} else {
		prism::empty_backdrop(r);
	}
	// A quiet veil over the rows, anchored to the panel height rather than the
	// scroll offset, so row titles keep contrast however far the page moves.
	r.vertical_fade(0, hero_h_, W, 1080 - hero_h_, theme::BASE_100, 0.12f, 0.80f);

	// The hero text block is only drawn while the panel is open. Text cannot be
	// faded on this renderer (the PS4 fill colour ignores alpha), so a fading
	// copy would leave ghost titles over the rows; the crossfade happens over the
	// half of the animation where the glass band takes over instead.
	if (card && collapse > 0.5f) {
		const Hero &hero = hero_for(*card);
		const MetaItem &m = hero.meta;

		// Laid out from the bottom of the panel: title, metadata, two lines of
		// synopsis and the progress row, so the progress bar can never collide
		// with the first catalog row (the 1.3.0 layout anchored it to the top).
		float bottom = hero_h_ - S(52);
		if (card->progress > 0) {
			const float bar_h = S(5), bar_y = bottom - bar_h;
			const float label_y = bar_y - S(20);
			const std::string progress = card->subtitle.empty() ? "Continue watching" : card->subtitle;
			r.text(fonts_.small, fonts_.small.ellipsize(progress, S(560)), x, label_y, theme::BASE_CONTENT_MUTED);
			ui::progress(r, x, bar_y, S(380), bar_h, card->progress);
			bottom = label_y - S(36);
		}
		std::string description = m.description;
		// A native card's synopsis comes with the card; a resume card's subtitle
		// is "service · episode" (or a position), not a synopsis, so it is only a
		// last resort when nothing better exists.
		if (description.empty()) description = card->overview;
		if (description.empty() && card->progress <= 0) description = card->subtitle;
		const std::vector<std::string> lines = description.empty() ? std::vector<std::string>()
			: fonts_.body.wrap(description, S(880), 2);
		const float line_h = S(32);
		float synopsis_top = bottom;
		if (!lines.empty()) {
			synopsis_top = bottom - (float)(lines.size() - 1) * line_h;
			for (size_t i = 0; i < lines.size(); i++) {
				r.text(fonts_.body, lines[i], x, synopsis_top + (float)i * line_h, theme::fade(theme::BASE_CONTENT, 0.92f));
			}
		}
		std::string meta = m.info_line();
		if (meta.empty()) meta = card->release_info;
		if (meta.empty() && card->progress <= 0) meta = card->subtitle;
		// A resume card already prints its subtitle above the progress bar;
		// printing it again underneath reads as a duplicated line.
		if (card->progress > 0 && meta == card->subtitle) meta.clear();
		const float meta_y = synopsis_top - (lines.empty() ? S(18) : S(44));
		if (!meta.empty()) {
			r.text(fonts_.body, fonts_.body.ellipsize(meta, w - S(160)), x, meta_y, theme::BASE_CONTENT_MUTED);
		}
		const float title_y = meta_y - S(50);
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(m.name.empty() ? card->title : m.name, w - S(120)),
				x, title_y, theme::BASE_CONTENT);
		if (m.imdb_rating > 0) {
			char rating[32];
			snprintf(rating, sizeof(rating), "IMDb %.1f", m.imdb_rating);
			ui::badge(r, fonts_.small, rating, x, title_y - S(66), theme::ACCENT, theme::ACCENT_CONTENT);
		}
	}

	// Rows.
	float y = rows_top;
	for (const CardRow &row : rows_) {
		const float h = row.cards.empty() ? row_title_h() + status_h() + row_gap() : pitch();
		if (y >= footer_top()) break;
		if (y + h > 0) {
			const float baseline = y + S(28);
			r.rounded_rect(x - S(16), y + S(4), S(3), S(22), S(1.5f), theme::PRIMARY);
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.title, w - S(30)), x, baseline, theme::BASE_CONTENT);
			if (row.cards.empty()) {
				r.text(fonts_.body, fonts_.body.ellipsize(row.status, w), x, y + row_title_h() + S(30),
						row.status_is_error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
			} else {
				const float cards_y = y + row_title_h() + S(10);
				for (int pass = 0; pass < 2; pass++) {
					for (int i = 0; i < (int)row.cards.size(); i++) {
						if ((pass == 0) == (row.cards[i].focus > 0.5f)) continue;
						const float cx = x + i * (card_w() + gap()) - row.scroll;
						if (cx > W + S(40) || cx + card_w() < x - S(40)) continue; // off screen: don't load art
						draw_poster(r, fonts_, row.cards[i], cx, cards_y, card_w(), card_h(), true);
					}
				}
			}
		}
		y += h;
	}

	// Compact header while the panel is folded: an opaque-enough glass band over
	// the artwork so scrolled rows pass underneath it without showing through.
	if (card && collapse < 0.5f) {
		const float band = S(HERO_COLLAPSED) - S(12);
		// Opaque, with a brand-tinted glass tone rather than pure black, and a soft
		// fade below: rows scroll under it and must not show through the text.
		const Color glass = mix(theme::BASE_100, theme::PRIMARY, 0.045f);
		r.rect(0, 0, W, band, glass);
		r.vertical_fade(0, band, W, S(26), glass, 1.0f, 0.0f);
		r.rect(0, band - S(1), W, S(1), theme::HIGHLIGHT.with_alpha(0.06f));
		const float label_baseline = band * 0.5f + fonts_.card_title.size() * 0.36f;
		const std::string label = fonts_.card_title.ellipsize(card->title, w - S(220));
		r.text(fonts_.card_title, label, x, label_baseline, theme::BASE_CONTENT);
		if (!card->release_info.empty()) {
			r.text(fonts_.small, fonts_.small.ellipsize(card->release_info, w - S(220)),
					x + fonts_.card_title.measure(label) + S(18), label_baseline, theme::BASE_CONTENT_MUTED);
		}
	}

	// Footer: a glass strip with the controller hints.
	r.vertical_fade(0, footer_top() - S(18), W, S(74), theme::BASE_100, 0.0f, 0.86f);
	r.rect(0, footer_top(), W, 1080 - footer_top(), theme::BASE_100.with_alpha(0.80f));
	r.rect(0, footer_top(), W, S(1), theme::HIGHLIGHT.with_alpha(0.07f));
	const std::vector<ui::Hint> hints = { { "\xC3\x97", "Details" }, { "\xE2\x96\xB3", "Actions" },
		{ "\xE2\x96\xA1", "Refresh catalogs" } };
	ui::hints(r, fonts_.small, hints, x, footer_top() + S(36));

	bar_.draw(r, fonts_);

#if defined(STREMIO_DEV)
	char stats[64];
	snprintf(stats, sizeof(stats), "%d fps \xC2\xB7 %d draw calls", fps_, r.draw_calls());
	r.text(fonts_.small, stats, tabs::content_right() - fonts_.small.measure(stats), 1080 - S(16), theme::BASE_CONTENT_MUTED);
#endif
}
