// Title cards (landscape artwork, title, subtitle, progress, badge) and the
// rows of them used by Home and Search, plus opening a card's details.
#pragma once

#include "../core/collections.h"
#include "../core/models.h"
#include "components.h"
#include "screen.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

struct BoardRow;

// Where one card can be played. A merged title keeps every confident source:
// Stremio (empty provider_id, routed through its details/meta ids) and each
// Jellyfin connection that has the item (routed to that server only).
struct CardSource {
	std::string provider_id; // "" = Stremio
	std::string item_id;     // provider item id
	std::string label;       // server name, or "Stremio"
	std::string meta_id, video_id, type; // Stremio routing
	// For a server source, the series and episode this card is about. A merged
	// show card lists the series as its server source, so without these the play
	// path would ask the server to stream the series itself.
	std::string series_id, series_name;
	int season = -1, episode = -1;
	std::string rating;      // certification the server reported for this copy
	std::string library_id;  // library this copy came from (re-checked at play time)
	int64_t resume_ticks = 0;
};

struct Card {
	std::string title, subtitle, badge;
	float progress = 0;              // 0..1, 0 = no bar
	std::vector<std::string> images; // artwork URLs, best first
	std::vector<std::string> image_headers; // sent with artwork requests (provider tokens)
	std::vector<std::string> backdrop; // wide artwork for the Home panel
	std::vector<std::string> backdrop_headers; // auth for that server's backdrop
	std::string meta_id, type;       // what the card opens
	std::string imdb_id;             // the id the shared resolver matches on, when known
	// Sources that can play this card (the unified shelf). Empty for an
	// ordinary Stremio catalog card, which opens its details page instead.
	std::vector<CardSource> sources;
	std::string poster, release_info;
	std::string overview; // synopsis from the source, when it reported one
	std::string age_rating; // the source's certification, when it reported one
	std::string library_id; // native library provenance, when the source reported one
	float focus = 0;                 // animated 0..1

	static Card from_meta(const MetaItem &m);
};

// The generated placeholder: the title's initials on a coloured tile whose
// colour is stable for that title (net/artwork.h). Never a black box and never
// a broken picture; it also fills the card while its picture downloads.
void draw_title_tile(Renderer &r, Fonts &fonts, const std::string &title, float x, float y, float w, float h);

// Draws `c` at (x, y), w x h, scaled up and ringed by its focus.
void draw_card(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h);

// Poster card (Library): portrait artwork with the progress bar and badge on
// it, and the title and subtitle in poster_caption_h() below it (over the
// artwork they'd clash with the title printed on most posters).
inline float poster_caption_h() { return theme::S(84); }
// Compact caption (title, then the episode line in small type) for Home's
// denser rows.
inline float poster_tile_caption_h() { return theme::S(74); }
void draw_poster(Renderer &r, Fonts &fonts, const Card &c, float x, float y, float w, float h, bool compact = false);

// The poster grid of Library and Discover, between the screen margins. The
// rail can collapse to an icon strip (1.7.0), so the grid asks the rail for its
// current width every frame instead of assuming 208px: the columns, poster
// size and right edge all follow the real content bounds.
namespace tabs { // declared here, defined in tab_bar.h (avoids an include cycle)
float content_left();
float content_right();
} // namespace tabs

namespace poster_grid {
inline float gap() { return theme::S(28); }
inline float row_gap() { return theme::S(20); }
inline float area_w() { return tabs::content_right() - tabs::content_left(); }
// The cards follow the interface scale: a poster is at least 150 units wide,
// so a larger scale means fewer, bigger cards, and a small window means one
// whole card rather than five cut ones. The grid is centred in the content
// area, so the leftover pixels sit on both sides.
inline theme::Grid grid() { return theme::grid(area_w(), theme::S(150), gap(), theme::S(420)); }
inline int columns() { return grid().columns; }
inline float card_w() { return grid().card_w; }
inline float card_h() { return card_w() * 1.5f; } // posters are 2:3
inline float cell_h() { return card_h() + poster_caption_h(); }
inline float pitch() { return cell_h() + row_gap(); }
// Left edge of the centred grid.
inline float left() { return tabs::content_left() + (area_w() - grid().used) / 2; }
} // namespace poster_grid

// A content type as a filter label: "movie" -> "Movies", "anime" -> "Anime".
std::string type_label(const std::string &type);

// The Prism-owned collection record for a card. A merged card has no single
// provider, so it is identified by its Stremio meta id; a server-only card by
// the one server copy that made it.
collections::Entry collection_entry(const Card &c);

// The same actions and behaviour on every screen that shows cards.
namespace card_actions {
std::vector<ui::QuickMenu::Item> menu(const Card &c);
// Runs an action and returns a message to show, or "" when the action navigated.
std::string run(ui::QuickMenu::Action action, const Card &c, Fonts &fonts, Navigator &nav);
}

// Pushes the details screen for `c`. `play_best` asks it to start the
// highest-ranked compatible source as soon as the add-ons answer.
void open_details(const Card &c, Fonts &fonts, Navigator &nav, bool play_best = false);

// A titled, horizontally scrolling row of cards; without cards it shows a
// status line instead (loading, error).
struct CardRow {
	std::string title, status, key;
	int revision = 0;
	bool status_is_error = false;
	std::vector<Card> cards;
	int selected = 0;
	float scroll = 0; // animated x offset

	// Row for an add-on catalog. False if there's nothing to show.
	static bool from_board(const BoardRow &b, const std::string &loading, const std::string &error_prefix, CardRow &out);
};

// Geometry of a row of cards.
struct CardRowLayout {
	float card_w, card_h, gap;
	float cards_offset; // title top -> cards top
	float height;       // with cards
	float status_height; // without cards
};

// Index of the next row with cards after `from` in direction `step`, or -1.
int next_row_with_cards(const std::vector<CardRow> &rows, int from, int step);
// Keeps the selection, scroll and focus animation of rows (by identity) that
// existed before a rebuild.
void carry_over(std::vector<CardRow> &rows, const std::vector<CardRow> &old);
void carry_over(CardRow &row, const CardRow &old);
float row_height(const CardRow &row, const CardRowLayout &l);
// Animates card focus (`focused` = this row has the focus) and the scroll
// that keeps the selected card in a `view` px wide window.
void update_row(CardRow &row, bool focused, const CardRowLayout &l, float view, double dt);
// Title and cards (or the status line) at (x, y), `view` px wide; the focused
// card is drawn last so it overlaps its neighbours.
void draw_row(Renderer &r, Fonts &fonts, const CardRow &row, const CardRowLayout &l, float x, float y, float view);
