// Settings > Display & Screensaver (1.8.6).
//
// 1.9.13: the first row is the Interface scale slider. The whole app can be set
// from 75% to 200% in steps of 5, or Auto, which is the size earlier builds
// used. The change is applied in the frame it is made, so the owner sees the
// result while dragging, and it is saved in the active profile's settings.
//
// 1.9.14: the body scrolls. At 200% in a 900x560 window the slider block and
// the six screensaver rows are taller than the window, so the rows move under
// the header instead of being drawn over the footer.
#pragma once

#include "screensaver.h"
#include "screen.h"

#include <string>
#include <vector>

class DisplaySettingsScreen final : public Screen {
public:
	DisplaySettingsScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_down(int target, float x, float y) override;
	void mouse_drag(int target, float x, float y) override;
	void mouse_up(int target, float x, float y) override;
	void mouse_wheel(float delta) override;
#endif

private:
	enum Row { SCALE, MODE, TIMEOUT, BRIGHTNESS, SPEED, CLOCK, ON_PAUSE, ROWS };
	// The Auto chip is its own click target beside the track.
	static const int TARGET_AUTO = 90;
	void change(int direction);
	std::string value(int row) const;
	// One step of the slider, from the position the current value sits on.
	void step_scale(int steps);
	// Applies a percent (0 = Auto) at once: sizes, fonts, then this profile.
	// `persist` false keeps the write for mouse_up, so a drag saves once.
	void apply_scale(int percent, bool persist = true);
	// Writes the current scale to this profile and updates the status line.
	void save_scale();
	// The percent the pointer is over on the track, using the geometry the
	// draw last recorded (frozen while a drag is in progress).
	int percent_at(float x) const;
	std::string scale_text() const;

	Fonts &fonts_;
	Navigator &nav_;
	screensaver::Settings settings_;
	std::vector<float> focus_;
	int selected_ = 0;
	std::string status_;
	// Track geometry in canvas pixels, recorded by draw().
	float track_x_ = 0, track_w_ = 1, track_y_ = 0;
	bool dragging_ = false;
	bool save_pending_ = false; // dragged scale not written to the profile yet
	float drag_x_ = 0, drag_w_ = 1;
	// The body scrolls when the scale makes it taller than the window.
	float scroll_ = 0;
	float wheel_hold_ = 0; // seconds the wheel keeps the view where it put it
};
