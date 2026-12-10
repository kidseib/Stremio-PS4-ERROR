#include "card.h"

#include "../core/stremio.h"
#include "../net/artwork.h"
#include "../net/images.h"
#include "components.h"
#include "details_screen.h"

#include <algorithm>
#include <map>

using theme::S;

Card Card::from_meta(const MetaItem &m) {
	Card c;
	c.title = m.name;
	c.subtitle = m.release_info;
	c.backdrop = m.landscape_images();
	c.meta_id = m.id;
	c.type = m.type;
	c.poster = m.poster;
	c.release_info = m.release_info;
	c.age_rating = m.certification;
	// Poster, then logo and background, then what another add-on said about
	// the same id, then a saved file with this name; the tile is the UI's last
	// resort (draw_title_tile).
	c.images = artwork::chain(m.id, m.type, m.name, m.poster_images(), m.landscape_images(), m.logo_images());
	artwork::remember(artwork::Item{ m.id, m.type, m.name, m.poster_images(), m.landscape_images(), m.logo_images() });
	return c;
}

std::string type_label(const std::string &type) {
	if (type == "movie") return "Movies";
	if (type == "series") return "Series";
	if (type == "channel") return "Channels";
	if (type == "tv") return "TV";
	std::string label = type;
	if (!label.empty()) label[0] = (char)toupper((unsigned char)label[0]);
	return label;
}

void draw_title_tile(Renderer &r, Fonts &fonts, const std::string &title, float x, float y, float w, float h) {
	const Color base = rgb(artwork::tile_color(title));
	r.rect(x, y, w, h, base);
	// A deeper foot and a light wash from the top left give the flat colour
	// some depth, so a tile reads as a picture and not as a missing texture.
	r.vertical_fade(x, y + h * 0.45f, w, h * 0.55f, mix(base, theme::BASE_100, 0.65f), 0.0f, 0.55f);
	r.horizontal_fade(x, y, w, h, mix(base, theme::HIGHLIGHT, 0.55f), 0.14f, 0.0f);
	const std::string initials = artwork::tile_initials(title);
	if (initials.empty()) return;
	const float text_w = fonts.page_header.measure(initials);
	if (text_w <= 0) return;
	// Scale the same text to the box with the renderer transform: a 120 px
	// thumbnail and a full-screen backdrop both get readable initials.
	const float scale = std::clamp(std::min(w, h) * 0.42f / text_w, 0.5f, 8.0f);
	const float cx = x + w / 2, cy = y + h / 2;
	r.push(cx, cy, scale, 1.0f);
	r.text(fonts.page_header, initials, cx - text_w / 2, cy + fonts.page_header.size() * 0.36f,
			Color{ 1.0f, 1.0f, 1.0f, 0.92f });
	r.pop();
}

namespace {
// Artwork (or the title's generated tile) in a w x h box.
void draw_artwork(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h) {
	const Texture &art = images::first(c.images, c.image_headers, c.title);
	if (art.valid()) {
		r.image_cover(art, x, y, w, h);
	} else {
		draw_title_tile(r, fonts, c.title, x, y, w, h);
	}
}

// The artwork is square-cornered: cap its corners in the colour behind it
// (the focus ring while it shows).
void round_artwork(Renderer &r, float x, float y, float w, float h, float focus) {
	r.round_corners(x, y, w, h, theme::radius_field(),
			focus > 0.02f ? mix(theme::BASE_100, theme::PRIMARY, focus) : theme::BASE_100);
}

void draw_badge(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w) {
	if (c.badge.empty()) return;
	const float bw = ui::badge_width(fonts.body, c.badge);
	ui::badge(r, fonts.body, c.badge, x + w - S(14) - bw, y + S(14), mix(theme::ACCENT, theme::BASE_100, 0.08f), theme::ACCENT_CONTENT);
}
} // namespace

void draw_card(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h) {
	const float R = theme::radius_field();
	ui::begin_focus(r, x, y, w, h, R, c.focus);
	draw_artwork(r, fonts, c, x, y, w, h);
	r.vertical_fade(x, y + h * 0.35f, w, h * 0.65f, theme::BASE_100, 0.0f, 0.95f);
	round_artwork(r, x, y, w, h, c.focus);

	const float pad = S(24);
	float baseline = y + h - S(22);
	if (c.progress > 0) {
		const float bar_h = S(6), bar_y = y + h - S(20) - bar_h;
		ui::progress(r, x + pad, bar_y, w - 2 * pad, bar_h, c.progress);
		baseline = bar_y - S(14);
	}
	if (!c.subtitle.empty()) {
		r.text(fonts.body, fonts.body.ellipsize(c.subtitle, w - 2 * pad), x + pad, baseline, theme::BASE_CONTENT_MUTED);
		baseline -= S(32);
	}
	r.text(fonts.card_title, fonts.card_title.ellipsize(c.title, w - 2 * pad), x + pad, baseline, theme::BASE_CONTENT);
	draw_badge(r, fonts, c, x, y, w);
	ui::end_focus(r, x, y, w, h, R, c.focus);
}

void draw_poster(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h, bool compact) {
	const float R = theme::radius_field();
	// A focused tile lifts a few pixels and grows slightly; the animation is one
	// multiply per card, so the whole grid stays cheap (the 1.8.5 harness holds
	// 60 fps with two servers merged into Home).
	const float lift = S(6) * c.focus;
	const float ty = y - lift;
	ui::begin_focus(r, x, ty, w, h, R, c.focus, 1.055f);
	draw_artwork(r, fonts, c, x, ty, w, h);
	// A soft shade at the foot of every poster, so the progress bar and badge
	// read on bright artwork and the caption feels attached to it.
	r.vertical_fade(x, ty + h * 0.62f, w, h * 0.38f, theme::BASE_100, 0.0f, 0.72f);
	if (c.progress > 0) {
		const float pad = S(14), bar_h = S(5);
		ui::progress(r, x + pad, ty + h - pad - bar_h, w - 2 * pad, bar_h, c.progress);
	}
	round_artwork(r, x, ty, w, h, c.focus);
	draw_badge(r, fonts, c, x, ty, w);
	ui::end_focus(r, x, ty, w, h, R, c.focus);

	// Caption below the artwork (posters have their title printed on them, so
	// it stays outside the picture). It brightens with the focus.
	if (compact) {
		const Color title = mix(theme::BASE_100, theme::BASE_CONTENT, 0.72f + 0.28f * c.focus);
		const Color sub = mix(theme::BASE_100, theme::BASE_CONTENT_MUTED, 0.62f + 0.26f * c.focus);
		// The body face fits a whole title ("The Mosquito Bowl") in a seven-column
		// row; the title face cut most of them to "The Mosquit…".
		r.text(fonts.body, fonts.body.ellipsize(c.title, w), x, ty + h + S(34), title);
		if (!c.subtitle.empty()) {
			r.text(fonts.small, fonts.small.ellipsize(c.subtitle, w), x, ty + h + S(64), sub);
		}
		return;
	}
	const float alpha = theme::ALPHA_UNFOCUSED + (1.0f - theme::ALPHA_UNFOCUSED) * c.focus;
	r.text(fonts.body, fonts.body.ellipsize(c.title, w), x, ty + h + S(46), theme::BASE_CONTENT.with_alpha(alpha));
	if (!c.subtitle.empty()) {
		r.text(fonts.body, fonts.body.ellipsize(c.subtitle, w), x, ty + h + S(76),
				theme::BASE_CONTENT_MUTED.with_alpha(alpha));
	}
}

void open_details(const Card &c, Fonts &fonts, Navigator &nav, bool play_best) {
	DetailsScreen::Target t;
	t.meta_id = c.meta_id;
	t.type = c.type;
	t.name = c.title;
	t.poster = c.poster;
	t.release_info = c.release_info;
	t.images = c.images;
	t.play_best = play_best;
	nav.push(std::unique_ptr<Screen>(new DetailsScreen(fonts, nav, t)));
}

// --- rows -------------------------------------------------------------------------

bool CardRow::from_board(const BoardRow &b, const std::string &loading, const std::string &error_prefix, CardRow &out) {
	out = CardRow();
	out.title = b.title;
	out.key = b.url;
	out.revision = b.revision;
	if (b.loading) {
		out.status = loading;
	} else if (!b.error.empty()) {
		out.status = error_prefix + b.error;
		out.status_is_error = true;
	} else if (b.items.empty()) {
		return false;
	}
	for (const MetaItem &m : b.items) out.cards.push_back(Card::from_meta(m));
	return true;
}

int next_row_with_cards(const std::vector<CardRow> &rows, int from, int step) {
	for (int i = from + step; i >= 0 && i < (int)rows.size(); i += step) {
		if (!rows[i].cards.empty()) return i;
	}
	return -1;
}

void carry_over(std::vector<CardRow> &rows, const std::vector<CardRow> &old) {
	std::map<std::string, const CardRow *> by_key;
	for (const CardRow &r : old) by_key[r.key.empty() ? r.title : r.key] = &r;
	for (CardRow &r : rows) {
		auto it = by_key.find(r.key.empty() ? r.title : r.key);
		if (it != by_key.end()) carry_over(r, *it->second);
	}
}

void carry_over(CardRow &row, const CardRow &old) {
	row.scroll = old.scroll;
	row.selected = std::min(old.selected, std::max(0, (int)row.cards.size() - 1));
	for (size_t i = 0; i < row.cards.size() && i < old.cards.size(); i++) row.cards[i].focus = old.cards[i].focus;
}

float row_height(const CardRow &row, const CardRowLayout &l) {
	return row.cards.empty() ? l.status_height : l.height;
}

void update_row(CardRow &row, bool focused, const CardRowLayout &l, float view, double dt) {
	for (int i = 0; i < (int)row.cards.size(); i++) {
		row.cards[i].focus = ui::approach(row.cards[i].focus, (focused && i == row.selected) ? 1.0f : 0.0f, dt);
	}
	row.scroll = ui::follow(row.scroll, row.selected * (l.card_w + l.gap), l.card_w, view, dt);
}

void draw_row(Renderer &r, Fonts &fonts, const CardRow &row, const CardRowLayout &l, float x, float y, float view) {
	r.text(fonts.section, fonts.section.ellipsize(row.title, view), x, y + S(34), theme::BASE_CONTENT);
	if (row.cards.empty()) {
		r.text(fonts.body, fonts.body.ellipsize(row.status, view), x, y + S(80),
				row.status_is_error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
		return;
	}
	const float screen_w = 1920, margin = S(40); // the focused card grows past its bounds
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)row.cards.size(); i++) {
			if ((pass == 0) == (row.cards[i].focus > 0.5f)) continue;
			const float cx = x + i * (l.card_w + l.gap) - row.scroll;
			if (cx > screen_w + margin || cx + l.card_w < -margin) continue; // off screen: don't load its art
			draw_card(r, fonts, row.cards[i], cx, y + l.cards_offset, l.card_w, l.card_h);
		}
	}
}
