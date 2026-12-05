// Whole-chip windowing (1.9.1): the server screen used to stop drawing at the
// first chip that did not fit and never scrolled, so with many libraries the
// focused chip could sit off-screen with no visible focus.
#include "../src/ui/chip_window.h"

#include "test.h"

#include <vector>

TEST(chip_window_keeps_rows_that_fit) {
	const std::vector<float> widths = { 100, 100, 100 };
	CHECK_EQ(ui::chip_window(widths, 10, 400, 0), 0);
	CHECK_EQ(ui::chip_window(widths, 10, 400, 2), 0);
	CHECK_EQ(ui::chip_window(widths, 10, 320, 2), 0); // 100 + 10 + 100 + 10 + 100 exactly
}

TEST(chip_window_scrolls_to_the_focused_chip) {
	const std::vector<float> widths(10, 100.0f);
	// 350 usable: the focused chip plus two predecessors fit (100+110+110=320).
	CHECK_EQ(ui::chip_window(widths, 10, 350, 5), 3);
	CHECK_EQ(ui::chip_window(widths, 10, 350, 0), 0);
	// A chip wider than the whole row still starts at itself rather than hiding.
	CHECK_EQ(ui::chip_window(widths, 10, 90, 7), 7);
	// Moving focus back exposes earlier chips again.
	CHECK_EQ(ui::chip_window(widths, 10, 350, 3), 1);
}

TEST(chip_window_handles_empty_and_out_of_range_rows) {
	CHECK_EQ(ui::chip_window({}, 10, 300, 0), 0);
	const std::vector<float> one = { 100 };
	CHECK_EQ(ui::chip_window(one, 10, 300, 99), 0);
	CHECK_EQ(ui::chip_window(one, 10, 300, -3), 0);
}
