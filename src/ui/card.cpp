#include "card.h"

#include <cctype>

#include "../core/access_policy.h"
#include "../core/stremio.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "components.h"
#include "details_screen.h"

#include <algorithm>
#include <map>

using theme::S;

Card Card::from_meta(const MetaItem &m) {
	Card c;
	c.title = m.name;
	c.subtitle = m.release_info;
	c.images = m.landscape_images();
	c.backdrop = m.landscape_images();
	c.meta_id = m.id;
	if (m.id.rfind("tt", 0) == 0) c.imdb_id = m.id;
	c.type = m.type;
	c.poster = m.poster;
	c.release_info = m.release_info;
	c.age_rating = m.certification;
	return c;
}

namespace card_actions {

std::vector<ui::QuickMenu::Item> menu(const Card &c) {
        const collections::Entry entry = collection_entry(c);
        std::vector<ui::QuickMenu::Item> items;
        items.push_back({ ui::QuickMenu::Action::PlayBest, "Play Best", false, !c.sources.empty() || !c.meta_id.empty() || !c.imdb_id.empty() });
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
        items.push_back({ ui::QuickMenu::Action::Sources, "View All Sources", false, !c.sources.empty() || !c.meta_id.empty() || !c.imdb_id.empty() });
        return items;
}

std::string run(ui::QuickMenu::Action action, const Card &c, Fonts &fonts, Navigator &nav) {
        const collections::Entry entry = collection_entry(c);
        switch (action) {
                case ui::QuickMenu::Action::PlayBest: {
                        if (c.meta_id.empty() && c.imdb_id.empty() && c.sources.empty())
                                return "No playable source for this title.";
                        Card play = c;
                        if (!play.backdrop.empty()) play.images = play.backdrop;
                        // One Details screen decides which provider can play, even for a
                        // server-only card with no Stremio metadata.
                        open_details(play, fonts, nav, true);
                        return "";
                }
                case ui::QuickMenu::Action::WatchLater:
                case ui::QuickMenu::Action::Favorites:
                case ui::QuickMenu::Action::Library: {
                        const collections::Kind kind = action == ui::QuickMenu::Action::WatchLater ? collections::Kind::WatchLater
                                        : action == ui::QuickMenu::Action::Favorites ? collections::Kind::Favorites
                                                                                    : collections::Kind::Library;
                        const bool saved = !collections::contains(kind, entry);
                        if (saved) {
                                if (!collections::add(kind, entry)) return "Couldn't save that title.";
                        } else {
                                collections::remove(kind, entry);
                        }
                        if (kind == collections::Kind::Favorites) {
                                for (const CardSource &source : c.sources) {
                                        if (const providers::Connection *connection = providers::store().find(source.provider_id))
                                                jellyfin::set_favorite(*connection, source.item_id, saved);
                                }
                        }
                        if (kind == collections::Kind::Library && stremio().logged_in() && !c.meta_id.empty()) {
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
                        return saved ? "Saved to your collection" : "Removed from your collection";
                }
                case ui::QuickMenu::Action::RemoveProgress:
                        collections::add(collections::Kind::HiddenProgress, entry);
                        for (const CardSource &source : c.sources) {
                                if (!source.provider_id.empty()) {
                                        if (const providers::Connection *connection = providers::store().find(source.provider_id))
                                                jellyfin::clear_resume(*connection, source.item_id);
                                }
                        }
                        return "Removed from Continue watching";
                case ui::QuickMenu::Action::Watched: {
                        const bool watched = !collections::contains(collections::Kind::Watched, entry);
                        if (watched) collections::add(collections::Kind::Watched, entry);
                        else collections::remove(collections::Kind::Watched, entry);
                        bool stremio_synced = false;
                        for (const CardSource &source : c.sources) {
                                if (source.provider_id.empty()) {
                                        if (!source.meta_id.empty()) {
                                                stremio().set_watched(source.meta_id, source.video_id, watched);
                                                stremio_synced = true;
                                        }
                                } else if (const providers::Connection *connection = providers::store().find(source.provider_id)) {
                                        jellyfin::set_played(*connection, source.item_id, watched);
                                }
                        }
                        // A merged card has both Stremio metadata and server sources; a
                        // movie's IMDb meta id is its video id, so the Stremio flag still
                        // syncs. A server-only local id is never sent to Stremio.
                        if (!stremio_synced && c.type == "movie" && c.meta_id.rfind("tt", 0) == 0)
                                stremio().set_watched(c.meta_id, c.meta_id, watched);
                        return watched ? "Marked watched" : "Marked unwatched";
                }
                case ui::QuickMenu::Action::Details:
                case ui::QuickMenu::Action::Sources: {
                        if (c.meta_id.empty() && c.imdb_id.empty() && c.sources.empty())
                                return "No details available for this title.";
                        Card detail = c;
                        if (!detail.backdrop.empty()) detail.images = detail.backdrop;
                        open_details(detail, fonts, nav);
                        return "";
                }
        }
        return "";
}

} // namespace card_actions

collections::Entry collection_entry(const Card &c) {
        collections::Entry e;
        // Only a cross-provider id belongs in meta_id. A server's local item id is
        // not unique across servers, so keeping it here would make two different
        // films with the same id look like one saved title.
        bool local_id = false;
        for (const CardSource &source : c.sources) {
                if (!source.provider_id.empty() && (c.meta_id == source.item_id || c.meta_id == source.meta_id)) {
                        local_id = true;
                        break;
                }
        }
        e.meta_id = !c.imdb_id.empty() ? c.imdb_id : local_id ? std::string() : c.meta_id;
        e.type = c.type;
        e.title = c.title;
        e.rating = c.age_rating;
        e.poster = c.images.empty() ? c.poster : c.images.front();
        e.poster_headers = c.image_headers;
        for (size_t i = 0; i + 3 < c.release_info.size(); i++) {
                if (std::isdigit((unsigned char)c.release_info[i]) && std::isdigit((unsigned char)c.release_info[i + 1]) &&
                                std::isdigit((unsigned char)c.release_info[i + 2]) && std::isdigit((unsigned char)c.release_info[i + 3])) {
                        e.year = std::stoi(c.release_info.substr(i, 4));
                        break;
                }
        }
        for (const CardSource &source : c.sources) {
                if (source.provider_id.empty()) continue;
                e.provider_id = source.provider_id;
                e.item_id = source.item_id;
                break;
        }
        if (e.meta_id.empty() && e.provider_id.empty()) e.meta_id = c.meta_id;
        return e;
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

namespace {
// Artwork (or the title's initial) in a rounded w x h box.
void draw_artwork(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h) {
	r.rounded_rect(x, y, w, h, theme::radius_field(), theme::BASE_300);
	const Texture &art = images::first(c.images, c.image_headers);
	if (art.valid()) {
		r.image_cover(art, x, y, w, h);
	} else {
		size_t first = 0; // whole UTF-8 character (e.g. "Ж", "千")
		if (!c.title.empty()) next_codepoint(c.title, first);
		const std::string initial = c.title.substr(0, first);
		const float iw = fonts.page_header.measure(initial);
		r.text(fonts.page_header, initial, x + (w - iw) / 2, y + h / 2 + S(16), theme::BASE_CONTENT_MUTED);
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

// A quiet marker on saved titles, so membership is visible without opening the
// quick menu. The store is per profile and changes on every save.
void draw_membership(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float h) {
	const collections::Entry entry = collection_entry(c);
	const char *mark = collections::contains(collections::Kind::Library, entry) ? "Saved"
	                : collections::contains(collections::Kind::Favorites, entry) ? "Fav"
	                : collections::contains(collections::Kind::WatchLater, entry) ? "Later" : "";
	if (!*mark) return;
	ui::badge(r, fonts.body, mark, x + S(14), y + h - S(56), mix(theme::BASE_300, theme::BASE_100, 0.2f), theme::BASE_CONTENT);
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
	draw_membership(r, fonts, c, x, y, h);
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
	draw_membership(r, fonts, c, x, ty, h);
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
	t.meta_id = !c.meta_id.empty() ? c.meta_id : c.imdb_id;
	t.type = c.type;
	t.name = c.title;
	t.poster = c.poster;
	t.release_info = c.release_info;
	t.overview = c.overview;
	t.images = c.images;
	if (!c.backdrop.empty()) {
		t.images = c.backdrop;
		t.image_headers = c.backdrop_headers;
	} else if (t.images.empty() && !c.poster.empty()) {
		t.images.push_back(c.poster);
		t.image_headers = c.image_headers;
	} else {
		t.image_headers = c.image_headers;
	}
	t.play_best = play_best;
	// A card that comes from a server opens that server's own item, never a
	// lookup by title: the details page then loads this id and refuses any
	// other, so a title with the same name cannot open in its place. The first
	// server source is the one the card was built from.
	const CardSource *pinned = nullptr;
	for (const CardSource &source : c.sources) {
		if (!source.provider_id.empty() && !source.item_id.empty()) {
			pinned = &source;
			break;
		}
	}
	if (pinned) {
		t.season = pinned->season;
		t.episode = pinned->episode;
		t.provider_id = pinned->provider_id;
		t.item_id = pinned->item_id;
	} else if (!c.sources.empty()) {
		t.season = c.sources.front().season;
		t.episode = c.sources.front().episode;
		t.provider_id = c.sources.front().provider_id;
		t.item_id = c.sources.front().item_id;
	}
	platform::log("open card: card='%s' meta_id='%s' pinned=%s item='%s'", c.title.c_str(), t.meta_id.c_str(),
			pinned ? pinned->provider_id.c_str() : "none", t.item_id.c_str());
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
	const float screen_w = theme::canvas_w(), margin = S(40); // the focused card grows past its bounds
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)row.cards.size(); i++) {
			if ((pass == 0) == (row.cards[i].focus > 0.5f)) continue;
			const float cx = x + i * (l.card_w + l.gap) - row.scroll;
			if (cx > screen_w + margin || cx + l.card_w < -margin) continue; // off screen: don't load its art
			draw_card(r, fonts, row.cards[i], cx, y + l.cards_offset, l.card_w, l.card_h);
		}
	}
}
