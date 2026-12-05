// Whole-chip windowing (1.9.1): the server screen used to stop drawing at the
// first chip that did not fit and never scrolled, so with many libraries the
// focused chip could sit off-screen with no visible focus. The helper owns both
// bounds, so these checks cover the decision the screen draws.
#include "../src/ui/chip_window.h"

#include "test.h"

#include <vector>

TEST(chip_window_keeps_rows_that_fit) {
	const std::vector<float> widths = { 100, 100, 100 };
	ui::ChipWindow w = ui::chip_window(widths, 10, 400, 0);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 2);
	w = ui::chip_window(widths, 10, 400, 2);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 2);
	w = ui::chip_window(widths, 10, 320, 2); // 100 + 10 + 100 + 10 + 100 exactly
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 2);
	// One pixel short: the first chip no longer fits beside the focused one.
	w = ui::chip_window(widths, 10, 319, 2);
	CHECK_EQ(w.first, 1);
	CHECK_EQ(w.last, 2);
}

TEST(chip_window_scrolls_to_the_focused_chip) {
	const std::vector<float> widths(10, 100.0f);
	// 350 usable: the focused chip plus two predecessors fit (100+110+110=320),
	// and the next chip to the right does not (430).
	ui::ChipWindow w = ui::chip_window(widths, 10, 350, 5);
	CHECK_EQ(w.first, 3);
	CHECK_EQ(w.last, 5);
	w = ui::chip_window(widths, 10, 350, 0);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 2); // 100+110+110=320, the fourth would need 430
	// A chip wider than the whole row still starts at itself rather than hiding.
	w = ui::chip_window(widths, 10, 90, 7);
	CHECK_EQ(w.first, 7);
	CHECK_EQ(w.last, 7);
	// Moving focus back exposes earlier chips again.
	w = ui::chip_window(widths, 10, 350, 3);
	CHECK_EQ(w.first, 1);
	CHECK_EQ(w.last, 3);
	// The last chip: nothing to the right, so the budget goes left.
	w = ui::chip_window(widths, 10, 350, 9);
	CHECK_EQ(w.first, 7);
	CHECK_EQ(w.last, 9);
}

TEST(chip_window_handles_empty_and_out_of_range_rows) {
	ui::ChipWindow w = ui::chip_window({}, 10, 300, 0);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 0);
	const std::vector<float> one = { 100 };
	w = ui::chip_window(one, 10, 300, 99);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 0);
	w = ui::chip_window(one, 10, 300, -3);
	CHECK_EQ(w.first, 0);
	CHECK_EQ(w.last, 0);
}
