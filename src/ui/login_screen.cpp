#include "login_screen.h"

#include "../core/stremio.h"
#include "../net/images.h"
#include "components.h"
#include "connected_services_screen.h"
#include "../platform/platform.h"
#include "theme.h"

#include <cstring>

using theme::S;

LoginScreen::LoginScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	stremio().start_link_login();
}

LoginScreen::~LoginScreen() {
	stremio().stop_link_login();
}

void LoginScreen::update(double, uint32_t pressed) {
	if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) choice_ = choice_ == 0 ? 1 : 0;
	if ((pressed & platform::BUTTON_ACCEPT) && choice_ == 1) {
		nav_.push(std::unique_ptr<Screen>(new ConnectedServicesScreen(fonts_, nav_)));
	}
}

void LoginScreen::draw(Renderer &r) {
	const LinkLogin &link = stremio().link();
	const float W = 1920, H = 1080;

	// QR code on a white panel (QR codes need a light quiet zone). Drawn at
	// its native pixel size so the modules stay crisp.
	const float qr = 396, pad = S(24);
	const float panel = qr + 2 * pad;
	const float panel_x = W - 240 - panel, panel_y = (H - panel) / 2;
	r.rounded_rect(panel_x, panel_y, panel, panel, theme::radius_box(), rgb(0xFFFFFF));
	const Texture &code = images::get(link.qr_url);
	if (code.valid()) {
		r.image_cover(code, panel_x + pad, panel_y + pad, qr, qr);
	} else {
		const std::string waiting = "Loading QR code\xE2\x80\xA6";
		r.text(fonts_.body, waiting, panel_x + (panel - fonts_.body.measure(waiting)) / 2, panel_y + panel / 2,
				theme::BASE_100);
	}

	// Instructions on the left.
	const float x = 240;
	float y = panel_y + S(60);
	r.text(fonts_.page_header, "Stremio", x, y, theme::BASE_CONTENT);
	y += S(70);
	r.text(fonts_.section, "Sign in with your phone", x, y, theme::BASE_CONTENT);
	y += S(56);
	r.text(fonts_.body, "Scan the QR code, or open this link on any device:", x, y, theme::BASE_CONTENT_MUTED);
	y += S(64);
	std::string shown = link.link;
	for (const char *scheme : { "https://", "http://" }) {
		if (shown.rfind(scheme, 0) == 0) shown = shown.substr(strlen(scheme));
	}
	r.text(fonts_.page_header, shown.empty() ? "\xE2\x80\xA6" : shown, x, y, theme::BASE_CONTENT);
	y += S(64);
	r.text(fonts_.body, link.status, x, y, link.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);

	// A way in without Stremio: Prism can browse a Jellyfin server on its own.
	const float by = panel_y + panel + S(54);
	const float bw = S(620), bh = S(84);
	if (choice_ == 1) ui::begin_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f, 1.03f);
	r.rounded_rect(x, by, bw, bh, theme::radius_field(),
			choice_ == 1 ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
	r.text(fonts_.card_title, "Connect a media server", x + S(28), by + bh / 2 + S(9), theme::BASE_CONTENT);
	r.text(fonts_.small, "Jellyfin, without a Stremio account", x + S(28), by + bh / 2 - S(20),
			theme::BASE_CONTENT_MUTED);
	if (choice_ == 1) ui::end_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f);

	const std::vector<ui::Hint> hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Select" } };
	ui::hints(r, fonts_.small, hints, x, 1080 - S(46));
}
