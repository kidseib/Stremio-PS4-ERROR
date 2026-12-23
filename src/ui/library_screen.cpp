#include "library_screen.h"

#include "../core/access_policy.h"
#include "../core/collections.h"

#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../core/unified.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "../platform/platform.h"
#include "components.h"
#include "nav_policy.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace {

using theme::S;

// The window's own width: a rect or toast placed from it never falls outside
// a small window, whatever the interface scale.
float W() { return theme::canvas_w(); }
#if !defined(STREMIO_PS4)
const int LIBRARY_MOUSE_CHIP_BASE = 100;
const int LIBRARY_MOUSE_CARD_BASE = 1000;
#endif
float margin_x() { return tabs::content_left(); }
float view_w() { return tabs::content_right() - margin_x(); }
using namespace poster_grid;
float title_baseline() { return S(72); }
float chip_h() { return S(52); }
float chip_gap() { return S(12); }
float chips_cy() { return S(142); }
float grid_top() { return S(207); }
float view_h() { return tabs::content_bottom() - grid_top(); }

const char *SORT_LABELS[] = { "Recent", "A\xE2\x80\x93Z", "Most watched" }; // Stremio::LibrarySort order

unified::Item stremio_library_entry(const LibraryItem &item) {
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
        // A series card stays a series even when it remembers the next episode.
        // Only an episode entry may claim an episode identity, otherwise a
        // resumed series never merges with the same server series.
        const std::vector<std::string> images = item.poster_images();
        if (!images.empty()) entry.image_url = images.front();
        const std::vector<std::string> wide = item.landscape_images();
        if (!wide.empty()) entry.backdrop_url = wide.front();
        entry.added_at = item.temp || item.removed ? 0 : item.created_at;
        return entry;
}

unified::Item jellyfin_library_entry(const providers::Connection &connection, const jellyfin::Item &item) {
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
        entry.overview = item.overview;
        entry.added_at = item.date_created;
        if (!item.image_tag.empty()) {
                entry.image_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 480, false,
                                connection.id);
        }
        entry.backdrop_url = jellyfin::artwork_backdrop(connection.base_url, item, 1280, connection.id);
        return entry;
}

Card card_from_group(const unified::Group &group) {
        Card card;
        card.title = group.primary.title;
        card.subtitle = group.primary.subtitle;
        card.type = group.primary.type;
        card.meta_id = group.primary.meta_id;
        card.imdb_id = group.primary.imdb_id;
        card.age_rating = group.primary.age_rating;
        card.poster = group.primary.image_url;
        if (group.primary.year > 0) card.release_info = std::to_string(group.primary.year);
        for (const unified::Item &member : group.sources) {
                if (card.progress < member.progress) card.progress = member.progress;
                if (card.meta_id.empty()) card.meta_id = member.meta_id;
                if (card.imdb_id.empty()) card.imdb_id = member.imdb_id;
                if (card.age_rating.empty()) card.age_rating = member.age_rating;
                if (card.images.empty() && !member.image_url.empty()) {
                        card.images.push_back(member.image_url);
                        if (const auto *connection = providers::store().find(member.connection_id))
                                card.image_headers = jellyfin::auth_headers(*connection);
                }
                if (card.backdrop.empty() && !member.backdrop_url.empty()) {
                        card.backdrop.push_back(member.backdrop_url);
                        if (const auto *connection = providers::store().find(member.connection_id))
                                card.backdrop_headers = jellyfin::auth_headers(*connection);
                }
                CardSource source;
                source.provider_id = member.connection_id;
                source.item_id = member.kind == unified::Kind::STREMIO ? member.video_id : member.item_id;
                source.label = member.kind == unified::Kind::STREMIO ? "Stremio" : member.connection_label;
                source.type = member.type;
                source.meta_id = member.meta_id;
                source.video_id = member.video_id;
                source.season = member.season;
                source.episode = member.episode;
                source.series_id = member.type == "series" ? member.item_id : member.series_id;
                source.series_name = member.type == "series" ? member.title : std::string();
                source.resume_ticks = member.position_ticks;
                card.sources.push_back(std::move(source));
        }
        if (group.sources.size() > 1) {
                card.badge = std::to_string(group.sources.size()) + " sources";
                card.subtitle = "Available from " + std::to_string(group.sources.size()) + " sources";
        } else {
                card.subtitle = group.primary.connection_label +
                                (group.primary.subtitle.empty() ? "" : "  \xC2\xB7  " + group.primary.subtitle);
        }
        if (card.meta_id.empty()) card.meta_id = card.imdb_id;
        return card;
}

// The filters last chosen, kept while the app runs (switching tabs recreates
// the screen).
std::string g_type;
int g_sort = (int)Stremio::LibrarySort::LAST_WATCHED;

} // namespace

LibraryScreen::LibraryScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	rebuild(false);
}

// --- data -> chips and cards -------------------------------------------------------

void LibraryScreen::rebuild(bool keep_selection) {
	Stremio &s = stremio();
	policy_signature_ = access_policy::fingerprint(profile_controls::current());
	seen_collections_rev_ = collections::revision();
	seen_library_rev_ = s.library_rev;
	seen_notifications_rev_ = s.notifications_rev;
	// Stremio is optional. A blocked or signed-out account loses its own
	// library types, but Prism's collections still open here.
	const bool stremio_ok = access_policy::stremio_allowed(profile_controls::current());
	const std::vector<std::string> types = stremio_ok ? s.library_types() : std::vector<std::string>();
	const bool collection = g_type == "@watchlater" || g_type == "@favorites" || g_type == "@library";
	if (g_type == "@continue" || collection) {
		// These chips are Prism's own, not Stremio library types.
	} else if (std::find(types.begin(), types.end(), g_type) == types.end()) {
		g_type.clear();
	}
	std::vector<Chip> chips;
	chips.push_back({ "All", "" });
	chips.push_back({ "Continue", "@continue" });
	chips.push_back({ "Watch later", "@watchlater" });
	chips.push_back({ "Favorites", "@favorites" });
	chips.push_back({ "Library", "@library" });
	for (const std::string &t : types) chips.push_back({ type_label(t), t });
	// A server-only console still needs type filters. These chips use the same
	// keys as Stremio's library types, so the merge below is one path.
	bool any_server = false;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled || !profile_controls::current().can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_BROWSE)) continue;
		any_server = true;
	}
	if (!stremio_ok && any_server) {
		chips.push_back({ "Movies", "movie" });
		chips.push_back({ "Series", "series" });
	}
	if (stremio_ok) {
		for (int i = 0; i < 3; i++) {
			Chip c;
			c.label = SORT_LABELS[i];
			c.sort = i;
			chips.push_back(c);
		}
	}
	const std::string focused_chip = chip_ < (int)chips_.size() ? chips_[chip_].label : "";
	chip_ = 0;
	for (size_t i = 0; i < chips.size(); i++) {
		for (const Chip &old : chips_) {
			if (old.label == chips[i].label) chips[i].focus = old.focus;
		}
		if (chips[i].label == focused_chip) chip_ = (int)i;
	}
	// Types from the left, after the title; sort orders against the right edge.
	float x = margin_x();
	for (Chip &c : chips) {
		c.w = ui::chip_width(fonts_.body, c.label);
		if (c.sort >= 0) continue;
		c.x = x;
		x += c.w + chip_gap();
	}
	x = tabs::content_right();
	for (auto it = chips.rbegin(); it != chips.rend() && it->sort >= 0; ++it) {
		x -= it->w;
		it->x = x;
		x -= chip_gap();
	}
	chips_.swap(chips);

	// Cards.
	const std::string selected_id = keep_selection && selected_ < (int)cards_.size() ? cards_[selected_].meta_id : "";
	std::map<std::string, float> focus;
	for (const Card &c : cards_) focus[c.meta_id] = c.focus;
	cards_.clear();
	status_.clear();
	status_is_error_ = false;
	if (g_type == "@continue") {
		if (!continue_loaded_) {
			status_ = "Gathering Continue Watching\xE2\x80\xA6";
			load_continue();
		} else if (continue_cards_.empty()) {
			status_ = continue_note_.empty() ? "Nothing is in progress on your sources." : continue_note_;
		} else {
			cards_ = continue_cards_;
		}
	} else if (collection) {
		const collections::Kind kind = g_type == "@favorites" ? collections::Kind::Favorites
				: g_type == "@library" ? collections::Kind::Library : collections::Kind::WatchLater;
		const profile_controls::Settings &rules = profile_controls::current();
		for (const collections::Entry &e : collections::list(kind)) {
			if (!access_policy::rating_allowed(rules, access_policy::effective_certification(e.meta_id, e.rating))) continue;
			// A removed server must not hide a saved title: keep it visible so the
			// resolver can reconnect it when the server returns or another provider
			// has the same title. Only a live but blocked service is hidden, and only
			// when there is no shared id to open through.
			const bool live = !e.provider_id.empty() && providers::store().find(e.provider_id) != nullptr;
			if (live && !rules.can_open_service(e.provider_id) && e.meta_id.empty()) continue;
			// A provider entry does not carry a trustworthy library id; with an
			// allowlist in force, leave it out rather than guess.
			if (access_policy::any_library_restricted(rules) && !e.provider_id.empty()) continue;
			Card c;
			c.title = e.title;
			c.type = e.type;
			c.meta_id = e.meta_id;
			c.subtitle = e.year > 0 ? std::to_string(e.year) : "";
			if (!e.poster.empty()) c.images.push_back(e.poster);
			for (const std::string &header : e.poster_headers) c.image_headers.push_back(header);
			if (!e.provider_id.empty() && providers::store().find(e.provider_id)) {
				CardSource source;
				source.provider_id = e.provider_id;
				source.item_id = e.item_id;
				source.type = e.type;
				source.label = "Server";
				c.sources.push_back(source);
			}
			auto f = focus.find(c.meta_id);
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(c);
		}
		if (cards_.empty()) {
			status_ = g_type == "@favorites" ? "No favorites yet. Open a title and choose Favorite."
				: g_type == "@library" ? "Nothing saved yet. Press " + std::string(ui::prompt_name(ui::Prompt::Triangle)) + " on a card and choose Add to Library."
											  : "Watch later is empty. Open a title and choose Watch later.";
		}
	} else {
		// One Library. Stremio's own library and every permitted server view are
		// grouped by the shared identity rules, so a title that exists in both is
		// one card with both playable sources.
		ensure_server_library();
		const profile_controls::Settings &rules = profile_controls::current();
		bool hidden = false, stremio_loading = false;
		std::string stremio_error;
		std::vector<unified::Item> all;
		if (stremio_ok && s.logged_in()) {
			if (!s.library_loaded()) {
				stremio_loading = true;
			} else if (!s.library_error().empty()) {
				stremio_error = s.library_error();
			} else {
				for (const LibraryItem *item : s.library(g_type, (Stremio::LibrarySort)g_sort)) {
					if (!access_policy::rating_allowed(rules,
								access_policy::effective_certification(item->id, item->certification))) {
						hidden = true;
						continue;
					}
					all.push_back(stremio_library_entry(*item));
				}
			}
		}
		for (const unified::Item &item : server_items_) {
			if (!item.connection_id.empty() && !rules.can_open_service(item.connection_id)) continue;
			if (!access_policy::rating_allowed(rules, item.age_rating)) {
				hidden = true;
				continue;
			}
			if (!g_type.empty() && item.type != g_type) continue;
			all.push_back(item);
		}
		if (g_sort == (int)Stremio::LibrarySort::NAME) {
			std::stable_sort(all.begin(), all.end(),
					[](const unified::Item &a, const unified::Item &b) { return unified::title_key(a.title) < unified::title_key(b.title); });
		}
		for (const unified::Group &group : unified::group(all, all.size())) {
			Card c = card_from_group(group);
			if (group.sources.size() == 1 && group.primary.kind == unified::Kind::STREMIO) {
				const int n = s.notification_count(group.primary.item_id);
				if (n > 0) c.badge = std::to_string(n) + " new";
			}
			auto f = focus.find(c.meta_id);
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(std::move(c));
		}
		if (cards_.empty()) {
			if (stremio_loading || (server_loading_ && !server_loaded_)) {
				status_ = stremio_loading ? "Loading your library\xE2\x80\xA6" : "Gathering your services\xE2\x80\xA6";
			} else if (!stremio_error.empty()) {
				status_ = "Couldn't load your Stremio library: " + stremio_error;
				status_is_error_ = true;
			} else if (!server_note_.empty()) {
				status_ = server_note_;
				status_is_error_ = true;
			} else if (!stremio_ok && !any_server) {
				status_ = "Stremio is blocked or signed out. Watch later, Favorites and Library still work; connect a server in Settings.";
			} else {
				status_ = hidden ? "Nothing here is allowed for this profile." : "Nothing here yet. Add titles from Details or a server.";
			}
		}
	}
	selected_ = 0;
	for (size_t i = 0; i < cards_.size(); i++) {
		if (cards_[i].meta_id == selected_id) selected_ = (int)i;
	}

	// Before the user has moved, focus starts on the grid once it has cards.
	if (!user_moved_) zone_ = cards_.empty() ? FILTERS : GRID;
	if (zone_ == GRID && cards_.empty()) zone_ = FILTERS;
}

void LibraryScreen::load_continue() {
	if (continue_loading_) return;
	const int gen = ++continue_gen_;
	continue_loading_ = true;
	continue_loaded_ = false;
	continue_cards_.clear();
	continue_note_.clear();
	continue_by_source_.clear();
	continue_local_.clear();
	const profile_controls::Settings &rules = profile_controls::current();
	std::vector<const providers::Connection *> permitted;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_PROGRESS)) continue;
		permitted.push_back(&connection);
	}
	if (permitted.size() > 6) permitted.resize(6);
	std::weak_ptr<int> alive = alive_;
	// The local Stremio items need no request (and are not read at all when
	// Stremio is blocked for this profile).
	std::vector<unified::Item> &local = continue_local_;
	if (access_policy::stremio_allowed(rules))
	for (const LibraryItem *item : stremio().continue_watching()) {
		if (!access_policy::rating_allowed(rules, access_policy::effective_certification(item->id, item->certification))) continue;
		unified::Item entry;
		entry.kind = unified::Kind::STREMIO;
		entry.age_rating = access_policy::effective_certification(item->id, item->certification);
		entry.item_id = item->id;
		entry.meta_id = item->id;
		entry.video_id = item->resume_video_id();
		entry.title = item->name;
		entry.subtitle = item->episode_label();
		entry.type = item->type;
		entry.progress = item->progress();
		if (item->id.rfind("tt", 0) == 0) entry.imdb_id = item->id;
		const std::vector<std::string> images = item->poster_images();
		if (!images.empty()) entry.image_url = images.front();
		local.push_back(std::move(entry));
	}
	auto remaining = std::make_shared<int>((int)permitted.size());
	auto rebuild_merged = [this, local, remaining, gen, alive]() {
		if (alive.expired() || gen != continue_gen_) return;
		build_continue();
	};
	build_continue(); // Stremio first, servers as they answer
	for (const providers::Connection *c : permitted) {
		const providers::Connection connection = *c;
		jellyfin::fetch_resume(connection, 8,
				[this, alive, gen, connection, remaining, rebuild_merged](bool ok, std::vector<jellyfin::Item> &items,
						const std::string &) {
					if (alive.expired() || gen != continue_gen_) return;
					if (ok) {
						std::vector<unified::Item> &entries = continue_by_source_[connection.id];
						entries.clear();
						const profile_controls::Settings &rules = profile_controls::current();
						for (const jellyfin::Item &item : items) {
							if (!access_policy::library_id_allowed(rules, connection.id, item.library_id)) continue;
							if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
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
							entry.age_rating = item.official_rating;
							entry.progress = (float)item.progress();
							entry.position_ticks = item.position_ticks;
							if (!item.image_tag.empty()) {
								entry.image_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 480,
										false, connection.id);
							}
							entries.push_back(std::move(entry));
						}
					}
					if (--*remaining <= 0) continue_loading_ = false;
					rebuild_merged();
				});
	}
	if (permitted.empty()) continue_loading_ = false;
}

void LibraryScreen::build_continue() {
	// Interleave the sources so the grid does not show one provider first.
	std::vector<std::vector<unified::Item> *> lists;
	lists.push_back(&continue_local_);
	std::vector<std::string> order;
	for (const auto &entry : continue_by_source_) order.push_back(entry.first);
	std::sort(order.begin(), order.end());
	for (const std::string &id : order) lists.push_back(&continue_by_source_[id]);
	size_t longest = 0;
	for (auto *list : lists) longest = std::max(longest, list->size());
	std::vector<unified::Item> all;
	for (size_t i = 0; i < longest; i++) {
		for (auto *list : lists) {
			if (i < list->size()) all.push_back((*list)[i]);
		}
	}
	continue_cards_.clear();
	for (const unified::Group &group : unified::group(all, 20)) {
		Card card;
		card.title = group.primary.title;
		card.subtitle = group.primary.subtitle;
		card.type = group.primary.type;
		card.meta_id = group.primary.kind == unified::Kind::STREMIO ? group.primary.item_id : group.primary.meta_id;
		card.imdb_id = group.primary.imdb_id;
		card.age_rating = group.primary.age_rating;
		card.progress = group.primary.progress;
		for (const unified::Item &member : group.sources) {
		        if (card.meta_id.empty()) card.meta_id = member.meta_id;
		        if (card.imdb_id.empty()) card.imdb_id = member.imdb_id;
			if (card.age_rating.empty() && !member.age_rating.empty()) card.age_rating = member.age_rating;
			CardSource source;
			source.provider_id = member.connection_id;
			source.item_id = member.kind == unified::Kind::STREMIO ? member.video_id : member.item_id;
			source.label = member.kind == unified::Kind::STREMIO ? "Stremio" : member.connection_label;
			source.type = member.type;
			source.meta_id = member.meta_id;
			source.video_id = member.video_id;
			source.season = member.season;
			source.episode = member.episode;
			source.series_id = member.type == "series" ? member.item_id : member.series_id;
			source.series_name = member.type == "series" ? member.title : std::string();
			source.resume_ticks = member.position_ticks;
			card.sources.push_back(std::move(source));
			if (card.images.empty() && !member.image_url.empty()) {
				card.images.push_back(member.image_url);
				if (const auto *connection = providers::store().find(member.connection_id))
					card.image_headers = jellyfin::auth_headers(*connection);
			}
		}
		if (group.sources.size() > 1) card.badge = std::to_string(group.sources.size()) + " sources";
		if (card.meta_id.empty()) card.meta_id = card.imdb_id;
		continue_cards_.push_back(std::move(card));
	}
	continue_loaded_ = true;
	if (g_type == "@continue") {
		// The screen may have rendered "Gathering…" before this answer arrived.
		cards_ = continue_cards_;
		status_.clear();
		status_is_error_ = false;
		if (selected_ >= (int)cards_.size()) selected_ = 0;
	}
	scroll_ = 0;
}

void LibraryScreen::ensure_server_library() {
	const profile_controls::Settings &rules = profile_controls::current();
	std::string signature = access_policy::fingerprint(rules) + ";";
	int servers = 0;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_BROWSE)) continue;
		servers++;
		signature += connection.id + ":" + connection.base_url + ":" + connection.user_id + ";";
	}
	if (signature == server_signature_) {
		if (servers > 0 && !server_loaded_ && !server_loading_) load_server_library();
		return;
	}
	server_signature_ = signature;
	server_gen_++;
	server_loaded_ = servers == 0;
	server_loading_ = false;
	server_note_.clear();
	server_items_.clear();
	if (servers > 0) load_server_library();
}

void LibraryScreen::load_server_library() {
	if (server_loading_) return;
	const profile_controls::Settings rules = profile_controls::current();
	std::vector<providers::Connection> permitted;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_BROWSE)) continue;
		permitted.push_back(connection);
	}
	server_loading_ = true;
	server_loaded_ = false;
	server_note_.clear();
	server_items_.clear();
	if (permitted.empty()) {
		server_loading_ = false;
		server_loaded_ = true;
		return;
	}
	const int gen = server_gen_;
	std::weak_ptr<int> alive = alive_;
	auto pending = std::make_shared<int>((int)permitted.size());
	auto finish_one = [this, alive, gen, pending]() {
		if (alive.expired() || gen != server_gen_) return;
		if (--*pending > 0) return;
		server_loading_ = false;
		server_loaded_ = true;
		rebuild(true);
	};
	for (const providers::Connection &connection : permitted) {
		jellyfin::fetch_views(connection,
				[this, alive, gen, pending, finish_one, connection, rules](bool ok,
						std::vector<jellyfin::Library> &views, const std::string &error) {
					if (alive.expired() || gen != server_gen_) return;
					if (!ok) {
						server_note_ = error.empty() ? "A server's libraries could not be listed." : error;
						finish_one();
						return;
					}
					std::vector<jellyfin::Library> allowed;
					for (const jellyfin::Library &view : views) {
						if (!view.browsable()) continue;
						if (!access_policy::library_allowed(rules,
										access_policy::library_key(connection.id, view.id))) continue;
						allowed.push_back(view);
					}
					if (allowed.empty()) {
						finish_one();
						return;
					}
					*pending += (int)allowed.size() - 1;
					for (const jellyfin::Library &view : allowed) {
						jellyfin::fetch_items(connection, view.id, 0, 200,
								[this, alive, gen, finish_one, connection, rules, view](bool loaded,
										std::vector<jellyfin::Item> &items, const std::string &item_error) {
									if (alive.expired() || gen != server_gen_) return;
									if (!loaded) {
										if (server_note_.empty())
											server_note_ = item_error.empty()
													? "A server library could not be loaded."
													: item_error;
										finish_one();
										return;
									}
									for (const jellyfin::Item &item : items) {
										if (!access_policy::library_id_allowed(rules, connection.id, item.library_id)) continue;
										if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
										server_items_.push_back(jellyfin_library_entry(connection, item));
									}
									finish_one();
								});
					}
				});
	}
}

void LibraryScreen::open_card(const Card &card) {
    // Accept opens the universal Details page, even when several servers hold the
    // title. Source choice belongs there, not in a picker that replaces it.
    Card copy = card;
    if (!copy.meta_id.empty()) {
            if (const LibraryItem *item = stremio().library_item(copy.meta_id)) copy.images = item->landscape_images();
    }
    open_details(copy, fonts_, navigator_);
}

bool LibraryScreen::chip_active(const Chip &c) const {
	return c.sort >= 0 ? c.sort == g_sort : c.type == g_type;
}

void LibraryScreen::activate_chip() {
	const Chip &c = chips_[chip_];
	if (chip_active(c)) return;
	if (c.sort >= 0) g_sort = c.sort;
	else g_type = c.type;
	scroll_ = 0;
	rebuild(false);
}

// --- input --------------------------------------------------------------------------

void LibraryScreen::move(int dx, int dy) {
	const int count = (int)cards_.size();
	switch (zone_) {
		case FILTERS:
			chip_ = std::clamp(chip_ + dx, 0, (int)chips_.size() - 1);
			if (dy > 0) zone_ = count > 0 ? GRID : BAR;
			break;
		case GRID: {
			const int row = selected_ / columns(), last_row = (count - 1) / columns();
			if (dx != 0) { // stays within the row
				if (dx < 0 && selected_ % columns() == 0) {
					zone_ = BAR; // off the left edge: the rail
					break;
				}
				const int target = selected_ + dx;
				if (target >= 0 && target < count && target / columns() == row) selected_ = target;
			} else if (dy < 0) {
				if (row > 0) selected_ -= columns();
				else zone_ = FILTERS;
			} else if (dy > 0) {
				if (row < last_row) selected_ = std::min(selected_ + columns(), count - 1);
				else zone_ = BAR;
			}
			break;
		}
		case BAR: // left/right handled by the bar
			if (dy < 0) zone_ = count > 0 ? GRID : FILTERS;
			break;
	}
}

void LibraryScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (menu_.active()) {
		const int choice = menu_.update(dt, pressed);
		if (choice >= 0 && choice < (int)menu_items_.size()) {
			const ui::QuickMenu::Action action = menu_items_[choice].action;
			const std::string message = card_actions::run(action, menu_card_, fonts_, navigator_);
			if (!message.empty()) toast_.show(message);
			if (action == ui::QuickMenu::Action::RemoveProgress ||
					action == ui::QuickMenu::Action::WatchLater ||
					action == ui::QuickMenu::Action::Favorites ||
					action == ui::QuickMenu::Action::Library ||
					action == ui::QuickMenu::Action::Watched)
				rebuild(true);
		}
		return;
	}
	if ((pressed & platform::BUTTON_TRIANGLE) && zone_ == GRID && selected_ >= 0 && selected_ < (int)cards_.size()) {
		menu_card_ = cards_[selected_];
		menu_items_ = card_actions::menu(menu_card_);
		menu_.open(menu_items_);
		return;
	}
	Stremio &s = stremio();
	if (access_policy::fingerprint(profile_controls::current()) != policy_signature_) {
		// Continue rows carry per-server ratings and permissions, so the cached
		// answer cannot be reused after a policy edit. Bumping the generation
		// also rejects in-flight server replies from the old policy.
		continue_gen_++;
		continue_loading_ = false;
		continue_loaded_ = false;
		continue_cards_.clear();
		continue_by_source_.clear();
		continue_local_.clear();
		rebuild(true);
	}
	if (s.library_rev != seen_library_rev_ || s.notifications_rev != seen_notifications_rev_) rebuild(true);
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	// Back from the library content focuses the rail; the filter, card and
	// scroll position are kept.
	if ((pressed & platform::BUTTON_BACK) && nav::focuses_rail({ zone_ == BAR })) {
		zone_ = BAR;
		pressed &= ~platform::BUTTON_BACK;
	}
	if (zone_ == BAR) {
		if ((pressed & platform::BUTTON_RIGHT) && !cards_.empty()) {
			zone_ = GRID;
			user_moved_ = true;
			return;
		}
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
	}
	if (zone_ != BAR && (pressed & platform::BUTTON_LEFT)) move(-1, 0);
	if (zone_ != BAR && (pressed & platform::BUTTON_RIGHT)) move(1, 0);
	if (pressed & platform::BUTTON_UP) move(0, -1);
	if (pressed & platform::BUTTON_DOWN) move(0, 1);
	if (pressed & platform::DIRECTIONS) user_moved_ = true;
	if (pressed & platform::BUTTON_ACCEPT) {
		if (zone_ == FILTERS) {
			activate_chip();
		} else if (zone_ == GRID) {
			open_card(cards_[selected_]);
		}
	}

	for (int i = 0; i < (int)chips_.size(); i++) {
		chips_[i].focus = ui::approach(chips_[i].focus, (zone_ == FILTERS && i == chip_) ? 1.0f : 0.0f, dt);
	}
	for (int i = 0; i < (int)cards_.size(); i++) {
		cards_[i].focus = ui::approach(cards_[i].focus, (zone_ == GRID && i == selected_) ? 1.0f : 0.0f, dt);
	}
	if (zone_ == GRID) scroll_ = ui::follow(scroll_, (selected_ / columns()) * pitch(), cell_h(), view_h(), dt);
	bar_.update(dt, zone_ == BAR);
}

#if !defined(STREMIO_PS4)
// The pointer picks a chip or a card, and the wheel scrolls the grid the way
// the pad does: one row per notch. The rail keeps its own targets.
void LibraryScreen::mouse_hover(int target) {
	if (menu_.active()) {
		menu_.mouse_hover(target);
		return;
	}
	user_moved_ = true;
	if (target >= tabs::TabBar::MOUSE_BASE) {
		zone_ = BAR;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return;
	}
	if (target >= LIBRARY_MOUSE_CHIP_BASE && target < LIBRARY_MOUSE_CARD_BASE) {
		const int i = target - LIBRARY_MOUSE_CHIP_BASE;
		if (i >= 0 && i < (int)chips_.size()) {
			zone_ = FILTERS;
			chip_ = i;
		}
		return;
	}
	if (target >= LIBRARY_MOUSE_CARD_BASE) {
		const int i = target - LIBRARY_MOUSE_CARD_BASE;
		if (i >= 0 && i < (int)cards_.size()) {
			zone_ = GRID;
			selected_ = i;
		}
	}
}

bool LibraryScreen::mouse_click(int target) {
	if (menu_.active()) {
		menu_.mouse_click(target);
		return false;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		// Open the page on the click itself. The old path returned true and
		// waited for the main loop to replay the click as Select, which only
		// worked when this screen already treated the rail as focused.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, navigator_);
		return false;
	}
	if (target >= LIBRARY_MOUSE_CHIP_BASE && target < LIBRARY_MOUSE_CARD_BASE) {
		mouse_hover(target);
		// A clicked filter chip says which one it is, so a click can be proven from
		// the log the same way a card click is.
		const int i = target - LIBRARY_MOUSE_CHIP_BASE;
		if (i >= 0 && i < (int)chips_.size()) {
			platform::log("library chip click: chip=%d label='%s' type='%s'", i,
					chips_[i].label.c_str(), chips_[i].type.c_str());
			// The click is the action, so the list below changes now. activate_chip
			// returns at once for the chip that is already active, which is what
			// keeps a second click on that chip from rebuilding the grid and
			// losing its place.
			activate_chip();
		}
		return false;
	}
	if (target >= LIBRARY_MOUSE_CARD_BASE) {
		mouse_hover(target);
		const int i = target - LIBRARY_MOUSE_CARD_BASE;
		if (i >= 0 && i < (int)cards_.size()) {
			const Card &card = cards_[i];
			std::string sources;
			for (const CardSource &source : card.sources)
				sources += (sources.empty() ? "" : ",") + (source.provider_id.empty() ? "stremio" : source.provider_id) +
					":" + source.item_id + ":s" + std::to_string(source.season) + "e" + std::to_string(source.episode);
			platform::log("library click: card='%s' type='%s' meta_id='%s' sub='%s' sources=[%s]",
					card.title.c_str(), card.type.c_str(), card.meta_id.c_str(), card.subtitle.c_str(), sources.c_str());
		}
		return zone_ == GRID; // Select opens the card
	}
	return false;
}

void LibraryScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	if (zone_ == GRID) {
		const int rows = ((int)cards_.size() + columns() - 1) / columns();
		const float content_h = rows > 0 ? rows * pitch() - (pitch() - cell_h()) : 0;
		const float max_scroll = std::max(0.0f, content_h - view_h());
		wheel_scroll_ = std::clamp(wheel_scroll_ - delta * S(90), 0.0f, max_scroll);
	} else if (zone_ == FILTERS) {
		move(delta > 0 ? -1 : 1, 0);
	}
}
#endif

// --- drawing --------------------------------------------------------------------------

void LibraryScreen::draw(Renderer &r) {
	if (!status_.empty()) {
		r.text(fonts_.body, fonts_.body.ellipsize(status_, view_w()), margin_x(), grid_top() + S(40),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}
	// The focused card last, so it overlaps its neighbours.
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
			const float x = margin_x() + (i % columns()) * (card_w() + gap());
			const float y = grid_top() + (i / columns()) * pitch() - scroll_;
			if (y > tabs::content_bottom() || y + cell_h() < 0) continue; // off screen: don't load its art
			draw_poster(r, fonts_, cards_[i], x, y, card_w(), card_h());
#if !defined(STREMIO_PS4)
			ui::mouse_target(LIBRARY_MOUSE_CARD_BASE + i, x, y, card_w(), card_h());
#endif
		}
	}

	// Header band (covers cards scrolled under it): title and filter chips.
	r.rect(0, 0, W(), grid_top() - S(24), theme::BASE_100);
	r.text(fonts_.page_header, "Library", margin_x(), title_baseline(), theme::BASE_CONTENT);
	float shift = 0;
	if (chip_ >= 0 && chip_ < (int)chips_.size() && chips_[chip_].sort < 0)
		shift = std::max(0.0f, chips_[chip_].x + chips_[chip_].w - tabs::content_right());
	for (int pass = 0; pass < 2; pass++) { // the focused chip last, over its neighbours
		for (const Chip &c : chips_) {
			if ((pass == 0) == (c.focus > 0.5f)) continue;
			const float x = c.x - (c.sort < 0 ? shift : 0);
			if (x < margin_x() || x + c.w > tabs::content_right() + 0.1f) continue;
			ui::chip(r, fonts_.body, c.label, x, (c.sort < 0 ? chips_cy() : S(64)) - chip_h() / 2, c.w, chip_h(), chip_active(c), c.focus);
#if !defined(STREMIO_PS4)
			ui::mouse_target(LIBRARY_MOUSE_CHIP_BASE + (int)(&c - chips_.data()), x,
					(c.sort < 0 ? chips_cy() : S(64)) - chip_h() / 2, c.w, chip_h());
#endif
		}
	}

	menu_.draw(r, fonts_);
	toast_.draw(r, fonts_.body, W() / 2, theme::canvas_h() - S(110));
	bar_.draw(r, fonts_);
}
