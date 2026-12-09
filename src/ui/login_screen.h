// Sign-in with a QR code / short link (no typing on a TV): stremio-core's
// link flow. Approving on another device signs the PS4 in.
#pragma once

#include "screen.h"

class LoginScreen : public Screen {
public:
	LoginScreen(Fonts &fonts, Navigator &nav);
	~LoginScreen() override;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	// True once at least one enabled native connection exists: Prism can then be
	// entered without Stremio, and adding a server must not trap the user here.
	bool can_continue() const;

	Fonts &fonts_;
	Navigator &nav_;
	// 0: the Stremio QR flow (passive). 1: connect a media server instead, which
	// is the way in for someone who has no Stremio account at all. 2 (when a
	// server exists): continue into Home without Stremio.
	int choice_ = 0;
};
