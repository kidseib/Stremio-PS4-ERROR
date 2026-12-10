// Settings > Display & Screensaver (1.8.6).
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
	void mouse_wheel(float delta) override;
#endif

private:
	enum Row { MODE, TIMEOUT, BRIGHTNESS, SPEED, CLOCK, ON_PAUSE, ROWS };
	void change(int direction);
	std::string value(int row) const;

	Fonts &fonts_;
	Navigator &nav_;
	screensaver::Settings settings_;
	std::vector<float> focus_;
	int selected_ = 0;
	std::string status_;
};
