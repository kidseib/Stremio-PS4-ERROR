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

private:
	Fonts &fonts_;
	Navigator &nav_;
	// 0: the Stremio QR flow (passive). 1: connect a media server instead, which
	// is the way in for someone who has no Stremio account at all.
	int choice_ = 0;
};
