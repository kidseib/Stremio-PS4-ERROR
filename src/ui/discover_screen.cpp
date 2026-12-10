#include "discover_screen.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../net/artwork.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../platform/platform.h"
#include "components.h"
#include "nav_policy.h"
#include "theme.h"
#include "view_all_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace {

using theme::S;
using namespace poster_grid;

const float W = 1920;
#if !defined(STREMIO_PS4)
const int DISCOVER_MOUSE_CARD_BASE = 1000;
const int DISCOVER_MOUSE_MENU_BASE = 10000; // + column * 1000 + row
#endif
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

} // namespace

DiscoverScreen::DiscoverScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	if (access_policy::stremio_allowed(profile_controls::current())) stremio().discover_open();
	rebuild();
}

#if !defined(STREMIO_PS4)
void DiscoverScreen::mouse_hover(int target) {
	if (target >= ui::MOUSE_HINTS + 300 && target < ui::MOUSE_HINTS + 302) {
		hint_hover_ = target - (ui::MOUSE_HINTS + 300);
		return;
	}
	hint_hover_ = -1;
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
	if (target >= ui::MOUSE_HINTS + 300 && target < ui::MOUSE_HINTS + 302) {
		static const uint32_t keys[2] = { platform::BUTTON_SQUARE, platform::BUTTON_TRIANGLE };
		hint_press_ |= keys[target - (ui::MOUSE_HINTS + 300)];
		return false;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		return true; // Select opens the rail row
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
	const std::string selected_id = selected_ < (int)cards_.size() ? cards_[selected_].meta_id : "";
	std::map<std::string, float> focus;
	for (const Card &c : cards_) focus[c.meta_id] = c.focus;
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
	if (stremio_on) {
		for (const MetaItem &m : d.items) {
			if (!access_policy::rating_allowed(rules, access_policy::effective_certification(m.id, m.certification))) continue;
			Card c = Card::from_meta(m);
			c.images = artwork::chain(m.id, m.type, m.name, m.poster_images(), m.landscape_images(), m.logo_images());
			artwork::remember(artwork::Item{ m.id, m.type, m.name, m.poster_images(), m.landscape_images(), m.logo_images() });
			if (const LibraryItem *item = s.library_item(m.id)) {
				if (item->is_in_continue_watching()) c.progress = item->progress();
				const int n = s.notification_count(item->id);
				if (n > 0) c.badge = std::to_string(n) + " new";
			}
			auto f = focus.find(c.meta_id);
			if (f != focus.end()) c.focus = f->second;
			cards_.push_back(std::move(c));
		}
	}
	selected_ = 0;
	for (size_t i = 0; i < cards_.size(); i++) {
		if (cards_[i].meta_id == selected_id) selected_ = (int)i;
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
	} else if (cards_.size() == (size_t)native_count_) {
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

void DiscoverScreen::update(double dt, uint32_t pressed) {
	pressed |= hint_press_;
	hint_press_ = 0;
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
		// Page Up / Page Down: three rows of the grid at once.
		if (pressed & (platform::BUTTON_PAGE_UP | platform::BUTTON_PAGE_DOWN)) {
			move(0, (pressed & platform::BUTTON_PAGE_DOWN) ? 3 : -3);
			user_moved_ = true;
		}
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
			const int catalog_index = selected_ - native_count_;
			if (catalog_index < 0 || catalog_index >= (int)s.discover().items.size()) return;
			// The details backdrop is landscape artwork, not the poster.
			c.images = s.discover().items[catalog_index].landscape_images();
			open_details(c, fonts_, navigator_);
		}
		if (pressed & platform::BUTTON_SQUARE) open_menu();
		// Provider-neutral browsing: one catalog across every permitted source,
		// paged on demand, beside the add-on catalogs rather than instead of them.
				if (pressed & platform::BUTTON_TRIANGLE) open_all_sources();
	}
	// Near the end of the grid: the next page. The service tiles at the front
	// are not catalog items and never move the cursor.
	const int catalog_selected = selected_ - native_count_;
	const int catalog_count = (int)cards_.size() - native_count_;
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
#if !defined(STREMIO_PS4)
			ui::mouse_target(DISCOVER_MOUSE_MENU_BASE + c * 1000 + i, x, y, w, menu_row_h());
#endif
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
	const std::vector<ui::Hint> hints = { { ui::Prompt::Square, "Filters" }, { ui::Prompt::Triangle, "All sources" } };
	const float hints_w = ui::hint_buttons_width(fonts_.small, hints);
	const float shown_x = margin_x() + title_w + S(32);
	r.text(fonts_.card_title, fonts_.card_title.ellipsize(shown, W - margin_x() - hints_w - S(32) - shown_x), shown_x,
			title_baseline(), theme::BASE_CONTENT_MUTED);
	ui::hint_buttons(r, fonts_.small, hints, W - margin_x() - hints_w, title_baseline() - S(4),
			ui::MOUSE_HINTS + 300, hint_hover_);
	if (!status_.empty()) {
		// Below the opaque band and above the first poster row: the grid now has
		// provider-neutral tiles even when Stremio is blocked, so a status line
		// inside the grid would sit on top of the first card.
		r.text(fonts_.small, fonts_.small.ellipsize(status_, view_w()), margin_x(), grid_top() - S(2),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}

	if (menu_ > 0.01f) draw_menu(r);
	bar_.draw(r, fonts_);
}
