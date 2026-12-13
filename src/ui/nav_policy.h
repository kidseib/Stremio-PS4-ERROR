// One Back / Circle / B policy for every screen.
//
// The remote is the only pointer on a TV, so Back has to mean exactly one
// thing at a time. Every screen resolves Back through this policy instead of
// inventing its own behaviour, in this order:
//
//   1. The rail already has focus        -> nothing. Never quit, never bounce.
//   2. A transient layer is open         -> dismiss that layer only.
//   3. A pushed screen (details, streams,
//      a sub-settings page)              -> pop one level.
//   4. Focus is inside the page content  -> hand focus to the rail, keeping
//                                           the page's selection and scroll.
//
// Rule 4 is the 1.5.0 fix: Back from deep in Home, Discover, Search, Library
// or main Settings expands the rail, and returning to the content restores the
// same card, row and scroll position.
#pragma once

#include <algorithm>

namespace nav {

enum class OnBack {
	Ignore,    // stay where you are (the rail, or nothing left to close)
	Dismiss,   // close the transient layer only
	Pop,       // pop one pushed screen
	FocusRail, // hand focus to the rail, keeping content state
};

struct Context {
	bool rail_focused = false;  // the rail already has the focus
	bool overlay_open = false;  // filter menu, keyboard text entry, confirmation
	bool nested_screen = false; // this screen was pushed on top of a parent
};

inline OnBack policy(const Context &c) {
	if (c.rail_focused) return OnBack::Ignore;
	if (c.overlay_open) return OnBack::Dismiss;
	if (c.nested_screen) return OnBack::Pop;
	return OnBack::FocusRail;
}

// Shorthand: Back moves focus into the rail. Screens consume the press only
// when this is true, so one press can never both dismiss and navigate.
inline bool focuses_rail(const Context &c) { return policy(c) == OnBack::FocusRail; }

// One move in any list: a column, a row, a menu. The result is always a real
// index, so an empty list keeps 0 and never hands -1 to Select. `std::min(count
// - 1, selected + 1)` alone returns -1 when the list is empty, and a filter
// column or an audio track list can be empty while it still has the focus.
inline int list_move(int count, int selected, int step) {
	if (count <= 0) return 0;
	return std::clamp(selected + step, 0, count - 1);
}

// A selection that Select may act on.
inline bool list_valid(int count, int selected) { return selected >= 0 && selected < count; }

} // namespace nav
