#include "login_screen.h"

#include "../core/stremio.h"
#include "../net/images.h"
#include "../providers/connection_store.h"
#include "components.h"
#include "connected_services_screen.h"
#include "home_screen.h"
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

bool LoginScreen::can_continue() const {
	for (const providers::Connection &connection : providers::store().all()) {
		if (connection.enabled) return true;
	}
	return false;
}

void LoginScreen::update(double, uint32_t pressed) {
	const int last = can_continue() ? 2 : 1;
	if (choice_ > last) choice_ = 0;
	if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) {
		const int step = (pressed & platform::BUTTON_DOWN) ? 1 : last;
		choice_ = (choice_ + step) % (last + 1);
	}
	if (pressed & platform::BUTTON_ACCEPT) {
		if (choice_ == 1) {
			nav_.push(std::unique_ptr<Screen>(new ConnectedServicesScreen(fonts_, nav_)));
		} else if (choice_ == 2 && can_continue()) {
			nav_.replace_root(std::unique_ptr<Screen>(new HomeScreen(fonts_, nav_)));
		}
	}
}

#if !defined(STREMIO_PS4)
// The pointer picks one of the two buttons and runs it, exactly as Select does.
void LoginScreen::mouse_hover(int target) {
	const int last = can_continue() ? 2 : 1;
	if (target >= 1 && target <= last) choice_ = target;
}

bool LoginScreen::mouse_click(int target) {
	const int last = can_continue() ? 2 : 1;
	if (target < 1 || target > last) return false;
	choice_ = target;
	if (target == 1) {
		nav_.push(std::unique_ptr<Screen>(new ConnectedServicesScreen(fonts_, nav_)));
	} else if (target == 2 && can_continue()) {
		nav_.replace_root(std::unique_ptr<Screen>(new HomeScreen(fonts_, nav_)));
	}
	return false; // the action already ran; do not also send Select
}

void LoginScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	const int last = can_continue() ? 2 : 1;
	choice_ = (choice_ + (delta > 0 ? last : 1)) % (last + 1);
}
#endif

void LoginScreen::draw(Renderer &r) {
	const LinkLogin &link = stremio().link();
	const float W = theme::canvas_w(), H = theme::canvas_h();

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
	const float bw = S(620), bh = S(84);
	const float gap = S(16);
	float by = panel_y + panel + S(54);
	auto button = [&](int choice, const char *title, const char *subtitle) {
		if (choice_ == choice) ui::begin_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f, 1.03f);
		r.rounded_rect(x, by, bw, bh, theme::radius_field(),
				choice_ == choice ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
		r.text(fonts_.card_title, title, x + S(28), by + bh / 2 + S(9), theme::BASE_CONTENT);
		r.text(fonts_.small, subtitle, x + S(28), by + bh / 2 - S(20), theme::BASE_CONTENT_MUTED);
		if (choice_ == choice) ui::end_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(choice, x, by, bw, bh);
#endif
		by += bh + gap;
	};
	button(1, "Connect a media server", "Jellyfin, Emby or Plex, without a Stremio account");
	if (can_continue()) {
		button(2, "Continue to Prism", "Your connected services are ready");
	}

	const std::vector<ui::Hint> hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Select" } };
	ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
}
