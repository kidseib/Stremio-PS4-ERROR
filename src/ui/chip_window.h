// Whole-chip horizontal windowing for a row that holds more chips than fit.
// A focused chip must never scroll off its row, and a half-drawn pill reads as
// a clipping bug, so the window always starts and ends on a chip boundary.
// The helper owns both bounds: a screen only iterates first..last, so its draw
// loop cannot drift from the decision or re-implement the width arithmetic.
// Pure geometry: no renderer, so the unit tests cover the edge cases.
#pragma once

#include <algorithm>
#include <vector>

namespace ui {

struct ChipWindow {
	int first = 0;
	int last = 0; // inclusive; equal to first when only the focused chip fits
};

// `widths` are the chip widths in row order, `gap` the space between
// neighbours, `avail` the usable width and `focused` the index that must stay
// fully visible. The window starts at the focused chip and grows leftwards
// first (so a scrolled row shows as many earlier chips as possible), then
// rightwards with whatever budget remains.
inline ChipWindow chip_window(const std::vector<float> &widths, float gap, float avail, int focused) {
	ChipWindow window;
	const int count = (int)widths.size();
	if (count <= 0) return window;
	focused = std::clamp(focused, 0, count - 1);
	float used = widths[focused];
	int first = focused;
	while (first > 0 && used + gap + widths[first - 1] <= avail) {
		used += gap + widths[first - 1];
		first--;
	}
	int last = focused;
	while (last + 1 < count && used + gap + widths[last + 1] <= avail) {
		used += gap + widths[last + 1];
		last++;
	}
	window.first = first;
	window.last = last;
	return window;
}

} // namespace ui
