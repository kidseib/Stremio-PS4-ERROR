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

#define W (theme::canvas_w())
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
        // Server-local item ids are only unique inside one server. Two servers can
        // both call a film "7"; the provider id keeps focus and selection apart.
        const std::string base = c.meta_id.empty() ? c.title + "|" + c.release_info : c.meta_id;
        if (c.sources.empty() || c.sources.front().provider_id.empty()) return base;
        return base + "|" + c.sources.front().provider_id + "|" + c.sources.front().item_id;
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
        // A server-only title has no IMDb id. Keep the server item id so the
        // shared Details screen can resolve it like any other card.
        c.meta_id = !item.imdb_id.empty() ? item.imdb_id : item.id;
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
        const std::string wide = jellyfin::artwork_backdrop(connection.base_url, item, 1280, connection.id);
        if (!wide.empty()) {
                c.backdrop.push_back(wide);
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

// A server copy and a Stremio catalogue entry are one title on Discover. Keep
// the richer Stremio card but carry every server source into it, so the
// universal Details screen and Play Best see all of them.
void merge_card(Card &into, const Card &from) {
        for (const CardSource &source : from.sources) {
                bool duplicate = false;
                for (const CardSource &existing : into.sources) {
                        if (existing.provider_id == source.provider_id && existing.item_id == source.item_id) {
                                duplicate = true;
                                break;
                        }
                }
                if (!duplicate) into.sources.push_back(source);
        }
        if (into.images.empty() && !from.images.empty()) {
                into.images = from.images;
                into.image_headers = from.image_headers;
                into.poster = from.poster;
        }
        if (into.backdrop.empty() && !from.backdrop.empty()) {
                into.backdrop = from.backdrop;
                into.backdrop_headers = from.backdrop_headers;
        }
        if (into.overview.empty()) into.overview = from.overview;
        if (into.age_rating.empty()) into.age_rating = from.age_rating;
        if (into.progress <= 0) into.progress = from.progress;
        if (into.badge.empty() && into.sources.size() > 1)
                into.badge = std::to_string(into.sources.size()) + " sources";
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

	// Discover is the content itself, not a launcher: service shortcuts live in
	// the rail and Settings. The grid starts with the native titles, then the
	// Stremio catalogue, so there are no duplicate "All sources" or per-server
	// tiles above the artwork.
	// Several servers can offer the same film; one Discover card carries all of
	// their copies.
	std::vector<Card> native;
	for (const Card &source : server_cards_) {
		bool merged = false;
		for (Card &existing : native) {
			if (unified::same_title(card_entry(existing), card_entry(source))) {
				merge_card(existing, source);
				merged = true;
				break;
			}
		}
		if (!merged) native.push_back(source);
	}
	std::vector<Card> catalogue;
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
			catalogue.push_back(std::move(c));
		}
	}
	// The catalogue entry is the primary card: it has the Stremio metadata and
	// order. A server copy of the same title joins its source list instead of
	// appearing twice.
	std::vector<bool> consumed(native.size(), false);
	for (Card &c : catalogue) {
		for (size_t i = 0; i < native.size(); i++) {
			if (consumed[i]) continue;
			if (unified::same_title(card_entry(c), card_entry(native[i]))) {
				merge_card(c, native[i]);
				consumed[i] = true;
				break;
			}
		}
	}
	for (size_t i = 0; i < native.size(); i++) {
		if (consumed[i]) continue;
		Card &c = native[i];
		auto f = focus.find(card_key(c));
		if (f != focus.end()) c.focus = f->second;
		cards_.push_back(std::move(c));
	}
	stremio_start_ = (int)cards_.size();
	for (Card &c : catalogue) {
		auto f = focus.find(card_key(c));
		if (f != focus.end()) c.focus = f->second;
		cards_.push_back(std::move(c));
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
	} else if (cards_.empty() && server_cards_.empty()) {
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
	if (pressed & platform::BUTTON_UP) col.selected = nav::list_move(count, col.selected, -1);
	if (pressed & platform::BUTTON_DOWN) col.selected = nav::list_move(count, col.selected, +1);
	if ((pressed & platform::BUTTON_LEFT) && menu_column_ > TYPE) menu_column_--;
	if ((pressed & platform::BUTTON_RIGHT) && menu_column_ + 1 < COLUMNS && !column_items(menu_column_ + 1).empty()) {
		menu_column_++;
	}
	if ((pressed & platform::BUTTON_ACCEPT) && nav::list_valid(count, col.selected) &&
			col.selected != column_active(menu_column_)) {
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
        std::vector<providers::Connection> eligible;
        for (const providers::Connection &connection : providers::store().all()) {
                if (!connection.enabled || !rules.can_open_service(connection.id)) continue;
                if (!providers::supports(connection, providers::CAP_PLAY)) continue;
                eligible.push_back(connection);
        }
        // A removed, disabled or relabelled server must not leave its old cards in
        // the grid until restart. The policy fingerprint alone does not change when
        // the connection store does.
        std::string signature = access_policy::fingerprint(rules);
        for (const providers::Connection &connection : eligible)
                signature += ";" + connection.id + ":" + connection.base_url + ":" + connection.user_id + ":" + connection.label;
        if (server_loaded_ && signature == server_signature_) return;
        server_signature_ = signature;
        server_cards_.clear();
        server_note_.clear();
        server_loaded_ = false;
        if (eligible.empty()) {
                server_loaded_ = true;
                rebuild();
                return;
        }
        const int generation = ++server_gen_;
        server_loading_ = (int)eligible.size();
        for (const providers::Connection &connection : eligible) {
                jellyfin::fetch_latest(connection, "", 12,
                                [this, generation, connection, rules](bool ok, std::vector<jellyfin::Item> &items,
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
			if (selected_ < stremio_start_) {
				Card c = cards_[selected_];
				if (!c.imdb_id.empty()) c.meta_id = c.imdb_id;
				// One Details screen for every entry point, including a server-only
				// title without an IMDb id.
				open_details(c, fonts_, navigator_);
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
					if (zone_ == GRID && selected_ < (int)cards_.size()) {
						card_menu_card_ = cards_[selected_];
						card_menu_items_ = card_actions::menu(card_menu_card_);
						card_menu_.open(card_menu_items_);
					} else {
						open_all_sources();
					}
				}
	}
	// Near the end of the grid: the next page.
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

namespace {
#if !defined(STREMIO_PS4)
const int DISCOVER_MOUSE_CARD_BASE = 1000;
const int DISCOVER_MOUSE_MENU_BASE = 10000; // + column * 1000 + row
#endif
} // namespace

// The filter menu is drawn by both builds; only its mouse targets are PC-only.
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
#if !defined(STREMIO_PS4)
			ui::mouse_target(DISCOVER_MOUSE_MENU_BASE + c * 1000 + i, x, y, w, menu_row_h());
#endif
		}
		x += w + menu_gap();
	}
	r.pop();
}

#if !defined(STREMIO_PS4)
void DiscoverScreen::mouse_hover(int target) {
	if (card_menu_.active()) {
		card_menu_.mouse_hover(target);
		return;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		menu_open_ = false;
		zone_ = BAR;
		user_moved_ = true;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return;
	}
	if (menu_open_ && target >= DISCOVER_MOUSE_MENU_BASE) {
		const int column = (target - DISCOVER_MOUSE_MENU_BASE) / 1000;
		const int row = (target - DISCOVER_MOUSE_MENU_BASE) % 1000;
		if (column >= 0 && column < COLUMNS && row >= 0 && row < (int)column_items(column).size()) {
			menu_column_ = column;
			columns_[column].selected = row;
		}
		return;
	}
	if (!menu_open_ && target >= DISCOVER_MOUSE_CARD_BASE) {
		const int i = target - DISCOVER_MOUSE_CARD_BASE;
		if (i >= 0 && i < (int)cards_.size()) {
			zone_ = GRID;
			selected_ = i;
			user_moved_ = true;
		}
	}
}

bool DiscoverScreen::mouse_click(int target) {
	if (card_menu_.active()) {
		card_menu_.mouse_click(target);
		return false;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		// Open the page now. Waiting for the main loop to replay the click as
		// Select only fired when this screen already counted the rail as focused.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, navigator_);
		return false;
	}
	if (menu_open_ && target >= DISCOVER_MOUSE_MENU_BASE) {
		mouse_hover(target);
		return true; // Select applies the drop-down choice
	}
	if (!menu_open_ && target >= DISCOVER_MOUSE_CARD_BASE) {
		mouse_hover(target);
		return zone_ == GRID; // Select opens the card
	}
	if (menu_open_ && target >= DISCOVER_MOUSE_CARD_BASE) {
		menu_open_ = false; // a click outside the drop-down dismisses it
		return false;
	}
	return false;
}

void DiscoverScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	const int step = delta > 0 ? -1 : 1;
	if (menu_open_) {
		const int count = (int)column_items(menu_column_).size();
		if (count > 0) columns_[menu_column_].selected = std::clamp(columns_[menu_column_].selected + step, 0, count - 1);
		return;
	}
	if (zone_ == GRID && !cards_.empty()) {
		const int cols = columns();
		selected_ = std::clamp(selected_ + step * cols, 0, (int)cards_.size() - 1);
	}
}
#endif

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
#if !defined(STREMIO_PS4)
			ui::mouse_target(DISCOVER_MOUSE_CARD_BASE + i, x, y, card_w(), card_h());
#endif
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
	const std::vector<ui::Hint> hints = { { "\xE2\x96\xA1", "Filters" }, { "\xE2\x96\xB3", "Actions" } };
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
	toast_.draw(r, fonts_.body, W / 2, theme::canvas_h() - S(96));
	bar_.draw(r, fonts_);
}
