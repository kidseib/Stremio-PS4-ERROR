// Whole-chip horizontal windowing for a row that holds more chips than fit.
// A focused chip must never scroll off its row, and a half-drawn pill reads as
// a clipping bug, so the window always starts and ends on a chip boundary.
// Pure geometry: no renderer, so the unit tests can cover the edge cases.
#pragma once

#include <algorithm>
#include <vector>

namespace ui {

// Index of the first chip to draw. `widths` are the chip widths in row order,
// `gap` the space between neighbours, `avail` the usable width and `focused`
// the index that must stay fully visible. The window grows leftwards from the
// focused chip while the preceding chip still fits, so a scrolled row shows as
// many earlier chips as possible and the focused one is never clipped.
inline int chip_window(const std::vector<float> &widths, float gap, float avail, int focused) {
	const int count = (int)widths.size();
	if (count <= 0) return 0;
	focused = std::clamp(focused, 0, count - 1);
	float used = widths[focused];
	if (used > avail) return focused; // wider than the row: draw it from its start
	int first = focused;
	while (first > 0) {
		const float next = used + gap + widths[first - 1];
		if (next > avail) break;
		used = next;
		first--;
	}
	return first;
}

} // namespace ui
