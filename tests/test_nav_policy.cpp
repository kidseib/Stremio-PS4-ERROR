// The Back / Circle / B policy every screen shares (src/ui/nav_policy.h).
#include "../src/ui/nav_policy.h"
#include "test.h"

namespace {
nav::Context ctx(bool rail, bool overlay = false, bool nested = false) {
	nav::Context c;
	c.rail_focused = rail;
	c.overlay_open = overlay;
	c.nested_screen = nested;
	return c;
}
} // namespace

TEST(nav_back_from_home_content_focuses_rail) {
	// Home/Discover/Search/Library/main Settings content: focus the rail.
	CHECK(nav::policy(ctx(false)) == nav::OnBack::FocusRail);
	CHECK(nav::focuses_rail(ctx(false)));
}

TEST(nav_back_on_rail_is_inert) {
	// Already on the rail: no quit, no bounce, no state reset.
	CHECK(nav::policy(ctx(true)) == nav::OnBack::Ignore);
	CHECK(!nav::focuses_rail(ctx(true)));
	// Even with a layer above it, a focused rail takes no action.
	CHECK(nav::policy(ctx(true, true)) == nav::OnBack::Ignore);
	CHECK(nav::policy(ctx(true, false, true)) == nav::OnBack::Ignore);
}

TEST(nav_back_dismisses_only_the_top_layer) {
	// A filter menu or confirmation closes first, even on a pushed screen.
	CHECK(nav::policy(ctx(false, true)) == nav::OnBack::Dismiss);
	CHECK(nav::policy(ctx(false, true, true)) == nav::OnBack::Dismiss);
}

TEST(nav_back_pops_one_nested_level) {
	CHECK(nav::policy(ctx(false, false, true)) == nav::OnBack::Pop);
}

TEST(nav_back_order_is_stable) {
	// rail > overlay > nested > content. One press never does two things.
	const nav::OnBack order[] = {
		nav::policy(ctx(true, true, true)),
		nav::policy(ctx(false, true, true)),
		nav::policy(ctx(false, false, true)),
		nav::policy(ctx(false, false, false)),
	};
	CHECK(order[0] == nav::OnBack::Ignore);
	CHECK(order[1] == nav::OnBack::Dismiss);
	CHECK(order[2] == nav::OnBack::Pop);
	CHECK(order[3] == nav::OnBack::FocusRail);
}

TEST(nav_list_move_stays_inside_the_list) {
	// 2.0.8: a move never leaves the list, at either end or by any step.
	CHECK(nav::list_move(5, 0, +1) == 1);
	CHECK(nav::list_move(5, 4, +1) == 4);
	CHECK(nav::list_move(5, 0, -1) == 0);
	CHECK(nav::list_move(5, 3, -2) == 1);
	CHECK(nav::list_move(1, 0, +1) == 0);
}

TEST(nav_empty_list_never_selects_index_minus_one) {
	// The fault this covers: an empty filter column or audio list, Down, then
	// Select. `min(count - 1, selected + 1)` left -1, and Select read row -1.
	CHECK(nav::list_move(0, 0, +1) == 0);
	CHECK(nav::list_move(0, -1, +1) == 0);
	CHECK(nav::list_move(0, 0, -1) == 0);
	CHECK(!nav::list_valid(0, -1));
	CHECK(!nav::list_valid(0, 0));
	CHECK(nav::list_valid(1, 0));
	CHECK(!nav::list_valid(5, 5));
}
