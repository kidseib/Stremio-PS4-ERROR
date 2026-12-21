// Settings → About & Credits (1.8.2): who made Prism, on whose work it stands,
// what it is built with, under which licences, and where the source and the
// sanitized diagnostics live. Read-only: no network, no account, no requests.
#pragma once

#include "components.h"
#include "screen.h"

#include <string>
#include <vector>

class AboutScreen : public Screen {
public:
	AboutScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	struct Row {
		std::string label, value;
		bool heading = false;
	};
	Fonts &fonts_;
	Navigator &nav_;
	std::vector<Row> rows_;
	float scroll_ = 0;
	ui::Toast toast_;
};
