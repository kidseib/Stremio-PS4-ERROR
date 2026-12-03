#include "search_screen.h"

#include "../core/stremio.h"
#include "../platform/platform.h"
#include "components.h"
#include "keyboard_screen.h"
#include "nav_policy.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {

using theme::S;

const float W = 1920;
float margin_x() { return tabs::content_left(); }
float content_top() { return S(118); }
float query_h() { return S(72); }
float hints_y() { return content_top() + query_h() + S(36); }
float results_top() { return content_top() + query_h() + S(88); }
float view_w() { return tabs::content_right() - margin_x(); }
CardRowLayout layout() { return { S(330), S(186), S(22), S(56), S(290), S(100) }; }
const float SEARCH_DELAY = 0.6f;

} // namespace

SearchScreen::SearchScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	// Come back to the last search (e.g. after opening a result).
	query_ = stremio().search_query();
	rebuild_rows();
}

// The query field is the whole control: Cross (or Options) opens the same
// full-screen keyboard used for server addresses and passwords, so search has
// QWERTY, shift, symbols, caret movement and Circle backspace like the rest.
void SearchScreen::open_editor() {
	std::weak_ptr<int> alive = alive_;
	navigator_.push(std::make_unique<TextEntryScreen>(fonts_, navigator_, "Search",
			"Type a title, or part of one", query_, false,
			[this, alive](bool accepted, const std::string &text) {
				if (!accepted || alive.expired()) return; // Cancel keeps the previous query
				query_ = text;
				search_delay_ = 0.01f; // search as soon as the keyboard closes
			}));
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

void SearchScreen::rebuild_rows() {
	Stremio &s = stremio();
	seen_search_rev_ = s.search_rev;
	std::vector<CardRow> rows;
	for (const BoardRow &b : s.search_results()) {
		CardRow row;
		if (CardRow::from_board(b, "Searching\xE2\x80\xA6", "Couldn't search this catalog: ", row)) rows.push_back(row);
	}
	carry_over(rows, rows_); // keep the position in rows that are still there
	rows_.swap(rows);
	// Until the user is in the results, focus stays on the field; the first row
	// with cards is where Down lands whichever add-on answers first.
	const int first = next_row_with_cards(rows_, -1, 1);
	if (area_ == RESULTS && (row_ >= (int)rows_.size() || rows_[row_].cards.empty())) row_ = std::max(0, first);
	if (area_ == RESULTS && first < 0) area_ = FIELD;
}

void SearchScreen::update(double dt, uint32_t pressed) {
	if (stremio().search_rev != seen_search_rev_) rebuild_rows();
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;

	if (area_ == BAR) {
		pressed &= ~platform::BUTTON_BACK; // on the rail: Back stays inert
		// Right returns to the user's work: results when a search has any,
		// otherwise the query field.
		if (pressed & platform::BUTTON_RIGHT) {
			const int first = next_row_with_cards(rows_, -1, 1);
			area_ = first >= 0 ? RESULTS : FIELD;
			if (first >= 0 && (row_ >= (int)rows_.size() || rows_[row_].cards.empty())) row_ = first;
			return;
		}
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
	} else if (area_ == FIELD) {
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_OPTIONS)) {
			open_editor();
			return;
		}
		if (pressed & (platform::BUTTON_DOWN | platform::BUTTON_RIGHT)) {
			const int first = next_row_with_cards(rows_, -1, 1);
			if (first >= 0) {
				area_ = RESULTS;
				if (row_ >= (int)rows_.size() || rows_[row_].cards.empty()) row_ = first;
			} else if (pressed & platform::BUTTON_DOWN) {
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
		// Back from the results focuses the rail (1.5.0 policy); the field is a
		// sibling control, reachable with Left/Up.
		if (pressed & platform::BUTTON_BACK) area_ = BAR;
		// Options is the keyboard's submit key, not a second Cross on results.
		if ((pressed & platform::BUTTON_ACCEPT) && area_ == RESULTS) {
			if (row_ < (int)rows_.size() && !rows_[row_].cards.empty())
				open_details(rows_[row_].cards[rows_[row_].selected], fonts_, navigator_);
		}
	}

	if (search_delay_ > 0) {
		search_delay_ -= (float)dt;
		if (search_delay_ <= 0 && query_ != stremio().search_query()) stremio().search(query_);
	}
	cursor_time_ += (float)dt;

	for (int r = 0; r < (int)rows_.size(); r++) update_row(rows_[r], area_ == RESULTS && r == row_, layout(), view_w(), dt);
	// Keep the focused row in view.
	float top = 0;
	for (int i = 0; i < row_ && i < (int)rows_.size(); i++) top += row_height(rows_[i], layout());
	content_scroll_ = ui::follow(content_scroll_, top, layout().height, tabs::content_bottom() - results_top(), dt);
	bar_.update(dt, area_ == BAR);
}

// The results column when there is nothing to draw: the empty query, a search
// in flight, or a search that came back empty. Each says what happened and what
// to do next instead of leaving the column blank.
void SearchScreen::draw_empty(Renderer &r, bool searching) {
	const float w = std::min(view_w(), S(820));
	const float h = S(210);
	const float x = margin_x() + (view_w() - w) / 2;
	const float y = results_top() + std::max(0.0f, (tabs::content_bottom() - results_top() - h) / 2) - S(30);
	std::string title, lead, hint;
	if (query_.empty()) {
		title = "Search your catalogs";
		lead = "Press \xC3\x97 on the field above to type with the controller keyboard.";
		hint = "Search covers the catalogs your add-ons provide.";
	} else if (searching) {
		title = "Searching" + std::string(1 + (int)(cursor_time_ * 2.0f) % 3, '.');
		lead = "Asking every catalog that supports search for \"" + query_ + "\".";
		hint = "Results appear row by row as each add-on answers.";
	} else {
		title = "No results";
		lead = "Nothing matched \"" + query_ + "\".";
		hint = "Check the spelling or try the original title. Settings \xE2\x96\xB8 Add-ons & Catalogs chooses what is searched.";
	}
	r.rounded_rect(x, y, w, h, theme::radius_box(), theme::BASE_200.with_alpha(0.85f));
	r.text(fonts_.section, title, x + (w - fonts_.section.measure(title)) / 2, y + S(62), theme::BASE_CONTENT);
	const std::string lead_shown = fonts_.body.ellipsize(lead, w - S(48));
	r.text(fonts_.body, lead_shown, x + (w - fonts_.body.measure(lead_shown)) / 2, y + S(108), theme::BASE_CONTENT_MUTED);
	const std::string hint_shown = fonts_.small.ellipsize(hint, w - S(48));
	r.text(fonts_.small, hint_shown, x + (w - fonts_.small.measure(hint_shown)) / 2, y + S(152), theme::BASE_CONTENT_MUTED);
}

void SearchScreen::draw(Renderer &r) {
	// Results (drawn first: the header band covers the overflow at the top).
	if (rows_.empty()) draw_empty(r, search_delay_ > 0 || query_ != stremio().search_query());
	float y = results_top() - content_scroll_;
	for (const CardRow &row : rows_) {
		const float h = row_height(row, layout());
		if (y < tabs::content_bottom() && y + h > results_top()) draw_row(r, fonts_, row, layout(), margin_x(), y, view_w());
		y += h;
	}

	// A row can carry more cards than fit: fade the overflow into the right
	// margin so the screen edge never cuts a poster in half.
	const float edge = W - tabs::content_right();
	r.horizontal_fade(tabs::content_right(), results_top(), edge, tabs::content_bottom() - results_top(), theme::BASE_100, 0.0f, 1.0f);

	// Header band: the query field, drawn over scrolled results.
	r.rect(0, 0, W, results_top() - S(12), theme::BASE_100);
	r.text(fonts_.page_header, "Search", margin_x(), S(96), theme::BASE_CONTENT);

	const float ring = area_ == FIELD ? 1.0f : 0.0f;
	ui::begin_focus(r, margin_x(), content_top(), view_w(), query_h(), theme::radius_field(), ring, 1.0f, theme::BASE_300);
	r.rounded_rect(margin_x(), content_top(), view_w(), query_h(), theme::radius_field(), theme::BASE_200);
	r.pop();
	const float qx = margin_x() + S(20), qy = content_top() + query_h() / 2 + S(10);
	if (query_.empty()) {
		r.text(fonts_.card_title, "Press \xC3\x97 to type", qx, qy, theme::BASE_CONTENT_MUTED);
	} else {
		const std::string shown = fonts_.card_title.ellipsize(query_, view_w() - S(48));
		r.text(fonts_.card_title, shown, qx, qy, theme::BASE_CONTENT);
	}

	std::vector<ui::Hint> hints = { { "\xC3\x97", "Type" } };
	if (next_row_with_cards(rows_, -1, 1) >= 0) hints.push_back({ "\xE2\x96\xB6", "Results" });
	hints.push_back({ "\xE2\x97\x8B", "Rail" });
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y());

	bar_.draw(r, fonts_);
}
