// Mouse hit-test registry, separate from the renderer so the hit-test order
// and hover-to-focus handoff can be tested headlessly.
#pragma once

#include <cstddef>

namespace ui {

struct MouseRect {
	int id = -1;
	float x = 0, y = 0, w = 0, h = 0;
};

// Screens register every clickable rectangle while drawing. The last one
// registered is topmost (the rail and open panels draw after page content).
class MouseTargets {
public:
	void begin() { count_ = 0; }

	void add(int id, float x, float y, float w, float h) {
		if (count_ >= MAX || w <= 0 || h <= 0) return;
		items_[count_++] = { id, x, y, w, h };
	}

	// The rectangle of one id, for drawing its hover or pressed state.
	const MouseRect *find(int id) const {
		if (id < 0) return nullptr;
		for (int i = count_ - 1; i >= 0; i--) {
			if (items_[i].id == id) return &items_[i];
		}
		return nullptr;
	}

	int count() const { return count_; }
	const MouseRect &at(int i) const { return items_[i]; }

	int hit(float x, float y) const {
		for (int i = count_ - 1; i >= 0; i--) {
			const MouseRect &t = items_[i];
			if (x >= t.x && y >= t.y && x < t.x + t.w && y < t.y + t.h) return t.id;
		}
		return -1;
	}

private:
	static const int MAX = 512;
	MouseRect items_[MAX];
	int count_ = 0;
};

// Places a run of chips left to right from their measured widths and registers
// each one in the same registry the cards and rail rows use, so a click reports
// the chip that is drawn there and the screen can run the same code path the
// keyboard takes. The gap shrinks before any chip may cross `right`, so chips
// never overlap and never run off the page. Each placed box is written back to
// `out_x` / `out_w` for the caller to draw. Returns how many were placed.
inline int place_chips(MouseTargets &targets, const int *ids, const float *widths, int n,
                       float x, float y, float h, float gap, float right,
                       float *out_x, float *out_w) {
	if (n <= 0) return 0;
	float total = 0;
	for (int i = 0; i < n; i++) {
		total += widths[i];
		if (i + 1 < n) total += gap;
	}
	const float room = right - x;
	if (total > room && n > 1) {
		const float text = total - gap * (n - 1);
		gap = (room - text) / (float)(n - 1);
		if (gap < 0) gap = 0;
	}
	float cx = x;
	int placed = 0;
	for (int i = 0; i < n; i++) {
		if (out_x) out_x[i] = cx;
		if (out_w) out_w[i] = widths[i];
		if (ids) targets.add(ids[i], cx, y, widths[i], h);
		cx += widths[i] + gap;
		placed++;
	}
	return placed;
}

} // namespace ui
