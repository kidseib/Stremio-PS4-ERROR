// Sign-in with a QR code / short link (no typing on a TV): stremio-core's
// link flow. Approving on another device signs this PC in. On Windows the link
// can also be opened in the browser or copied, so it never has to be typed.
#pragma once

#include "components.h"
#include "screen.h"

class LoginScreen : public Screen {
public:
	LoginScreen(Fonts &fonts, Navigator &nav);
	~LoginScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	// One row the owner can choose. Open and Copy need a link; Retry replaces
	// them while there is none.
	enum Action { ACT_OPEN = 1, ACT_COPY, ACT_SERVER, ACT_CONTINUE, ACT_RETRY };

	bool available(int action) const;
	int next(int from, int dir) const;
	void perform(int action);
	void note(const std::string &text, bool error = false);

	// True once at least one enabled native connection exists: Prism can then be
	// entered without Stremio, and adding a server must not trap the user here.
	bool can_continue() const;

	Fonts &fonts_;
	Navigator &nav_;
	ui::Toast toast_;
	int choice_ = ACT_OPEN;
};
