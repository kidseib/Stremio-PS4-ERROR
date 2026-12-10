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

} // namespace ui
