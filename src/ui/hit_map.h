// One rule for what a point in the window points at.
//
// The side rail, the tab rows and the filter chips are laid out from the window
// and the interface scale, so their boxes are computed here and nowhere else.
// A screen's draw() registers the same rectangle this file returns, and the unit
// test checks that rectangle, so a click can never belong to a different row than
// the one drawn under it. Nothing here reads Stremio, the provider store or the
// screen; it is arithmetic on the canvas, so it is testable with no window.
#pragma once

#include "theme.h"

#include <algorithm>

namespace ui {

// Rail row ids: every row of the side rail is MOUSE_RAIL_BASE + index, and the
// profile card at the foot is the id after the last row. The hint chips start
// well above this range (components.h: MOUSE_HINTS), so the two cannot clash.
constexpr int MOUSE_RAIL_BASE = 900000;
constexpr int MOUSE_RAIL_MAX = 64;

// The rail's width rules. It grows with the interface scale but never takes
// more than about a fifth of the window, or a 900-wide window at 200% would
// leave no room for the page and its labels would be cut.
inline float rail_collapsed_w() { return std::min(theme::S(92), theme::canvas_w() * 0.11f); }
inline float rail_w() { return std::min(theme::S(208), theme::canvas_w() * 0.22f); }
inline float rail_expanded_w() { return std::min(theme::S(252), theme::canvas_w() * 0.27f); }

// Where the rows start and how they step. The height of a row is `item_h`, and
// the small gap to the next row belongs to the row above it, so a click in that
// gap is still a click on a row and never falls through the rail.
inline float rail_items_top() { return theme::S(178); }
inline float rail_item_h() { return theme::S(62); }
inline float rail_item_pitch() { return rail_item_h() + theme::S(4); }
// The profile card at the foot of the rail, and the last y a row may reach.
inline float rail_profile_top() { return theme::canvas_h() - theme::S(44) - theme::S(86); }
inline float rail_limit() { return rail_profile_top() - theme::S(18) - theme::S(42); }
// The CONNECTED break, drawn before the first service row.
inline float rail_break_gap() { return theme::S(52); }

struct RailGrid {
	float top = 0, pitch = 0, h = 0, break_gap = 0;
	int offset = 0;    // first row drawn when the list is longer than the window
	int break_at = -1; // first service row, or -1 when there is no service
};

inline float rail_row_y(const RailGrid &g, int index) {
	return g.top + (float)(index - g.offset) * g.pitch +
			(g.break_at >= 0 && index >= g.break_at ? g.break_gap : 0.0f);
}

// How many rows fit above the profile card. The rail scrolls instead of running
// under it, so this is also the number of rows on screen at once. It is at
// least one, and never more than the room allows: at 200% in a 900x560 window
// that is two rows, not four rows drawn over the profile card.
inline int rail_capacity(float top, float limit, float pitch) {
	const int n = (int)((limit - top) / std::max(1.0f, pitch));
	return std::max(1, n);
}

// The row a point is in, or -1. `first` and `count` are the rows really on
// screen, so a row scrolled out of view never answers for a point.
inline int rail_row_at(const RailGrid &g, float y, int first, int count) {
	if (count <= 0) return -1;
	for (int i = first; i < first + count; i++) {
		const float top = rail_row_y(g, i);
		if (y >= top && y < top + g.pitch) return i;
	}
	return -1;
}

inline int rail_id(int index) { return MOUSE_RAIL_BASE + index; }
inline int rail_index_of(int id) {
	if (id < MOUSE_RAIL_BASE || id >= MOUSE_RAIL_BASE + MOUSE_RAIL_MAX) return -1;
	return id - MOUSE_RAIL_BASE;
}

// A chip in a tab row or a filter row: `n` chips at `lefts` with `widths`, in
// one band `h` high from `top`. The gap between two chips belongs to neither,
// which is what stops both neighbours from answering one click.
inline int chip_at(float x, float y, const float *lefts, const float *widths, int n, float top, float h) {
	if (n <= 0 || y < top || y >= top + h) return -1;
	for (int i = 0; i < n; i++) {
		if (x >= lefts[i] && x < lefts[i] + widths[i]) return i;
	}
	return -1;
}

} // namespace ui
