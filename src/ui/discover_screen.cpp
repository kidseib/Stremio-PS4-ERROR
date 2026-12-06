#include "discover_screen.h"

#include "../core/access_policy.h"
#include "../core/media_resolver.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../core/unified.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "../platform/platform.h"
#include "components.h"
#include "nav_policy.h"
#include "provider_details_screen.h"
#include "provider_play.h"
#include "theme.h"
#include "view_all_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>

namespace {

using theme::S;
using namespace poster_grid;

const float W = 1920;
float margin_x() { return tabs::content_left(); }
float view_w() { return tabs::content_right() - margin_x(); }
float title_baseline() { return S(72); }
float grid_top() { return S(118); }

// The filter drop-down: a panel under the title with one list per column.
float menu_top() { return S(94); }
float menu_pad() { return S(24); }
float menu_gap() { return S(24); }
float list_top() { return menu_top() + menu_pad() + S(46); } // under the column titles
float menu_row_h() { return S(56); }
float menu_row_gap() { return S(6); }
float column_w(int column) { return S(column == 1 ? 440 : 300); } // catalog names are the longest

// Cinemeta's "New" catalog filters by year with its "genre" extra.
bool all_years(const std::vector<std::string> &options) {
	int years = 0;
	for (const std::string &o : options) {
		if (o.empty()) continue;
		if (o.size() != 4 || !std::all_of(o.begin(), o.end(), [](char c) { return isdigit((unsigned char)c); })) return false;
		years++;
	}
	return years > 0;
}

std::string card_key(const Card &c) {
        return c.meta_id.empty() ? c.title + "|" + c.release_info : c.meta_id;
}

unified::Item stremio_entry(const MetaItem &m) {
        unified::Item e;
        e.kind = unified::Kind::STREMIO;
        e.connection_label = "Stremio";
        e.item_id = m.id;
        e.meta_id = m.id;
        e.title = m.name;
        e.type = m.type;
        e.year = media_resolver::year_from_text(m.release_info);
        e.age_rating = m.certification;
        if (m.id.rfind("tt", 0) == 0) e.imdb_id = m.id;
        if (!m.poster_images().empty()) e.image_url = m.poster_images().front();
        if (!m.landscape_images().empty()) e.backdrop_url = m.landscape_images().front();
        return e;
}

unified::Item server_entry(const providers::Connection &connection, const jellyfin::Item &item) {
        unified::Item e;
        e.kind = unified::Kind::CONNECTION;
        e.connection_id = connection.id;
        e.connection_label = connection.label.empty() ? jellyfin::server_label(connection.base_url) : connection.label;
        e.item_id = item.id;
        e.title = item.name;
        e.type = item.is_series() ? "series" : "movie";
        e.imdb_id = item.imdb_id;
        e.tmdb_id = item.tmdb_id;
        e.tvdb_id = item.tvdb_id;
        e.series_imdb_id = item.series_imdb_id;
        e.series_tmdb_id = item.series_tmdb_id;
        e.series_tvdb_id = item.series_tvdb_id;
        e.year = item.year;
        e.age_rating = item.official_rating;
        e.overview = item.overview;
        e.position_ticks = item.position_ticks;
        e.progress = (float)item.progress();
        e.added_at = item.date_created;
        if (!item.image_tag.empty())
                e.image_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 600, false, connection.id);
        if (!item.backdrop_tag.empty())
                e.backdrop_url = jellyfin::artwork_url(connection.base_url, item.id, item.backdrop_tag, 1280, true, connection.id);
        else if (!item.image_tag.empty())
                e.backdrop_url = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 1280, false, connection.id);
        return e;
}

unified::Item card_entry(const Card &c) {
        unified::Item e;
        e.kind = unified::Kind::CONNECTION;
        e.title = c.title;
        e.type = c.type;
        e.year = media_resolver::year_from_text(c.release_info);
        e.imdb_id = c.imdb_id;
        e.age_rating = c.age_rating;
        return e;
}

Card server_card(const providers::Connection &connection, const jellyfin::Item &item) {
        Card c;
        c.title = item.name;
        c.subtitle = item.is_series() ? (item.year > 0 ? std::to_string(item.year) : "Series")
                                     : (item.year > 0 ? std::to_string(item.year) : "Movie");
        c.type = item.is_series() ? "series" : "movie";
        c.imdb_id = item.imdb_id;
        c.meta_id = item.imdb_id;
        c.age_rating = item.official_rating;
        c.overview = item.overview;
        c.release_info = item.year > 0 ? std::to_string(item.year) : std::string();
        c.library_id = item.library_id;
        c.progress = (float)item.progress();
        if (!item.image_tag.empty()) {
                c.poster = jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 600, false, connection.id);
                c.images.push_back(c.poster);
                c.image_headers = jellyfin::auth_headers(connection);
        }
        if (!item.backdrop_tag.empty()) {
                c.backdrop.push_back(jellyfin::artwork_url(connection.base_url, item.id, item.backdrop_tag, 1280, true, connection.id));
                c.backdrop_headers = jellyfin::auth_headers(connection);
        }
        CardSource source;
        source.provider_id = connection.id;
        source.item_id = item.id;
        source.label = connection.label.empty() ? jellyfin::server_label(connection.base_url) : connection.label;
        source.type = item.is_series() ? "series" : "movie";
        source.series_id = item.is_series() ? item.id : std::string();
        source.series_name = item.is_series() ? item.name : std::string();
        source.season = item.season;
        source.episode = item.episode;
        source.rating = item.official_rating;
        source.library_id = item.library_id;
        source.resume_ticks = item.position_ticks;
        c.sources.push_back(std::move(source));
        return c;
}

} // namespace

DiscoverScreen::DiscoverScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	if (access_policy::stremio_allowed(profile_controls::current())) stremio().discover_open();
	rebuild();
}

// --- data -> cards --------------------------------------------------------------------

void DiscoverScreen::rebuild() {
	Stremio &s = stremio();
	const Discover &d = s.discover();
	const profile_controls::Settings &rules = profile_controls::current();
	const bool stremio_on = access_policy::stremio_allowed(rules);
	policy_signature_ = access_policy::fingerprint(rules);
	seen_discover_rev_ = s.discover_rev;
	seen_library_rev_ = s.library_rev;
	seen_notifications_rev_ = s.notifications_rev;

	// Cards, keeping the focused title (by id) when it's still there.
	const std::string selected_id = selected_ < (int)cards_.size() ? card_key(cards_[selected_]) : "";
	std::map<std::string, float> focus;
	for (const Card &c : cards_) focus[card_key(c)] = c.focus;
	cards_.clear();

	// Discover belongs to the whole app, not only to Stremio. Even when Stremio
	// is unavailable, the same grid starts with a provider-neutral way into the
	// shared catalog and each permitted native service, so a blocked profile
	// never lands on an empty page.
	Card all;
	all.title = "All sources";
	all.subtitle = "Everything your services offer";
	all.type = "all-sources";
	all.meta_id = "all-sources";
	all.badge = "Provider neutral";
	cards_.push_back(std::move(all));
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
		Card service;
		service.title = connection.label.empty() ? jellyfin::server_label(connection.base_url) : connection.label;
		service.subtitle = "Open this service";
		service.type = "provider-entry";
		service.meta_id = "provider:" + connection.id;
		service.badge = "Service";
		cards_.push_back(std::move(service));
	}
	native_count_ = (int)cards_.size();
	for (Card c : server_cards_) {
		auto f = focus.find(card_key(c));
		if (f != focus.end()) c.focus = f->second;
		cards_.push_back(std::move(c));
	}
	stremio_start_ = (int)cards_.size();
	if (stremio_on) {
		for (const MetaItem &m : d.items) {
			if (!access_policy::rating_allowed(rules, access_policy::effective_certification(m.id, m.certification))) continue;
			Card c = Card::from_meta(m);
			c.images = m.poster_images();
			if (const LibraryItem *item = s.library_item(m.id)) {
				if (item->is_in_continue_watching()) c.progress = item->progress();
				const int n = s.notification_count(item->id);
				if (n > 0) c.badge = std::to_string(n) + " new";
			}
			auto f = focus.find(card_key(c));
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(std::move(c));
		}
	}
	selected_ = 0;
	for (size_t i = 0; i < cards_.size(); i++) {
		if (card_key(cards_[i]) == selected_id) selected_ = (int)i;
	}
	if (cards_.empty()) scroll_ = 0;
	// Before the user has moved, focus starts on the grid once it has cards.
	if (!user_moved_) zone_ = cards_.empty() ? BAR : GRID;
	if (zone_ == GRID && cards_.empty()) zone_ = BAR;

	status_.clear();
	status_is_error_ = false;
	if (!stremio_on) {
		status_ = "Stremio is blocked for this profile; your permitted services remain here.";
		status_is_error_ = true;
	} else if (cards_.size() == (size_t)native_count_ && server_cards_.empty()) {
		if (!s.addons_loaded()) {
			status_ = "Loading your add-ons\xE2\x80\xA6";
		} else if (d.types.empty()) {
			status_ = s.addons_error().empty() ? "None of your add-ons have catalogs to browse."
											   : "Couldn't load your add-ons: " + s.addons_error();
			status_is_error_ = !s.addons_error().empty();
		} else if (d.loading) {
			status_ = "Loading\xE2\x80\xA6";
		} else if (!d.error.empty()) {
			status_ = "Couldn't load this catalog: " + d.error;
			status_is_error_ = true;
		} else {
			status_ = d.items.empty() ? "Nothing in this catalog."
									  : "Nothing here matches this profile's age limit.";
		}
	}

	// The drop-down's other columns follow what's chosen.
	for (int c = 0; c < COLUMNS; c++) {
		const int n = (int)column_items(c).size();
		if (!menu_open_ || c != menu_column_) columns_[c].selected = column_active(c);
		columns_[c].selected = std::clamp(columns_[c].selected, 0, std::max(0, n - 1));
	}
	if (menu_column_ == FILTER && column_items(FILTER).empty()) menu_column_ = CATALOG;
}

std::vector<std::string> DiscoverScreen::column_items(int column) const {
	const Discover &d = stremio().discover();
	std::vector<std::string> items;
	if (column == TYPE) {
		for (const std::string &t : d.types) items.push_back(type_label(t));
	} else if (column == CATALOG) {
		items = d.catalogs;
	} else {
		for (const std::string &f : d.filter_options) items.push_back(f.empty() ? "All" : f);
	}
	return items;
}

int DiscoverScreen::column_active(int column) const {
	const Discover &d = stremio().discover();
	if (column == TYPE) return (int)(std::find(d.types.begin(), d.types.end(), d.type) - d.types.begin());
	if (column == CATALOG) return d.catalog;
	return (int)(std::find(d.filter_options.begin(), d.filter_options.end(), d.filter) - d.filter_options.begin());
}

// --- input ----------------------------------------------------------------------------

void DiscoverScreen::open_all_sources() {
	const std::string type = stremio().discover().type;
	const ViewAllScreen::Mode mode = type == "movie" ? ViewAllScreen::Mode::Movies
			: type == "series" ? ViewAllScreen::Mode::Shows : ViewAllScreen::Mode::Recent;
	navigator_.push(std::unique_ptr<Screen>(new ViewAllScreen(fonts_, navigator_,
			type == "movie" ? "All sources \xC2\xB7 Movies" : type == "series" ? "All sources \xC2\xB7 Shows"
																									: "All sources", mode)));
}

void DiscoverScreen::open_menu() {
	if (!access_policy::stremio_allowed(profile_controls::current())) return;
	menu_open_ = true;
	menu_column_ = TYPE;
	for (int c = 0; c < COLUMNS; c++) columns_[c].selected = std::max(0, column_active(c));
}

void DiscoverScreen::update_menu(uint32_t pressed) {
	if (!access_policy::stremio_allowed(profile_controls::current())) {
		menu_open_ = false;
		return;
	}
	const int count = (int)column_items(menu_column_).size();
	Column &col = columns_[menu_column_];
	if (pressed & platform::BUTTON_UP) col.selected = std::max(0, col.selected - 1);
	if (pressed & platform::BUTTON_DOWN) col.selected = std::min(count - 1, col.selected + 1);
	if ((pressed & platform::BUTTON_LEFT) && menu_column_ > TYPE) menu_column_--;
	if ((pressed & platform::BUTTON_RIGHT) && menu_column_ + 1 < COLUMNS && !column_items(menu_column_ + 1).empty()) {
		menu_column_++;
	}
	if ((pressed & platform::BUTTON_ACCEPT) && col.selected < count && col.selected != column_active(menu_column_)) {
		// Applies at once; the drop-down stays open for the next choice.
		Stremio &s = stremio();
		const Discover &d = s.discover();
		if (menu_column_ == TYPE) {
			s.discover_select(d.types[col.selected], 0, "");
		} else if (menu_column_ == CATALOG) {
			s.discover_select(d.type, col.selected, "");
		} else {
			s.discover_select(d.type, d.catalog, d.filter_options[col.selected]);
		}
		selected_ = 0;
		scroll_ = 0;
	}
	if (pressed & (platform::BUTTON_BACK | platform::BUTTON_SQUARE)) {
		menu_open_ = false;
		if (!cards_.empty()) zone_ = GRID;
	}
}

void DiscoverScreen::move(int dx, int dy) {
	const int count = (int)cards_.size();
	if (zone_ == GRID) {
		const int cols = columns(), row = selected_ / cols, last_row = (count - 1) / cols;
		if (dx != 0) { // stays within the row
			if (dx < 0 && selected_ % cols == 0) {
				zone_ = BAR; // off the left edge: the rail
				return;
			}
			const int target = selected_ + dx;
			if (target >= 0 && target < count && target / cols == row) selected_ = target;
		} else if (dy < 0) {
			if (row > 0) selected_ -= cols;
		} else if (dy > 0) {
			const Discover &d = stremio().discover();
			if (row < last_row) selected_ = std::min(selected_ + cols, count - 1);
			else if (!d.loading && !d.has_more) zone_ = BAR; // else the next page is on its way
		}
	} else if (dy < 0 && count > 0) { // the bar handles left / right
		zone_ = GRID;
	}
}

void DiscoverScreen::ensure_server_cards() {
        if (server_loading_ > 0) return;
        const profile_controls::Settings &rules = profile_controls::current();
        const std::string signature = access_policy::fingerprint(rules);
        if (server_loaded_ && signature == server_signature_) return;
        server_signature_ = signature;
        server_cards_.clear();
        server_note_.clear();
        server_loaded_ = false;
        std::vector<providers::Connection> eligible;
        for (const providers::Connection &connection : providers::store().all()) {
                if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
                if (!providers::supports(connection, providers::CAP_PLAY)) continue;
                eligible.push_back(connection);
        }
        if (eligible.empty()) {
                server_loaded_ = true;
                rebuild();
                return;
        }
        const int generation = ++server_gen_;
        server_loading_ = (int)eligible.size();
        auto seen = std::make_shared<std::vector<unified::Item>>();
        if (access_policy::stremio_allowed(rules)) {
                for (const MetaItem &m : stremio().discover().items) {
                        if (access_policy::rating_allowed(rules, access_policy::effective_certification(m.id, m.certification)))
                                seen->push_back(stremio_entry(m));
                }
        }
        for (const providers::Connection &connection : eligible) {
                jellyfin::fetch_latest(connection, "", 12,
                                [this, generation, connection, seen, rules](bool ok, std::vector<jellyfin::Item> &items,
                                                                 const std::string &error) {
                                        if (generation != server_gen_) return;
                                        if (ok) {
                                                for (const jellyfin::Item &item : items) {
                                                        if (item.is_episode()) continue;
                                                        if (!access_policy::rating_allowed(rules,
                                                                                access_policy::effective_certification(item.imdb_id, item.official_rating)))
                                                                continue;
                                                        if (!access_policy::library_id_allowed(rules, connection.id, item.library_id))
                                                                continue;
                                                        unified::Item entry = server_entry(connection, item);
                                                        bool duplicate = false;
                                                        for (const unified::Item &other : *seen) {
                                                                if (unified::same_title(other, entry)) {
                                                                        duplicate = true;
                                                                        break;
                                                                }
                                                        }
                                                        if (duplicate) continue;
                                                        seen->push_back(entry);
                                                        server_cards_.push_back(server_card(connection, item));
                                                }
                                        } else if (server_note_.empty()) {
                                                server_note_ = error;
                                        }
                                        if (--server_loading_ == 0) {
                                                server_loaded_ = true;
                                                rebuild();
                                        }
                                });
        }
}

void DiscoverScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (card_menu_.active()) {
		const int choice = card_menu_.update(dt, pressed);
		if (choice >= 0 && choice < (int)card_menu_items_.size()) {
			const ui::QuickMenu::Action action = card_menu_items_[choice].action;
			const std::string message = card_actions::run(action, card_menu_card_, fonts_, navigator_);
			if (!message.empty()) toast_.show(message);
			if (action == ui::QuickMenu::Action::RemoveProgress) rebuild();
		}
		return;
	}
	Stremio &s = stremio();
	const profile_controls::Settings &rules = profile_controls::current();
	if (access_policy::fingerprint(rules) != policy_signature_) {
		rebuild();
		// A restriction can land between rebuild and this frame; rebuilding is
		// the fail-closed answer, never showing the old tiles for another frame.
		if (access_policy::fingerprint(rules) != policy_signature_) return;
	}
	if (s.discover_rev != seen_discover_rev_ || s.library_rev != seen_library_rev_ ||
			s.notifications_rev != seen_notifications_rev_) {
		rebuild();
	}
	ensure_server_cards();
	if (menu_open_) {
		update_menu(pressed);
	} else {
		if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
		// Back from the grid focuses the rail; the catalog, filter and card
		// stay exactly where they were.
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
		if ((pressed & platform::BUTTON_ACCEPT) && zone_ == GRID && selected_ < (int)cards_.size()) {
			Card c = cards_[selected_];
			if (c.type == "all-sources") {
				open_all_sources();
				return;
			}
			if (c.type == "provider-entry") {
				tabs::open_provider(c.meta_id.substr(std::string("provider:").size()), fonts_, navigator_);
				return;
			}
			if (selected_ >= native_count_ && selected_ < stremio_start_) {
				Card c = cards_[selected_];
				if (!c.imdb_id.empty()) {
					c.meta_id = c.imdb_id;
					open_details(c, fonts_, navigator_);
				} else if (!c.sources.empty()) {
					const providers::Connection *connection = providers::store().find(c.sources[0].provider_id);
					if (!connection) {
						toast_.show("That service is no longer connected", true);
						return;
					}
					jellyfin::Item item;
					item.id = c.sources[0].item_id;
					item.name = c.title;
					item.type = c.type == "series" ? "Series" : "Movie";
					item.official_rating = c.age_rating;
					item.library_id = c.library_id;
					item.position_ticks = c.sources[0].resume_ticks;
					navigator_.push(std::unique_ptr<Screen>(new ProviderDetailsScreen(fonts_, navigator_, *connection, item, false)));
				}
				return;
			}
			const int catalog_index = selected_ - stremio_start_;
			if (catalog_index < 0 || catalog_index >= (int)s.discover().items.size()) return;
			// The details backdrop is landscape artwork, not the poster.
			c.images = s.discover().items[catalog_index].landscape_images();
			open_details(c, fonts_, navigator_);
		}
		if (pressed & platform::BUTTON_SQUARE) open_menu();
		// Provider-neutral browsing: one catalog across every permitted source,
		// paged on demand, beside the add-on catalogs rather than instead of them.
				if (pressed & platform::BUTTON_TRIANGLE) {
					if (zone_ == GRID && selected_ < (int)cards_.size() && cards_[selected_].type != "provider-entry" &&
							cards_[selected_].type != "all-sources") {
						card_menu_card_ = cards_[selected_];
						card_menu_items_ = card_actions::menu(card_menu_card_);
						card_menu_.open(card_menu_items_);
					} else {
						open_all_sources();
					}
				}
	}
	// Near the end of the grid: the next page. The service tiles at the front
	// are not catalog items and never move the cursor.
	const int catalog_selected = selected_ - stremio_start_;
	const int catalog_count = (int)cards_.size() - stremio_start_;
	if (catalog_selected >= 0 && catalog_count > 0 &&
			catalog_selected / columns() >= (catalog_count - 1) / columns() - 1)
		s.discover_load_more();

	for (int i = 0; i < (int)cards_.size(); i++) {
		cards_[i].focus = ui::approach(cards_[i].focus, (!menu_open_ && zone_ == GRID && i == selected_) ? 1.0f : 0.0f, dt);
	}
	if (zone_ == GRID) scroll_ = ui::follow(scroll_, (selected_ / columns()) * pitch(), cell_h(), tabs::content_bottom() - grid_top(), dt);
	menu_ += ((menu_open_ ? 1.0f : 0.0f) - menu_) * std::min(1.0f, (float)dt * 10.0f);
	// The lists scroll by whole rows (partly hidden rows aren't drawn).
	const float pitch = menu_row_h() + menu_row_gap();
	const float list_h = std::floor((tabs::content_bottom() - menu_pad() - list_top() + menu_row_gap()) / pitch) * pitch - menu_row_gap();
	for (Column &c : columns_) c.scroll = ui::follow(c.scroll, c.selected * pitch, menu_row_h(), list_h, dt);
	bar_.update(dt, !menu_open_ && zone_ == BAR);
}

// --- drawing --------------------------------------------------------------------------

void DiscoverScreen::draw_menu(Renderer &r) {
	const Discover &d = stremio().discover();
	const char *titles[COLUMNS] = { "Type", "Catalog", all_years(d.filter_options) ? "Year" : "Genre" };
	const bool has_filter = !column_items(FILTER).empty();
	float width = 2 * menu_pad() + column_w(TYPE) + menu_gap() + column_w(CATALOG);
	if (has_filter) width += menu_gap() + column_w(FILTER);
	const float x0 = margin_x() - menu_pad(), bottom = tabs::content_bottom();
	r.push(x0, menu_top(), 1.0f, menu_); // fades in and out as a whole
	r.rounded_rect(x0, menu_top(), width, bottom - menu_top(), theme::radius_box(), theme::BASE_200);
	float x = margin_x();
	const float R = theme::radius_field();
	for (int c = 0; c < (has_filter ? COLUMNS : FILTER); c++) {
		const std::vector<std::string> items = column_items(c);
		const float w = column_w(c);
		const bool focused = menu_column_ == c;
		r.text(fonts_.card_title, titles[c], x, list_top() - S(18), focused ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED);
		const Column &col = columns_[c];
		const int active = column_active(c);
		for (int i = 0; i < (int)items.size(); i++) {
			const float y = list_top() + i * (menu_row_h() + menu_row_gap()) - col.scroll;
			if (y < list_top() - S(2) || y + menu_row_h() > bottom - menu_pad() + S(2)) continue; // whole rows only
			const float sel = (focused && i == col.selected) ? 1.0f : 0.0f;
			ui::begin_focus(r, x, y, w, menu_row_h(), R, sel, 1.0f);
			r.rounded_rect(x, y, w, menu_row_h(), R, mix(theme::BASE_300, theme::PRIMARY, 0.35f * sel));
			if (i == active) ui::status(r, x + S(24), y + menu_row_h() / 2); // the one chosen
			const float tx = x + S(44);
			r.text(fonts_.body, fonts_.body.ellipsize(items[i], w - (tx - x) - S(14)), tx,
					y + menu_row_h() / 2 + fonts_.body.size() * 0.36f, theme::BASE_CONTENT);
			r.pop();
		}
		x += w + menu_gap();
	}
	r.pop();
}

void DiscoverScreen::draw(Renderer &r) {
	const Discover &d = stremio().discover();
	// The focused card last, so it overlaps its neighbours.
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
			const float x = margin_x() + (i % columns()) * (card_w() + gap());
			const float y = grid_top() + (i / columns()) * pitch() - scroll_;
			if (y > tabs::content_bottom() || y + cell_h() < 0) continue; // off screen: don't load its art
			draw_poster(r, fonts_, cards_[i], x, y, card_w(), card_h());
		}
	}
	if (!cards_.empty() && d.loading) { // the next page
		const float y = grid_top() + ((cards_.size() + columns() - 1) / columns()) * pitch() - scroll_ + S(30);
		if (y < tabs::content_bottom()) r.text(fonts_.body, "Loading more\xE2\x80\xA6", margin_x(), y, theme::BASE_CONTENT_MUTED);
	}

	// Header band (covers cards scrolled under it): the title, what's shown
	// and the filters' button.
	r.rect(0, 0, W, grid_top() - S(24), theme::BASE_100);
	const float title_w = r.text(fonts_.page_header, "Discover", margin_x(), title_baseline(), theme::BASE_CONTENT);
	std::string shown;
	if (!d.type.empty()) shown = type_label(d.type);
	if (d.catalog < (int)d.catalogs.size()) shown += " \xC2\xB7 " + d.catalogs[d.catalog];
	if (!d.filter.empty()) shown += " \xC2\xB7 " + d.filter;
	const std::vector<ui::Hint> hints = { { "\xE2\x96\xA1", "Filters" }, { "\xE2\x96\xB3", "All sources" } };
	const float hints_w = ui::hints_width(fonts_.small, hints);
	const float shown_x = margin_x() + title_w + S(32);
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(shown, W - margin_x() - hints_w - S(32) - shown_x), shown_x,
			title_baseline(), theme::BASE_CONTENT_MUTED);
	ui::hints(r, fonts_.small, hints, W - margin_x() - hints_w, title_baseline() - S(4));
	if (!status_.empty()) {
		// Below the opaque band and above the first poster row: the grid now has
		// provider-neutral tiles even when Stremio is blocked, so a status line
		// inside the grid would sit on top of the first card.
		r.text(fonts_.small, fonts_.small.ellipsize(status_, view_w()), margin_x(), grid_top() - S(2),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}

	if (menu_ > 0.01f) draw_menu(r);
	card_menu_.draw(r, fonts_);
	toast_.draw(r, fonts_.body, W / 2, 1080 - S(96));
	bar_.draw(r, fonts_);
}
