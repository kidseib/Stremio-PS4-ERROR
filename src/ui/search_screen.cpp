#include "search_screen.h"

#include "../core/media_resolver.h"
#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/unified.h"
#include "../core/stremio.h"
#include "../net/artwork.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../providers/provider_client.h"
#include "../providers/connection_store.h"
#include "../providers/provider.h"
#include "components.h"
#include "keyboard_screen.h"
#include "text_platform.h"
#include "nav_policy.h"
#include "provider_play.h"
#include "source_picker.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

using theme::S;

const float W = 1920;
float margin_x() { return tabs::content_left(); }
float content_top() { return S(118); }
float query_h() { return S(72); }
float filter_y() { return content_top() + query_h() + S(12); }
float filter_h() { return S(40); }
float hints_y() { return filter_y() + filter_h() + S(18); }
float results_top() { return hints_y() + S(74); }
float view_w() { return tabs::content_right() - margin_x(); }
CardRowLayout layout() { return { S(330), S(186), S(22), S(56), S(290), S(100) }; }
const float SEARCH_DELAY = 0.6f;
const int SERVICE_RESULTS = 60;
#if !defined(STREMIO_PS4)
const int MOUSE_FIELD = 1;
const int MOUSE_CHIP_BASE = 10;   // + filter index
const int MOUSE_CARD_BASE = 10000; // + row * 1000 + card
#endif

Card card_for(const providers::Connection &connection, const jellyfin::Item &item) {
	Card card;
	card.title = item.name;
	card.subtitle = item.is_series() ? "Series" : std::to_string(item.year > 0 ? item.year : 0);
	if (item.is_series()) card.subtitle = item.year > 0 ? std::to_string(item.year) : "Series";
	card.type = item.is_series() ? "series" : "movie";
	card.meta_id = item.id;
	card.imdb_id = item.imdb_id;
	card.age_rating = item.official_rating;
	card.library_id = item.library_id;
	std::vector<std::string> posters;
	if (!item.image_tag.empty()) {
		// The server returns the original at any maxWidth up to it, so ask for
		// the large size first and the card size second.
		posters.push_back(provider_client::artwork_url(connection, item.id, item.image_tag, 960, false, connection.id));
		posters.push_back(provider_client::artwork_url(connection, item.id, item.image_tag, 480, false, connection.id));
		card.image_headers = provider_client::auth_headers(connection);
	}
	card.images = artwork::chain(item.imdb_id.empty() ? item.id : item.imdb_id, card.type, item.name, posters);
	CardSource source;
	source.provider_id = connection.id;
	source.item_id = item.id;
	source.label = connection.label;
	source.type = item.is_series() ? "series" : "movie";
	source.meta_id = item.id;
	card.sources.push_back(std::move(source));
	return card;
}

} // namespace

SearchScreen::SearchScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	field_.set_measure([this](const std::string &text) { return fonts_.card_title.measure(text); });
	// Come back to the last search (e.g. after opening a result).
	field_.set_text(stremio().search_query());
	refresh_filters();
	rebuild_rows();
}

#if !defined(STREMIO_PS4)
void SearchScreen::mouse_hover(int target) {
	if (menu_.is_open()) {
		menu_hover_ = ui::TextMenu::owns(target) ? (int)ui::TextMenu::action_of(target) : -1;
		if (target >= 0 && !ui::TextMenu::owns(target) && target != MOUSE_FIELD) menu_.close();
	}
	if (dragging_text_) return; // keep selecting while the pointer leaves the field
	if (target >= tabs::TabBar::MOUSE_BASE) {
		area_ = BAR;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return;
	}
	if (target == MOUSE_FIELD) {
		area_ = FIELD;
		return;
	}
	if (target >= MOUSE_CARD_BASE) {
		const int r = (target - MOUSE_CARD_BASE) / 1000;
		const int card = (target - MOUSE_CARD_BASE) % 1000;
		if (r >= 0 && r < (int)rows_.size() && card >= 0 && card < (int)rows_[r].cards.size()) {
			area_ = RESULTS;
			row_ = r;
			rows_[r].selected = card;
		}
	}
}

bool SearchScreen::mouse_click(int target) {
	if (ui::TextMenu::owns(target)) {
		apply_menu(ui::TextMenu::action_of(target));
		return false;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		area_ = BAR;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return true; // Select opens the rail row
	}
	if (target == MOUSE_FIELD) {
		area_ = FIELD; // focus for typing; do not open the on-screen keyboard
		return false;
	}
	if (target >= MOUSE_CHIP_BASE && target < MOUSE_CARD_BASE) {
		filter_ = target - MOUSE_CHIP_BASE;
		if (filter_ < 0) filter_ = 0;
		run_search();
		search_delay_ = -1;
		area_ = FIELD;
		return false;
	}
	if (target >= MOUSE_CARD_BASE) {
		mouse_hover(target);
		return area_ == RESULTS; // Select opens the card
	}
	return false;
}

void SearchScreen::mouse_down(int target, float x, float y) {
	(void)y;
	if (!ui::TextMenu::owns(target)) menu_.close();
	if (target != MOUSE_FIELD) return;
	area_ = FIELD;
	dragging_text_ = true;
	const size_t at = field_.caret_at(x - (margin_x() + S(20)) + field_scroll_);
	if (ui::mouse_clicks() >= 2) field_.select_word(at); // double-click: one word
	else if (ui::mouse_shift()) field_.move_to(at, true); // Shift+click: extend
	else field_.move_to(at, false);                       // place the caret
	cursor_time_ = 0;
}

void SearchScreen::mouse_drag(int target, float x, float y) {
	(void)target;
	(void)y;
	if (!dragging_text_) return;
	field_.move_to(field_.caret_at(x - (margin_x() + S(20)) + field_scroll_), true);
	cursor_time_ = 0;
}

void SearchScreen::mouse_right_click(int target, float x, float y) {
	if (target != MOUSE_FIELD) {
		menu_.close();
		return;
	}
	area_ = FIELD;
	menu_hover_ = -1;
	menu_.open(x, y, field_.has_selection(), false, ui::clipboard_has_text());
}

void SearchScreen::apply_menu(ui::TextMenu::Action action) {
	menu_.close();
	ui::TextResult result;
	switch (action) {
		case ui::TextMenu::ACT_CUT: result = field_.handle(ui::TextKey::Cut, false); break;
		case ui::TextMenu::ACT_COPY: result = field_.handle(ui::TextKey::Copy, false); break;
		case ui::TextMenu::ACT_PASTE: {
			std::string clip;
			platform::read_text(clip);
			result = field_.handle(ui::TextKey::Paste, false, clip);
			break;
		}
		case ui::TextMenu::ACT_SELECT_ALL: field_.select_all(); break;
		default: return;
	}
	if (result.copied) platform::copy_text(result.clipboard);
	if (result.changed) {
		search_delay_ = SEARCH_DELAY;
		cursor_time_ = 0;
	}
}

void SearchScreen::mouse_up(int, float, float) { dragging_text_ = false; }

void SearchScreen::mouse_wheel(float delta) {
	if (rows_.empty() || delta == 0) return;
	float total = 0;
	for (const CardRow &row : rows_) total += row_height(row, layout());
	const float view = std::max(1.0f, tabs::content_bottom() - results_top());
	const float max_extra = std::max(0.0f, total - view - content_scroll_);
	wheel_scroll_ = std::clamp(wheel_scroll_ - delta * S(90), 0.0f, max_extra);
}
#endif

void SearchScreen::refresh_filters() {
	const profile_controls::Settings &rules = profile_controls::current();
	std::vector<Service> next;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled) continue;
		if (!rules.can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_SEARCH)) continue;
		next.push_back({ connection.id, connection.label.empty() ? "Server" : connection.label });
	}
	std::string signature;
	for (const Service &service : next) signature += service.id + ";";
	if (signature != filter_signature_ || (filter_ == 1 && !stremio_offered())) {
		filter_signature_ = signature;
		services_ = std::move(next);
		if (filter_ >= service_base() && filter_ - service_base() >= (int)services_.size()) filter_ = 0;
		if (filter_ == 1 && !stremio_offered()) filter_ = 0;
	}
}

bool SearchScreen::stremio_offered() const {
	// HIDDEN removes the rail shortcut, not the source: a hidden Stremio is
	// still searched when the profile permits its content.
	return access_policy::stremio_allowed(profile_controls::current());
}

bool SearchScreen::service_allowed(const std::string &id) const {
	if (!profile_controls::current().can_open_service(id)) return false;
	const providers::Connection *connection = providers::store().find(id);
	return connection && connection->enabled;
}

void SearchScreen::cycle_filter(int step) {
	const int count = (stremio_offered() ? 2 : 1) + (int)services_.size();
	if (count <= 1) return;
	filter_ = (filter_ + step + count) % count;
	run_search();
}

void SearchScreen::open_editor() {
	std::weak_ptr<int> alive = alive_;
	navigator_.push(std::make_unique<TextEntryScreen>(fonts_, navigator_, "Search",
			std::string("Type a title, or part of one. ") + ui::prompt_name(ui::Prompt::Square) +
					" on this screen switches source.", field_.text(), false,
			[this, alive](bool accepted, const std::string &text) {
				if (!accepted || alive.expired()) return; // Cancel keeps the previous query
				field_.set_text(text);
				field_scroll_ = 0;
				search_delay_ = 0.01f; // search as soon as the keyboard closes
			}, true));
}

void SearchScreen::run_search() {
	refresh_filters();
	const std::string query = field_.text();
	searched_query_ = query;
	const int gen = ++service_gen_;
	service_rows_.clear();
	service_loading_ = 0;
	service_next_.clear();
	service_more_.clear();
	service_more_loading_.clear();
	// Stremio is asked when it is part of the selected sources. Its own search
	// covers the catalogs of the signed-in account.
	const bool want_stremio = stremio_offered() && filter_ <= 1;
	if (want_stremio) {
		if (query != stremio().search_query()) stremio().search(query);
	} else {
		stremio().search(std::string()); // clear rows this filter must not show
	}
	if (query.empty()) {
		rebuild_rows();
		return;
	}
	std::vector<Service> asked;
	if (filter_ == 0) {
		asked.assign(services_.begin(), services_.end());
	} else if (filter_ >= service_base()) {
		const int index = filter_ - service_base();
		if (index >= 0 && index < (int)services_.size()) asked.push_back(services_[index]);
	}
	// Every permitted server is searched, not the first six. Three requests are
	// in flight at a time and the next is queued as one finishes, so adding a
	// server widens the search without turning one query into a fan-out.
	struct Queue {
		std::vector<Service> pending;
		std::size_t next = 0;
		int active = 0;
	};
	auto queue = std::make_shared<Queue>();
	queue->pending = asked;
	std::weak_ptr<int> alive = alive_;
	auto pump = std::make_shared<std::function<void()>>();
	std::weak_ptr<std::function<void()>> weak_pump = pump;
	*pump = [this, alive, gen, queue, weak_pump, query]() {
		if (alive.expired() || gen != service_gen_) return;
		auto again = weak_pump.lock();
		if (!again) return;
		while (queue->active < 3 && queue->next < queue->pending.size()) {
			const Service service = queue->pending[queue->next++];
			const providers::Connection *connection = providers::store().find(service.id);
			if (!connection || !service_allowed(service.id)) continue;
			const providers::Connection copy = *connection;
			queue->active++;
			service_loading_++;
			provider_client::search(copy, query, SERVICE_RESULTS,
					[this, alive, gen, copy, queue, again](bool ok, std::vector<jellyfin::Item> &items,
							const std::string &error) {
						queue->active = std::max(0, queue->active - 1);
						if (alive.expired() || gen != service_gen_) return; // stale answer
						service_loading_ = std::max(0, service_loading_ - 1);
						CardRow row;
						row.key = "service:" + copy.id;
						row.title = copy.label;
						row.revision = gen;
												if (!ok) {
							row.status = error.empty() ? "This server did not answer" : error;
							row.status_is_error = true;
						} else {
										for (const jellyfin::Item &item : items) {
						const profile_controls::Settings &rules = profile_controls::current();
						if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
						if (!access_policy::library_id_allowed(rules, copy.id, item.library_id)) continue;
						row.cards.push_back(card_for(copy, item));
					}
							service_next_[copy.id] = (int)items.size();
							service_more_[copy.id] = (int)items.size() >= SERVICE_RESULTS;
							if (service_more_[copy.id]) {
								Card more;
								more.title = "Load more";
								more.subtitle = copy.label;
								more.type = "load-more";
								more.meta_id = "search-more:" + copy.id;
								more.badge = "Next " + std::to_string(SERVICE_RESULTS);
								row.cards.push_back(std::move(more));
							}
							if (row.cards.empty()) row.status = "No matches on this server.";
						}
						bool replaced = false;
						for (CardRow &existing : service_rows_) {
							if (existing.key == row.key) {
								existing = std::move(row);
								replaced = true;
								break;
							}
						}
						if (!replaced) service_rows_.push_back(std::move(row));
						rebuild_rows();
						(*again)(); // keep the next queued server moving
					});
		}
	};
	(*pump)();
	rebuild_rows();
}

void SearchScreen::load_more(const std::string &service_id) {
	const auto cursor = service_next_.find(service_id);
	if (cursor == service_next_.end() || !service_more_[service_id] || service_more_loading_[service_id]) return;
	const providers::Connection *connection = providers::store().find(service_id);
	if (!connection || !service_allowed(service_id)) return;
	const providers::Connection copy = *connection;
	const int gen = service_gen_;
	const int start = cursor->second;
	service_more_loading_[service_id] = true;
	// Show the request on the card itself instead of leaving a dead row.
	for (CardRow &row : service_rows_) {
		if (row.key != "service:" + service_id) continue;
		for (Card &card : row.cards) {
			if (card.type == "load-more") card.subtitle = "Loading\xE2\x80\xA6";
		}
	}
	rebuild_rows();
	std::weak_ptr<int> alive = alive_;
	provider_client::search_page(copy, field_.text(), start, SERVICE_RESULTS,
			[this, alive, gen, service_id, start, copy](bool ok, std::vector<jellyfin::Item> &items,
					const std::string &error) {
				if (alive.expired() || gen != service_gen_) return;
				service_more_loading_[service_id] = false;
				if (!service_allowed(service_id)) return; // profile/service changed while in flight
				CardRow *row = nullptr;
				for (CardRow &candidate : service_rows_) {
					if (candidate.key == "service:" + service_id) {
						row = &candidate;
						break;
					}
				}
				if (!row) return;
				row->cards.erase(std::remove_if(row->cards.begin(), row->cards.end(),
								[](const Card &card) { return card.type == "load-more"; }),
						row->cards.end());
				std::set<std::string> seen;
				for (const Card &card : row->cards) seen.insert(card.meta_id);
				if (ok) {
					for (const jellyfin::Item &item : items) {
						const profile_controls::Settings &rules = profile_controls::current();
						if (!access_policy::rating_allowed(rules, item.official_rating)) continue;
						if (!access_policy::library_id_allowed(rules, copy.id, item.library_id)) continue;
						if (!seen.insert(item.id).second) continue;
						row->cards.push_back(card_for(copy, item));
					}
					service_next_[service_id] = start + (int)items.size();
					service_more_[service_id] = (int)items.size() >= SERVICE_RESULTS;
					if (service_more_[service_id]) {
						Card more;
						more.title = "Load more";
						more.subtitle = copy.label;
						more.type = "load-more";
						more.meta_id = "search-more:" + service_id;
						more.badge = "Next " + std::to_string(SERVICE_RESULTS);
						row->cards.push_back(std::move(more));
					}
					if (row->cards.empty()) row->status = "No matches on this server.";
				} else {
					// Keep the cursor: the next press retries the same page rather
					// than skipping matches the server never delivered.
					Card retry;
					retry.title = "Try again";
					retry.subtitle = copy.label;
					retry.type = "load-more";
					retry.meta_id = "search-more:" + service_id;
					retry.badge = "Try again";
					row->cards.push_back(std::move(retry));
					if (!error.empty()) toast_.show(error, true);
				}
				rebuild_rows();
			});
}

void SearchScreen::rebuild_rows() {
	Stremio &s = stremio();
	policy_signature_ = access_policy::fingerprint(profile_controls::current());
	seen_search_rev_ = s.search_rev;
	std::vector<CardRow> rows;
	if (filter_ <= 1 && stremio_offered()) {
		for (const BoardRow &b : s.search_results()) {
			CardRow row;
			if (CardRow::from_board(b, "Searching\xE2\x80\xA6", "Couldn't search this catalog: ", row)) rows.push_back(row);
		}
	}
	if (filter_ != 1) {
		const profile_controls::Settings &rules = profile_controls::current();
		for (const CardRow &row : service_rows_) {
			const std::string id = row.key.rfind("service:", 0) == 0 ? row.key.substr(8) : std::string();
			if (id.empty() || !service_allowed(id)) continue; // a cached row cannot outlive permission
			if (filter_ >= service_base() && row.key != "service:" + services_[filter_ - service_base()].id) continue;
			// Remove a blocked library before the merge sees any of its fields.
			CardRow usable = row;
			usable.cards.erase(std::remove_if(usable.cards.begin(), usable.cards.end(),
									[&rules, &id](const Card &card) {
										if (card.type == "load-more") return false;
										return !access_policy::library_id_allowed(rules, id, card.library_id);
									}),
					usable.cards.end());
			if (usable.cards.empty()) continue;
			rows.push_back(std::move(usable));
		}
	}
	// Unified search (filter "All sources"): one row of confidently matched
	// titles that both Stremio and a server returned, keeping every source.
	if (filter_ == 0 && !rows.empty()) {
		const profile_controls::Settings &rules = profile_controls::current();
		std::vector<unified::Item> items;
		std::vector<const Card *> by_item;
		for (const CardRow &row : rows) {
			if (row.key.rfind("service:", 0) != 0) {
				for (const Card &card : row.cards) {
					if (card.type == "load-more") continue;
					if (!access_policy::rating_allowed(rules, access_policy::effective_certification(card.meta_id, card.age_rating))) continue;
					unified::Item entry;
					entry.kind = unified::Kind::STREMIO;
					entry.item_id = card.meta_id;
					entry.meta_id = card.meta_id;
					entry.title = card.title;
					entry.type = card.type;
					entry.year = media_resolver::year_from_text(card.release_info.empty() ? card.subtitle : card.release_info);
					if (card.imdb_id.rfind("tt", 0) == 0) entry.imdb_id = card.imdb_id;
					else if (card.meta_id.rfind("tt", 0) == 0) entry.imdb_id = card.meta_id;
					items.push_back(entry);
					by_item.push_back(&card);
				}
			} else if (!row.cards.empty()) {
				// A server row holds every match from that server; each card is one
				// candidate for a merged "Best matches" card. The paging control is
				// not a title and never enters the merge.
				for (const Card &card : row.cards) {
					if (card.type == "load-more") continue;
					if (!access_policy::rating_allowed(rules, access_policy::effective_certification(card.meta_id, card.age_rating))) continue;
					unified::Item entry;
					entry.kind = unified::Kind::CONNECTION;
					entry.connection_id = card.sources.empty() ? "" : card.sources[0].provider_id;
					entry.connection_label = row.title;
					entry.item_id = card.meta_id;
					entry.title = card.title;
					entry.type = card.type;
					entry.imdb_id = card.imdb_id;
					entry.year = media_resolver::year_from_text(card.release_info.empty() ? card.subtitle : card.release_info);
					items.push_back(entry);
					by_item.push_back(&card);
				}
			}
		}
		std::vector<Card> merged;
		// Unique results too, not only the overlapping ones: a title only one
		// source has is still a search result. Matched titles keep every source
		// and sort first because the grouping is stable and the merged row is
		// built from all groups.
		for (const unified::Group &group : unified::group(items, items.size())) {
			Card card;
			card.title = group.primary.title;
			card.type = group.primary.type;
			card.meta_id = group.primary.item_id;
			card.imdb_id = group.primary.imdb_id;
			card.badge = std::to_string(group.sources.size()) + " sources";
			for (size_t i = 0; i < items.size() && i < by_item.size(); i++) {
				bool member = false;
				for (const unified::Item &candidate : group.sources) {
					member = member || (candidate.item_id == items[i].item_id &&
							candidate.connection_id == items[i].connection_id);
				}
				if (!member) continue;
				const Card &source_card = *by_item[i];
				if (card.images.empty()) card.images = source_card.images;
				if (card.image_headers.empty()) card.image_headers = source_card.image_headers;
				if (card.age_rating.empty() && !source_card.age_rating.empty()) card.age_rating = source_card.age_rating;
				if (source_card.sources.empty()) {
					CardSource stremio;
					stremio.meta_id = source_card.meta_id;
					stremio.item_id = source_card.meta_id;
					stremio.type = source_card.type;
					stremio.label = "Stremio";
					card.sources.push_back(std::move(stremio));
				} else {
					for (const CardSource &source : source_card.sources) card.sources.push_back(source);
				}
			}
			if (!card.sources.empty()) merged.push_back(std::move(card));
		}
		if (!merged.empty()) {
			CardRow row;
			row.key = "unified-search";
			row.title = "All matches";
			row.cards = std::move(merged);
			rows.insert(rows.begin(), std::move(row));
		}
	}
	// Age and library policy apply to every row this screen built, not only to
	// Home. A cached service row keeps its cards but loses the ones the current
	// profile may not see.
	for (CardRow &row : rows) {
		const profile_controls::Settings &rules = profile_controls::current();
		const std::string service_id = row.key.rfind("service:", 0) == 0 ? row.key.substr(8) : std::string();
		row.cards.erase(std::remove_if(row.cards.begin(), row.cards.end(),
								[&rules, &service_id](const Card &card) {
									if (card.type == "load-more") return false; // paging control, not a title
									if (!access_policy::rating_allowed(rules, access_policy::effective_certification(card.meta_id, card.age_rating))) return true;
									if (!service_id.empty() &&
											!access_policy::library_id_allowed(rules, service_id, card.library_id))
										return true;
									return false;
								}),
				row.cards.end());
	}
	carry_over(rows, rows_);
	rows_.swap(rows);
	const int first = next_row_with_cards(rows_, -1, 1);
	if (area_ == RESULTS && (row_ >= (int)rows_.size() || rows_[row_].cards.empty())) row_ = std::max(0, first);
	if (area_ == RESULTS && first < 0) area_ = FIELD;
}

void SearchScreen::move_results(int dx, int dy) {
	wheel_scroll_ = 0; // a pad or key move puts the focus ring back in charge
	if (rows_.empty()) {
		area_ = FIELD;
		return;
	}
	CardRow &row = rows_[row_];
	if (dx != 0) {
		if (dx < 0 && row.selected == 0) {
			area_ = FIELD;
			return;
		}
		row.selected = std::clamp(row.selected + dx, 0, (int)row.cards.size() - 1);
		return;
	}
	const int target = next_row_with_cards(rows_, row_, dy);
	if (target >= 0) {
		row_ = target;
	} else if (dy < 0) {
		area_ = FIELD;
	} else {
		area_ = BAR;
	}
}

void SearchScreen::update(double dt, uint32_t pressed) {
#if defined(_WIN32)
	// Real typing: the field owns the physical keyboard while it has focus.
	// Typed characters, Ctrl+V, Select all, Home/End and word motion all land
	// here, and a copied selection goes to the real Windows clipboard.
	if (area_ == FIELD && ui::pump_text_input(field_)) {
		search_delay_ = SEARCH_DELAY;
		cursor_time_ = 0;
	}
#endif
#if !defined(STREMIO_PS4)
	// While the right-click menu is open it owns the keys: arrows pick a row,
	// Enter applies it and Escape closes it, as a Windows menu does.
	if (menu_.is_open()) {
		if (pressed & platform::BUTTON_BACK) {
			menu_.close();
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			menu_.move(-1);
			return;
		}
		if (pressed & platform::BUTTON_DOWN) {
			menu_.move(1);
			return;
		}
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_OPTIONS)) {
			apply_menu(menu_.action());
			return;
		}
	}
#endif
	const std::string filters_before = filter_signature_;
	refresh_filters();
	if (filter_signature_ != filters_before) rebuild_rows();
	const std::string policy = access_policy::fingerprint(profile_controls::current());
	if (policy != policy_signature_) rebuild_rows();
	if (stremio().search_rev != seen_search_rev_) rebuild_rows();
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	// Tab moves the focus to the next group of controls, as on a PC: field, then
	// results, then the rail. Shift+Tab goes back.
	if (pressed & (platform::BUTTON_TAB | platform::BUTTON_SHIFT_TAB)) {
		const int index = area_ == FIELD ? 0 : area_ == RESULTS ? 1 : 2;
		const int next = (index + ((pressed & platform::BUTTON_SHIFT_TAB) ? 2 : 1)) % 3;
		if (next == 0) {
			area_ = FIELD;
		} else if (next == 1) {
			const int first = next_row_with_cards(rows_, -1, 1);
			if (first >= 0) {
				area_ = RESULTS;
				if (row_ >= (int)rows_.size() || rows_[row_].cards.empty()) row_ = first;
			}
		} else {
			area_ = BAR;
		}
		return;
	}

	// Square cycles which sources a search covers, matching the chips.
	if (pressed & platform::BUTTON_SQUARE) {
		cycle_filter(1);
		search_delay_ = -1;
		return;
	}

	if (area_ == BAR) {
		pressed &= ~platform::BUTTON_BACK; // on the rail: Back stays inert
		if (pressed & platform::BUTTON_RIGHT) {
			const int first = next_row_with_cards(rows_, -1, 1);
			area_ = first >= 0 ? RESULTS : FIELD;
			if (first >= 0 && (row_ >= (int)rows_.size() || rows_[row_].cards.empty())) row_ = first;
			return;
		}
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
	} else if (area_ == FIELD) {
#if defined(_WIN32)
		// A pad Cross still opens the on-screen keyboard for TV use. The
		// physical Enter key arrives as Options in text mode and submits.
		if (pressed & platform::BUTTON_ACCEPT) {
			open_editor();
			return;
		}
		if (pressed & platform::BUTTON_OPTIONS) {
			if (!field_.empty()) run_search();
			return;
		}
#else
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_OPTIONS)) {
			open_editor();
			return;
		}
#endif
		if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
			cycle_filter((pressed & platform::BUTTON_LEFT) ? -1 : 1);
			return;
		}
		if (pressed & (platform::BUTTON_DOWN)) {
			const int first = next_row_with_cards(rows_, -1, 1);
			if (first >= 0) {
				area_ = RESULTS;
				if (row_ >= (int)rows_.size() || rows_[row_].cards.empty()) row_ = first;
			} else {
				area_ = BAR;
			}
		}
		// Back on an untouched field focuses the rail, as in 1.5.0; it never
		// opens the keyboard by itself.
		if (pressed & platform::BUTTON_BACK) {
			if (nav::focuses_rail({ false })) area_ = BAR;
		}
	} else {
		if (pressed & platform::BUTTON_LEFT) move_results(-1, 0);
		if (pressed & platform::BUTTON_RIGHT) move_results(1, 0);
		if (pressed & platform::BUTTON_UP) move_results(0, -1);
		if (pressed & platform::BUTTON_DOWN) move_results(0, 1);
		if (pressed & platform::BUTTON_BACK) area_ = BAR;
		if ((pressed & platform::BUTTON_ACCEPT) && area_ == RESULTS) {
			if (row_ < (int)rows_.size() && !rows_[row_].cards.empty()) {
				const Card card = rows_[row_].cards[rows_[row_].selected];
				if (card.type == "load-more") {
					load_more(card.meta_id.substr(std::string("search-more:").size()));
					return;
				}
				if (card.sources.size() > 1) {
					navigator_.push(std::make_unique<SourcePickerScreen>(fonts_, navigator_, card.title, card, card.sources));
				} else if (!card.sources.empty()) {
					Card copy = card;
					const CardSource source = card.sources[0];
					if (!service_allowed(source.provider_id)) {
						toast_.show("That service is not allowed for this profile", true);
					} else {
						provider_play::open(fonts_, navigator_, copy, source,
								[this](const std::string &error) { toast_.show(error, true); }, alive_);
					}
				} else {
					open_details(card, fonts_, navigator_);
				}
			}
		}
	}

	if (search_delay_ > 0) {
		search_delay_ -= (float)dt;
		if (search_delay_ <= 0) {
			run_search();
			search_delay_ = -1;
		}
	}
	cursor_time_ += (float)dt;
	toast_.update((float)dt);

	for (int r = 0; r < (int)rows_.size(); r++) update_row(rows_[r], area_ == RESULTS && r == row_, layout(), view_w(), dt);
	float top = 0, total = 0;
	for (int i = 0; i < (int)rows_.size(); i++) {
		if (i < row_) top += row_height(rows_[i], layout());
		total += row_height(rows_[i], layout());
	}
	const float view = tabs::content_bottom() - results_top();
	content_scroll_ = ui::follow(content_scroll_, top, layout().height, view, dt);
	wheel_scroll_ = std::clamp(wheel_scroll_, 0.0f, std::max(0.0f, total - view - content_scroll_));
	bar_.update(dt, area_ == BAR);
}

void SearchScreen::draw_empty(Renderer &r, bool searching) {
	const float w = std::min(view_w(), S(820));
	const float h = S(210);
	const float x = margin_x() + (view_w() - w) / 2;
	const float y = results_top() + std::max(0.0f, (tabs::content_bottom() - results_top() - h) / 2) - S(30);
	std::string title, lead, hint;
	if (field_.empty()) {
		title = "Search everything you can watch";
		lead = "Press " + ui::prompt_name(ui::Prompt::Accept) +
				" on the field above to type with the on-screen keyboard.";
		hint = stremio_offered()
				? ui::prompt_name(ui::Prompt::Square) + " switches between Stremio, a server, or all sources."
				: ui::prompt_name(ui::Prompt::Square) + " switches between a service and all sources.";
	} else if (searching) {
		title = "Searching" + std::string(1 + (int)(cursor_time_ * 2.0f) % 3, '.');
		lead = "Asking the selected sources for \"" + field_.text() + "\".";
		hint = "Results appear row by row as each add-on and server answers.";
	} else {
		title = "No results";
		lead = "Nothing matched \"" + field_.text() + "\".";
		hint = "Check the spelling, or press " + ui::prompt_name(ui::Prompt::Square) +
				" to search a different source.";
	}
	r.rounded_rect(x, y, w, h, theme::radius_box(), theme::BASE_200.with_alpha(0.85f));
	r.text(fonts_.section, title, x + (w - fonts_.section.measure(title)) / 2, y + S(62), theme::BASE_CONTENT);
	const std::string lead_shown = fonts_.body.ellipsize(lead, w - S(48));
	r.text(fonts_.body, lead_shown, x + (w - fonts_.body.measure(lead_shown)) / 2, y + S(108), theme::BASE_CONTENT_MUTED);
	const std::string hint_shown = fonts_.small.ellipsize(hint, w - S(48));
	r.text(fonts_.small, hint_shown, x + (w - fonts_.small.measure(hint_shown)) / 2, y + S(152), theme::BASE_CONTENT_MUTED);
}

void SearchScreen::draw(Renderer &r) {
	const bool searching = search_delay_ > 0 || (filter_ <= 1 && field_.text() != stremio().search_query()) ||
			(service_loading_ > 0);
	if (rows_.empty()) draw_empty(r, searching);
	float y = results_top() - content_scroll_ - wheel_scroll_;
	for (int ri = 0; ri < (int)rows_.size(); ri++) {
		const CardRow &row = rows_[ri];
		const float h = row_height(row, layout());
		if (y < tabs::content_bottom() && y + h > results_top()) {
			draw_row(r, fonts_, row, layout(), margin_x(), y, view_w());
#if !defined(STREMIO_PS4)
			const float cards_y = y + layout().cards_offset;
			for (int i = 0; i < (int)row.cards.size(); i++) {
				const float cx = margin_x() + i * (layout().card_w + layout().gap) - row.scroll;
				if (cx > W + S(40) || cx + layout().card_w < margin_x() - S(40)) continue;
				ui::mouse_target(MOUSE_CARD_BASE + ri * 1000 + i, cx, cards_y, layout().card_w, layout().card_h);
			}
#endif
		}
		y += h;
	}

	const float edge = W - tabs::content_right();
	r.horizontal_fade(tabs::content_right(), results_top(), edge, tabs::content_bottom() - results_top(), theme::BASE_100, 0.0f, 1.0f);

	// Header band: the query field and the source filter, over scrolled results.
	r.rect(0, 0, W, results_top() - S(12), theme::BASE_100);
	r.text(fonts_.page_header, "Search", margin_x(), S(96), theme::BASE_CONTENT);

	// The query field: one shared widget, so its caret, selection, scrolling and
	// right-click menu are the same as every other field in the app.
	ui::TextFieldPaint paint;
	paint.focused = area_ == FIELD;
	paint.time = cursor_time_;
#if defined(_WIN32)
	paint.placeholder = "Type to search";
#else
	paint.placeholder = "Press " + ui::prompt_name(ui::Prompt::Accept) + " to type";
#endif
	ui::text_field(r, fonts_.card_title, field_, field_scroll_, margin_x(), content_top(), view_w(), query_h(), S(20), paint);
#if !defined(STREMIO_PS4)
	ui::mouse_target(MOUSE_FIELD, margin_x(), content_top(), view_w(), query_h());
#endif

	// Source chips. The selected one is clear; the rest are quiet.
	std::vector<std::string> labels{ "All sources" };
	if (stremio_offered()) labels.push_back("Stremio");
	for (const Service &service : services_) labels.push_back(service.label);
	float cx = margin_x();
	const float cy = filter_y();
	for (int i = 0; i < (int)labels.size(); i++) {
		const bool on = i == filter_;
		const float cw = fonts_.small.measure(labels[i]) + S(30);
		if (cx + cw > tabs::content_right()) break;
		r.rounded_rect(cx, cy, cw, filter_h(), filter_h() / 2,
				on ? theme::PRIMARY.with_alpha(0.22f) : theme::BASE_200.with_alpha(0.75f));
		r.text(fonts_.small, labels[i], cx + S(15), cy + S(26), on ? theme::PRIMARY : theme::BASE_CONTENT_MUTED);
#if !defined(STREMIO_PS4)
		ui::mouse_target(MOUSE_CHIP_BASE + i, cx, cy, cw, filter_h());
#endif
		cx += cw + S(10);
	}

	std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Type" }, { ui::Prompt::Square, "Source" } };
	if (next_row_with_cards(rows_, -1, 1) >= 0) hints.push_back({ ui::Prompt::Right, "Results" });
	hints.push_back({ ui::Prompt::Back, "Rail" });
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y());

	toast_.draw(r, fonts_.body, W / 2, 1080 - S(120));
	bar_.draw(r, fonts_);
#if !defined(STREMIO_PS4)
	menu_.draw(r, fonts_.body, menu_hover_);
#endif
}
