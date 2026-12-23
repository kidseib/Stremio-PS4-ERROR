#include "search_screen.h"

#include "../core/media_resolver.h"
#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/unified.h"
#include "../core/stremio.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../providers/connection_store.h"
#include "../providers/provider.h"
#include "../providers/youtube.h"
#include "components.h"
#include "keyboard_screen.h"
#include "nav_policy.h"
#include "theme.h"
#if !defined(STREMIO_PS4)
#include "text_input.h"
#endif

#include <algorithm>
#include <cmath>
#include <set>

namespace {

using theme::S;

// The window's own width: a rect or toast placed from it never falls outside
// a small window, whatever the interface scale.
float W() { return theme::canvas_w(); }
float margin_x() { return tabs::content_left(); }
float content_top() { return S(118); }
float query_h() { return S(72); }
float filter_y() { return content_top() + query_h() + S(12); }
float filter_h() { return S(40); }
float hints_y() { return filter_y() + filter_h() + S(26); }
float results_top() { return hints_y() + S(74); }
float view_w() { return tabs::content_right() - margin_x(); }
// The result cards follow the interface scale and the window, by the same rule
// as every other page: as many whole cards as fit at 330 units wide, then they
// share the width. At 200% in a 900-wide window that is one big card; at 75% it
// is several. The row fills the content column, so it is centred in the window.
CardRowLayout layout() {
	const theme::Grid g = theme::grid(view_w(), S(330), S(22), 0);
	const float h = g.card_w * 186.0f / 330.0f; // the old 330x186 shape
	return { g.card_w, h, g.gap, S(56), h + S(104), S(100) };
}
const float SEARCH_DELAY = 0.6f;
#if !defined(STREMIO_PS4)
// The field and the source chips are clickable; cards keep their own ids.
const int MOUSE_FIELD_ID = 810000;
const int MOUSE_CHIP_BASE = 810100;
// A result card is a click target, as it is on Home: a click opens it.
const int MOUSE_CARD_BASE = 820000; // + row * 1000 + card
#endif
const int SERVICE_RESULTS = 60;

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
	if (!item.image_tag.empty()) {
		card.images.push_back(jellyfin::artwork_url(connection.base_url, item.id, item.image_tag, 480, false, connection.id));
		card.image_headers = jellyfin::auth_headers(connection);
	}
	CardSource source;
	source.provider_id = connection.id;
	source.item_id = item.id;
	source.label = connection.label;
	source.type = item.is_series() ? "series" : "movie";
	source.meta_id = item.id;
	source.season = item.season;
	source.episode = item.episode;
	source.series_id = item.is_series() ? item.id : item.series_id;
	source.series_name = item.is_series() ? item.name : item.series_name;
	card.sources.push_back(std::move(source));
	return card;
}

Card youtube_card(const youtube::Video &video) {
        Card card;
        card.title = video.title;
        card.subtitle = video.channel;
        if (!video.duration.empty()) card.subtitle += "  \xC2\xB7  " + video.duration;
        card.type = "video";
        card.meta_id = "youtube:" + video.id;
        card.overview = video.description;
        if (!video.thumbnail.empty()) card.images.push_back(video.thumbnail);
        CardSource source;
        source.provider_id = "youtube";
        source.item_id = video.id;
        source.label = "YouTube";
        source.type = "video";
        card.sources.push_back(std::move(source));
        return card;
}

} // namespace

SearchScreen::SearchScreen(Fonts &fonts, Navigator &nav, bool youtube_only) : fonts_(fonts), navigator_(nav),
		youtube_only_(youtube_only), bar_(youtube_only ? tabs::TabBar(tabs::Hub::YouTube) : tabs::TabBar(tabs::SEARCH)) {
	// Come back to the last search (e.g. after opening a result).
	query_ = youtube_only_ ? std::string() : stremio().search_query();
	refresh_filters();
	if (youtube_only_) filter_ = youtube_filter();
	rebuild_rows();
}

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
		if (filter_ > youtube_filter()) filter_ = 0;
		if (filter_ == 1 && !stremio_offered()) filter_ = 0;
		if (filter_ == youtube_filter() && !youtube_allowed()) filter_ = 0;
	}
	if (youtube_only_) filter_ = youtube_filter();
}

bool SearchScreen::stremio_offered() const {
	// HIDDEN removes the rail shortcut, not the source: a hidden Stremio is
	// still searched when the profile permits its content.
	return access_policy::stremio_allowed(profile_controls::current());
}

bool SearchScreen::youtube_allowed() const {
	// YouTube has no certification, so Kids Mode (which blocks unrated
	// content) must not expose it. An age-limited profile that allows unrated
	// content may use it.
	const profile_controls::Settings &rules = profile_controls::current();
	return rules.youtube_enabled && access_policy::rating_allowed(rules, "");
}

bool SearchScreen::service_allowed(const std::string &id) const {
	if (!profile_controls::current().can_open_service(id)) return false;
	const providers::Connection *connection = providers::store().find(id);
	return connection && connection->enabled;
}

void SearchScreen::cycle_filter(int step) {
	if (youtube_only_) return;
	const int count = (stremio_offered() ? 2 : 1) + (int)services_.size() + (youtube_allowed() ? 1 : 0);
	if (count <= 1) return;
	filter_ = (filter_ + step + count) % count;
	run_search();
}

void SearchScreen::open_editor() {
	std::weak_ptr<int> alive = alive_;
	navigator_.push(std::make_unique<TextEntryScreen>(fonts_, navigator_, "Search",
			youtube_only_ ? "Type a YouTube video or channel title." : "Type a title, or part of one. " + std::string(ui::prompt_name(ui::Prompt::Square)) + " on this screen switches source.", query_, false,
			[this, alive](bool accepted, const std::string &text) {
				if (!accepted || alive.expired()) return; // Cancel keeps the previous query
				query_ = text;
				search_delay_ = 0.01f; // search as soon as the keyboard closes
			}, true));
}

void SearchScreen::run_search() {
	refresh_filters();
	searched_query_ = query_;
	const int gen = ++service_gen_;
	service_rows_.clear();
		youtube_row_ = CardRow();
		youtube_loading_ = false;
	service_loading_ = 0;
	service_next_.clear();
	service_more_.clear();
	service_more_loading_.clear();
	// Stremio is asked when it is part of the selected sources. Its own search
	// covers the catalogs of the signed-in account.
	const bool want_stremio = stremio_offered() && filter_ <= 1;
	if (want_stremio) {
		if (query_ != stremio().search_query()) stremio().search(query_);
	} else if (!youtube_only_) {
		stremio().search(std::string()); // clear rows this filter must not show
	}
	if (query_.empty()) {
		rebuild_rows();
		return;
	}
	if ((filter_ == 0 || filter_ == youtube_filter()) && youtube_allowed()) {
		youtube_loading_ = true;
		youtube_row_.key = "youtube";
		youtube_row_.title = "YouTube";
		youtube_row_.status = "Searching YouTube\xE2\x80\xA6";
		std::weak_ptr<int> alive = alive_;
		youtube::search(query_, 20, [this, alive, gen](bool ok, std::vector<youtube::Video> &videos,
								const std::string &error) {
			if (alive.expired() || gen != service_gen_) return;
			youtube_loading_ = false;
			CardRow row;
			row.key = "youtube";
			row.title = "YouTube";
			row.revision = gen;
			if (!ok) {
				row.status = error.empty() ? "YouTube did not answer" : error;
				row.status_is_error = true;
			} else {
				for (const youtube::Video &video : videos) row.cards.push_back(youtube_card(video));
				if (row.cards.empty()) row.status = "No YouTube matches.";
			}
			youtube_row_ = std::move(row);
			rebuild_rows();
		});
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
	*pump = [this, alive, gen, queue, weak_pump]() {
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
			jellyfin::search(copy, query_, SERVICE_RESULTS,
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
	jellyfin::search_page(copy, query_, start, SERVICE_RESULTS,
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
	if (filter_ != 1 && filter_ != youtube_filter()) {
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
			if (row.key == "youtube") continue;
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
			card.meta_id = group.primary.meta_id;
			card.imdb_id = group.primary.imdb_id;
			for (const unified::Item &member : group.sources) {
				if (card.meta_id.empty()) card.meta_id = member.meta_id;
				if (card.imdb_id.empty()) card.imdb_id = member.imdb_id;
			}
			if (card.meta_id.empty()) card.meta_id = card.imdb_id;
			card.badge = std::to_string(group.sources.size()) + " sources";
			if (group.primary.year > 0) card.release_info = std::to_string(group.primary.year);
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
	if (youtube_allowed() && (filter_ == 0 || filter_ == youtube_filter()) && (youtube_loading_ || !youtube_row_.cards.empty()))
		rows.push_back(youtube_row_);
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

#if !defined(STREMIO_PS4)
void SearchScreen::mouse_hover(int target) {
	if (menu_.active()) {
		menu_.mouse_hover(target);
		return;
	}
	// The rail takes focus the moment the pointer is on it, so a click on a row
	// opens that page on the same press; the results keep their own highlight.
	if (target >= MOUSE_CARD_BASE && target < MOUSE_CARD_BASE + 1000000) {
		// A result card puts the keys back on the results, so a click both
		// highlights the card and opens it.
		const int r = (target - MOUSE_CARD_BASE) / 1000;
		const int card = (target - MOUSE_CARD_BASE) % 1000;
		if (r < 0 || r >= (int)rows_.size() || card < 0 || card >= (int)rows_[r].cards.size()) return;
		area_ = RESULTS;
		row_ = r;
		rows_[r].selected = card;
	} else if (target >= tabs::TabBar::MOUSE_BASE) {
		area_ = BAR;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
	} else if (target >= MOUSE_FIELD_ID) {
		area_ = FIELD; // the field and its source chips
	} else if (target >= 0) {
		area_ = RESULTS;
	}
}

bool SearchScreen::mouse_click(int target) {
	if (menu_.active()) {
		menu_.mouse_click(target);
		return false;
	}
	if (target >= MOUSE_CARD_BASE && target < MOUSE_CARD_BASE + 1000000) {
		// Hover already moved the highlight onto this card. Returning true lets
		// the main loop replay the click as Accept, which opens the result.
		mouse_hover(target);
		return area_ == RESULTS;
	}
	if (target == MOUSE_FIELD_ID) {
		area_ = FIELD;
		return true;
	}
	if (target >= MOUSE_CHIP_BASE && target < MOUSE_CHIP_BASE + 200) {
		const int chip = target - MOUSE_CHIP_BASE;
		if (chip != filter_) {
			filter_ = chip;
			search_delay_ = -1;
			rebuild_rows();
		}
		area_ = FIELD;
		// The chip already did its work. Returning true would replay the click
		// as Select on the query field, which opens the keyboard when the field
		// is empty and jumps to the results when it is not.
		return false;
	}
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		// Open the page now, as Select on that row would, instead of relying on
		// this screen already counting the rail as focused.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, navigator_);
		return false;
	}
	return false;
}
#endif

SearchScreen::~SearchScreen() {
#if defined(_WIN32)
	// Only the Windows platform has a text mode to switch off.
	platform::set_text_input_active(false);
#endif
}

void SearchScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (youtube_only_ && !youtube_allowed()) { navigator_.pop(); return; }
#if defined(_WIN32)
	// A physical keyboard types straight into the query field. The platform only
	// queues text while its text mode is on, so it is switched on here while the
	// field has the keys; the console keeps the shared on-screen keyboard.
	// 2.0.7: typing belongs to the query field alone. With the results or the
	// rail holding the keys, the platform maps Enter to Accept and F, Space and T
	// to the pad keys again — otherwise Enter did nothing on a result, and T
	// typed a letter into the query instead of opening the card menu.
	const bool typing = area_ == FIELD && !menu_.active();
	platform::set_text_input_active(typing);
	if (typing) {
		bool changed = false;
		std::string typed;
		while (platform::take_text_input(typed)) {
			std::string clean;
			for (char c : typed) {
				// Carriage return, line feed and tab are not part of a title.
				if (c == 13 || c == 10 || c == 9) continue;
				clean.push_back(c);
			}
			if (!clean.empty()) {
				ui::text_append(query_, clean);
				changed = true;
			}
		}
		platform::EditKeyEvent key;
		while (platform::take_edit_key(key)) {
			if (key.key == platform::EditKey::Backspace) {
				ui::text_backspace(query_);
				changed = true;
			} else if (key.key == platform::EditKey::Paste) {
				std::string clip;
				if (platform::read_text(clip)) {
					ui::text_append(query_, clip);
					changed = true;
				}
			}
		}
		if (changed) {
			search_delay_ = SEARCH_DELAY; // search as the user stops typing
		}
	}
#endif
	if (menu_.active()) {
		const int choice = menu_.update(dt, pressed);
		if (choice >= 0 && choice < (int)menu_items_.size()) {
			const ui::QuickMenu::Action action = menu_items_[choice].action;
			const std::string message = card_actions::run(action, menu_card_, fonts_, navigator_);
			if (!message.empty()) toast_.show(message);
			if (action == ui::QuickMenu::Action::RemoveProgress) rebuild_rows();
		}
		return;
	}
	if ((pressed & platform::BUTTON_TRIANGLE) && area_ == RESULTS && row_ < (int)rows_.size() && !rows_[row_].cards.empty()) {
		menu_card_ = rows_[row_].cards[rows_[row_].selected];
		if (menu_card_.type != "load-more") {
			menu_items_ = card_actions::menu(menu_card_);
			menu_.open(menu_items_);
			return;
		}
	}
	const std::string filters_before = filter_signature_;
	refresh_filters();
	if (filter_signature_ != filters_before) rebuild_rows();
	const std::string policy = access_policy::fingerprint(profile_controls::current());
	if (policy != policy_signature_) rebuild_rows();
	if (stremio().search_rev != seen_search_rev_) rebuild_rows();
	if (youtube_only_ && (pressed & platform::BUTTON_BACK)) {
		if (area_ == RESULTS) area_ = FIELD; else navigator_.pop();
		return;
	}
	if (!youtube_only_ && bar_.handle_shoulders(pressed, fonts_, navigator_)) return;

	// Square cycles which sources a search covers, matching the chips.
	if (pressed & platform::BUTTON_SQUARE) {
		if (youtube_only_) { open_editor(); return; }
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
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_OPTIONS)) {
#if !defined(STREMIO_PS4)
			// Enter searches what was typed. An empty field still opens the
			// keyboard, which is how a user finds the on-screen keys.
			if (!query_.empty()) {
				area_ = RESULTS;
				search_delay_ = 0.01f;
				return;
			}
#endif
			open_editor();
			return;
		}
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
				// Every result opens the same Details page, where all compatible
				// sources are listed together.
				open_details(card, fonts_, navigator_);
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
	float top = 0;
	for (int i = 0; i < row_ && i < (int)rows_.size(); i++) top += row_height(rows_[i], layout());
	content_scroll_ = ui::follow(content_scroll_, top, layout().height, tabs::content_bottom() - results_top(), dt);
	bar_.update(dt, area_ == BAR);
}

void SearchScreen::draw_empty(Renderer &r, bool searching) {
	const float w = std::min(view_w(), S(820));
	const float h = S(210);
	const float x = margin_x() + (view_w() - w) / 2;
	const float y = results_top() + std::max(0.0f, (tabs::content_bottom() - results_top() - h) / 2) - S(30);
	std::string title, lead, hint;
	if (query_.empty()) {
		title = "Search everything you can watch";
#if defined(_WIN32)
		// 2.0.5: a PC types into the field itself, so it is told to click and type.
		lead = "Click the field above and type with your keyboard.";
#else
		lead = "Press \xC3\x97 on the field above to type with the controller keyboard.";
#endif
		hint = std::string(ui::prompt_name(ui::Prompt::Square)) + (stremio_offered()
						? " switches between Stremio, a server, YouTube, or all sources."
						: " switches between a service and all sources.");
	} else if (searching) {
		title = "Searching" + std::string(1 + (int)(cursor_time_ * 2.0f) % 3, '.');
		lead = "Asking the selected sources for \"" + query_ + "\".";
		hint = "Results appear row by row as each add-on and server answers.";
	} else {
		title = "No results";
		lead = "Nothing matched \"" + query_ + "\".";
		hint = "Check the spelling, or press " + std::string(ui::prompt_name(ui::Prompt::Square)) + " to search a different source.";
	}
	r.rounded_rect(x, y, w, h, theme::radius_box(), theme::BASE_200.with_alpha(0.85f));
	r.text(fonts_.section, title, x + (w - fonts_.section.measure(title)) / 2, y + S(62), theme::BASE_CONTENT);
	const std::string lead_shown = fonts_.body.ellipsize(lead, w - S(48));
	r.text(fonts_.body, lead_shown, x + (w - fonts_.body.measure(lead_shown)) / 2, y + S(108), theme::BASE_CONTENT_MUTED);
	const std::string hint_shown = fonts_.small.ellipsize(hint, w - S(48));
	r.text(fonts_.small, hint_shown, x + (w - fonts_.small.measure(hint_shown)) / 2, y + S(152), theme::BASE_CONTENT_MUTED);
}

void SearchScreen::draw(Renderer &r) {
	const bool searching = search_delay_ > 0 || (filter_ <= 1 && query_ != stremio().search_query()) ||
			(service_loading_ > 0) || youtube_loading_;
	if (rows_.empty()) draw_empty(r, searching);
	float y = results_top() - content_scroll_;
	for (const CardRow &row : rows_) {
		const float h = row_height(row, layout());
		if (y < tabs::content_bottom() && y + h > results_top()) {
			draw_row(r, fonts_, row, layout(), margin_x(), y, view_w());
#if !defined(STREMIO_PS4)
			// 2.0.7: every visible card is a click target, the same rule Home uses,
			// so a result opens with the pointer and not only the keys.
			const CardRowLayout l = layout();
			const int row_index = (int)(&row - rows_.data());
			for (int i = 0; i < (int)row.cards.size(); i++) {
				const float cx = margin_x() + i * (l.card_w + l.gap) - row.scroll;
				if (cx > W() + S(40) || cx + l.card_w < margin_x() - S(40)) continue;
				ui::mouse_target(MOUSE_CARD_BASE + row_index * 1000 + i, cx, y + l.cards_offset, l.card_w, l.card_h);
			}
#endif
		}
		y += h;
	}

	const float edge = W() - tabs::content_right();
	r.horizontal_fade(tabs::content_right(), results_top(), edge, tabs::content_bottom() - results_top(), theme::BASE_100, 0.0f, 1.0f);

	// Header band: the query field and the source filter, over scrolled results.
	r.rect(0, 0, W(), results_top() - S(12), theme::BASE_100);
	r.text(fonts_.page_header, youtube_only_ ? "YouTube search" : "Search", margin_x(), S(96), theme::BASE_CONTENT);

	const float ring = area_ == FIELD ? 1.0f : 0.0f;
#if !defined(STREMIO_PS4)
	ui::mouse_target_text(MOUSE_FIELD_ID, margin_x(), content_top(), view_w(), query_h());
#endif
	ui::begin_focus(r, margin_x(), content_top(), view_w(), query_h(), theme::radius_field(), ring, 1.0f, theme::BASE_300);
	r.rounded_rect(margin_x(), content_top(), view_w(), query_h(), theme::radius_field(), theme::BASE_200);
	r.pop();
	const float qx = margin_x() + S(20), qy = content_top() + query_h() / 2 + S(10);
	if (query_.empty()) {
#if defined(_WIN32)
		// The PC has a keyboard: no need to describe a controller button.
		r.text(fonts_.card_title, "Type to search", qx, qy, theme::BASE_CONTENT_MUTED);
#else
		r.text(fonts_.card_title, "Press \xC3\x97 to type", qx, qy, theme::BASE_CONTENT_MUTED);
#endif
	} else {
		const std::string shown = fonts_.card_title.ellipsize(query_, view_w() - S(48));
		r.text(fonts_.card_title, shown, qx, qy, theme::BASE_CONTENT);
	}

	// Source chips. The selected one is clear; the rest are quiet.
	std::vector<std::string> labels{ "All sources" };
	if (stremio_offered()) labels.push_back("Stremio");
	for (const Service &service : services_) labels.push_back(service.label);
	if (youtube_allowed()) labels.push_back("YouTube");
	if (youtube_only_) labels = {"YouTube"};
	float cx = margin_x();
	const float cy = filter_y();
	for (int i = 0; i < (int)labels.size(); i++) {
		const bool on = youtube_only_ || i == filter_;
		const float cw = fonts_.small.measure(labels[i]) + S(30);
		if (cx + cw > tabs::content_right()) break;
#if !defined(STREMIO_PS4)
		ui::mouse_target(MOUSE_CHIP_BASE + i, cx, cy, cw, filter_h());
#endif
		r.rounded_rect(cx, cy, cw, filter_h(), filter_h() / 2,
				on ? theme::PRIMARY.with_alpha(0.22f) : theme::BASE_200.with_alpha(0.75f));
		r.text(fonts_.small, labels[i], cx + S(15), cy + S(26), on ? theme::PRIMARY : theme::BASE_CONTENT_MUTED);
		cx += cw + S(10);
	}

	std::vector<ui::Hint> hints = { { "\xC3\x97", "Type" }, { "\xE2\x96\xA1", "Source" } };
	if (next_row_with_cards(rows_, -1, 1) >= 0) hints.push_back({ "\xE2\x96\xB6", "Results" });
	hints.push_back({ "\xE2\x97\x8B", youtube_only_ ? "Back" : "Rail" });
	if (youtube_only_) hints.erase(hints.begin()+1);
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y());

	menu_.draw(r, fonts_);
	toast_.draw(r, fonts_.body, W() / 2, theme::canvas_h() - S(120));
	bar_.draw(r, fonts_);
}
