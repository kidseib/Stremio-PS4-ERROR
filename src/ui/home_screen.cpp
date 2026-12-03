#include "home_screen.h"

#include "../core/stremio.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "components.h"
#include "theme.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace {

using theme::S;

const float W = 1920;
const float HERO_EXPANDED = 430; // base px, scaled with S()
const float HERO_COLLAPSED = 104;
const float HERO_DELAY = 0.22f; // seconds before fetching the focused title's meta

float left() { return tabs::content_left(); }
float footer_top() { return 1080 - S(58); }
float view_w() { return tabs::content_right() - left(); }
int columns() { return 8; }
float gap() { return S(20); }
float card_w() { return (view_w() - (columns() - 1) * gap()) / columns(); }
float card_h() { return card_w() * 1.5f; }
float row_title_h() { return S(34); }
float status_h() { return S(64); }
float row_gap() { return S(26); }
float pitch() { return row_title_h() + card_h() + poster_tile_caption_h() + row_gap(); }
// An opaque colour faded toward the backdrop (PS4 text ignores fill alpha).
Color fade(const Color &c, float alpha) { return mix(theme::BASE_100, c, alpha); }

} // namespace

HomeScreen::HomeScreen(Fonts &fonts, Navigator &nav)
	: fonts_(fonts), navigator_(nav) {
	rebuild_rows();
}

HomeScreen::~HomeScreen() = default;

// --- data -> rows -----------------------------------------------------------------

void HomeScreen::rebuild_rows() {
	Stremio &s = stremio();
	seen_library_rev_ = s.library_rev;
	seen_board_rev_ = s.board_rev;
	seen_notifications_rev_ = s.notifications_rev;
	const std::string focused_key = focus_row_ >= 0 && focus_row_ < (int)rows_.size() ? rows_[focus_row_].key : "";

	std::map<std::string, CardRow *> previous;
	for (CardRow &row : rows_) previous.emplace(row.key, &row);
	std::vector<CardRow> rows;
	rows.reserve(s.board().size() + 2);
	CardRow cw;
	cw.key = "continue-watching";
	cw.title = "Continue watching";
	if (!s.library_loaded()) {
		cw.status = "Loading your library\xE2\x80\xA6";
	} else if (!s.library_error().empty()) {
		cw.status = "Couldn't load your library: " + s.library_error();
		cw.status_is_error = true;
	} else {
		for (const LibraryItem *item : s.continue_watching()) {
			Card c;
			c.title = item->name;
			c.subtitle = item->episode_label();
			const int left_minutes = item->minutes_left();
			if (left_minutes > 0 && item->progress() > 0) {
				c.subtitle += (c.subtitle.empty() ? "" : "  \xC2\xB7  ") + std::to_string(left_minutes) + " min left";
			}
			c.progress = item->progress();
			const int n = s.notification_count(item->id);
			if (n > 0) c.badge = n == 1 ? "1 new" : std::to_string(n) + " new";
			c.images = item->poster_images();
			c.backdrop = item->landscape_images();
			c.meta_id = item->id;
			c.type = item->type;
			c.poster = item->poster;
			cw.cards.push_back(c);
		}
		if (cw.cards.empty()) cw.status = "Nothing to continue yet. Start something in Stremio and it will show up here.";
	}
	if (auto old = previous.find(cw.key); old != previous.end()) carry_over(cw, *old->second);
	rows.push_back(std::move(cw));

	if (s.catalog_syncing() || !s.addons_error().empty() || !s.board_error().empty()) {
		CardRow err;
		err.key = "board-error";
		err.title = "Catalog sync";
		err.status = s.board_status().message;
		if (!s.catalog_syncing()) err.status += " Press Square to retry.";
		err.status_is_error = !s.catalog_syncing();
		rows.push_back(std::move(err));
	}
	for (const BoardRow &b : s.board()) {
		const auto old = previous.find(b.url);
		if (old != previous.end() && old->second->revision == b.revision) {
			rows.push_back(std::move(*old->second));
			continue;
		}
		CardRow row;
		if (!CardRow::from_board(b, "Loading\xE2\x80\xA6", "Couldn't load this catalog: ", row)) continue;
		// Rows use portrait posters; the wide artwork is kept for the panel.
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

// --- layout -----------------------------------------------------------------------

float HomeScreen::row_top(int index) const {
	float y = 0;
	for (int i = 0; i < index; i++) {
		y += rows_[i].cards.empty() ? row_title_h() + status_h() + row_gap() : pitch();
	}
	return y;
}

const Card *HomeScreen::focused_card() const {
	if (focus_row_ < 0 || focus_row_ >= (int)rows_.size()) return nullptr;
	const CardRow &row = rows_[focus_row_];
	if (row.selected < 0 || row.selected >= (int)row.cards.size()) return nullptr;
	return &row.cards[row.selected];
}

// --- featured panel metadata ------------------------------------------------------

const HomeScreen::Hero &HomeScreen::hero_for(const Card &c) {
	auto it = hero_cache_.find(c.meta_id);
	if (it != hero_cache_.end()) return it->second;
	Hero empty;
	empty.meta.id = c.meta_id;
	empty.meta.type = c.type;
	empty.meta.name = c.title;
	empty.meta.release_info = c.release_info;
	empty.meta.poster = c.poster;
	return hero_cache_.emplace(c.meta_id, empty).first->second;
}

void HomeScreen::request_hero_meta(const Card &c) {
	// draw() pre-fills the entry with what the card already knows, so the
	// check is on the fetch state, not on the entry existing.
	Hero &h = hero_cache_[c.meta_id];
	if (h.loaded || h.pending) return;
	h.pending = true;
	h.meta.id = c.meta_id;
	h.meta.type = c.type;
	h.meta.name = c.title;
	h.meta.release_info = c.release_info;
	h.meta.poster = c.poster;
	const int gen = ++hero_gen_;
	std::weak_ptr<int> alive = alive_;
	const std::string id = c.meta_id;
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

void HomeScreen::move(int dx, int dy) {
	if (focus_row_ < 0) return; // the rail handles its own keys
	CardRow &row = rows_[focus_row_];
	if (dx < 0 && row.selected == 0) { // left off the first card: the rail
		focus_row_ = -1;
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
	Stremio &s = stremio();
	if (s.library_rev != seen_library_rev_ || s.board_rev != seen_board_rev_ ||
			s.notifications_rev != seen_notifications_rev_) {
		rebuild_rows();
	}
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	if (focus_row_ < 0) {
		if ((pressed & platform::BUTTON_RIGHT) && next_row_with_cards(rows_, -1, 1) >= 0) {
			focus_row_ = next_row_with_cards(rows_, -1, 1);
			user_moved_ = true;
			return;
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
			if (!c.backdrop.empty()) c.images = c.backdrop; // details wants wide artwork
			open_details(c, fonts_, navigator_);
		}
	}
	if (pressed & platform::BUTTON_SQUARE) s.refresh_catalogs();

	// The featured panel follows the selected card; its details are fetched
	// once the selection has settled, so browsing quickly doesn't spam add-ons.
	if (const Card *c = focused_card()) {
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
		auto cached = hero_cache_.find(c->meta_id);
		if (pending_hero_time_ <= 0 && cached != hero_cache_.end() && !cached->second.loaded &&
				!cached->second.pending && s.addons_loaded() && hero_retry_ > 2.0f) {
			hero_retry_ = 0;
			request_hero_meta(*c);
		}
	}
	// The panel gives way to the rows as the user browses deeper.
	const float target_hero = focus_row_ <= 0 ? S(HERO_EXPANDED) : S(HERO_COLLAPSED);
	hero_h_ = ui::approach(hero_h_, target_hero, dt);

	const float view = footer_top() - hero_h_ - S(44) - row_title_h();
	const float row_layout_h = pitch();
	float y = hero_h_ + S(44) - content_scroll_;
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

void HomeScreen::draw(Renderer &r) {
	const float x = left();
	const float w = view_w();
	const float rows_top = hero_h_ + S(44) - content_scroll_;

	r.rect(0, 0, W, 1080, theme::BASE_100);

	const Card *card = focused_card();
	const float collapse = std::clamp((hero_h_ - S(HERO_COLLAPSED)) / (S(HERO_EXPANDED) - S(HERO_COLLAPSED)), 0.0f, 1.0f);

	// Backdrop of the selected title, full width, fading into the rows.
	if (card && !card->backdrop.empty() && collapse > 0.02f) {
		const Texture &art = images::first(card->backdrop);
		if (art.valid()) r.image_cover(art, 0, 0, W, hero_h_ + S(20), 0.55f * collapse);
	}
	if (hero_h_ > S(HERO_COLLAPSED) + 1) {
		r.vertical_fade(0, hero_h_ * 0.30f, W, hero_h_ * 0.70f + S(30), theme::BASE_100, 0.0f, 1.0f);
		r.vertical_fade(0, 0, W, hero_h_ * 0.42f, theme::BASE_100, 0.55f, 0.0f);
	} else {
		r.rect(0, 0, W, hero_h_ + S(1), theme::BASE_100.with_alpha(0.82f));
	}

	if (card) {
		const Hero &hero = hero_for(*card);
		const MetaItem &m = hero.meta;
		const float text_alpha = collapse;
		const float ty = hero_h_ - S(196) * collapse - S(20) * (1.0f - collapse);
		if (collapse > 0.15f && m.imdb_rating > 0) {
			char rating[32];
			snprintf(rating, sizeof(rating), "IMDb %.1f", m.imdb_rating);
			ui::badge(r, fonts_.small, rating, x, ty - S(58), theme::ACCENT, theme::ACCENT_CONTENT);
		}
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(m.name.empty() ? card->title : m.name, w - S(120)),
				x, ty, fade(theme::BASE_CONTENT, text_alpha));
		std::string meta = m.info_line();
		if (meta.empty()) meta = card->release_info;
		if (meta.empty() && card->progress <= 0) meta = card->subtitle;
		if (!meta.empty()) {
			r.text(fonts_.body, fonts_.body.ellipsize(meta, w - S(160)), x, ty + S(46), fade(theme::BASE_CONTENT_MUTED, text_alpha));
		}
		if (collapse > 0.55f) {
			const std::string description = m.description;
			if (!description.empty()) {
				float dy = ty + S(96);
				for (const std::string &line : fonts_.body.wrap(description, S(900), 2)) {
					r.text(fonts_.body, line, x, dy, fade(theme::BASE_CONTENT, text_alpha));
					dy += S(28);
				}
			}
			if (card->progress > 0) {
				const float bar_y = hero_h_ - S(34);
				const float bar_w = S(380);
				ui::progress(r, x, bar_y, bar_w, S(6), card->progress);
				const std::string progress = card->subtitle.empty() ? "Continue watching" : card->subtitle;
				r.text(fonts_.small, fonts_.small.ellipsize(progress, S(520)), x, bar_y - S(20),
						fade(theme::BASE_CONTENT_MUTED, text_alpha));
			}
		}
	}

	// Rows.
	float y = rows_top;
	for (const CardRow &row : rows_) {
		const float h = row.cards.empty() ? row_title_h() + status_h() + row_gap() : pitch();
		if (y >= footer_top()) break;
		if (y + h > 0) {
			const float baseline = y + S(26);
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.title, w), x, baseline, theme::BASE_CONTENT);
			if (row.cards.empty()) {
				r.text(fonts_.body, fonts_.body.ellipsize(row.status, w), x, y + row_title_h() + S(30),
						row.status_is_error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
			} else {
				const float cards_y = y + row_title_h() + S(12);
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

	// Compact header once the panel has folded away: an opaque band above the
	// rows, so a scrolled row title never shows through it.
	if (card && collapse < 0.55f) {
		const float band = hero_h_ + S(14);
		r.rect(0, 0, W, band, theme::BASE_100);
		r.rect(0, band, W, S(1), theme::BASE_200.with_alpha(0.5f));
		const float alpha = 1.0f - collapse / 0.55f;
		const std::string label = card->title;
		const std::string meta = card->release_info;
		r.text(fonts_.card_title, fonts_.card_title.ellipsize(label, w - S(200)), x, band - S(24),
				fade(theme::BASE_CONTENT, alpha));
		if (!meta.empty()) {
			r.text(fonts_.small, fonts_.small.ellipsize(meta, w - S(200)),
					x + fonts_.card_title.measure(fonts_.card_title.ellipsize(label, w - S(200))) + S(16),
					band - S(24), fade(theme::BASE_CONTENT_MUTED, alpha * 0.9f));
		}
	}

	r.rect(0, footer_top(), W, 1080 - footer_top(), theme::BASE_100);
	r.rect(0, footer_top(), W, S(1), theme::BASE_200);
	const std::vector<ui::Hint> hints = { { "\xC3\x97", "Open" }, { "\xE2\x96\xA1", "Refresh catalogs" } };
	ui::hints(r, fonts_.small, hints, x, footer_top() + S(38));

	bar_.draw(r, fonts_);

#if defined(STREMIO_DEV)
	char stats[64];
	snprintf(stats, sizeof(stats), "%d fps \xC2\xB7 %d draw calls", fps_, r.draw_calls());
	r.text(fonts_.small, stats, tabs::content_right() - fonts_.small.measure(stats), 1080 - S(18), theme::BASE_CONTENT_MUTED);
#endif
}
