#include "login_screen.h"

#include "../core/stremio.h"
#include "../net/images.h"
#include "../providers/connection_store.h"
#include "components.h"
#include "connected_services_screen.h"
#include "home_screen.h"
#include "../platform/platform.h"
#include "theme.h"

#include <vector>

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

bool LoginScreen::available(int action) const {
	const LinkLogin &link = stremio().link();
	const bool ready = !link.link.empty();
	switch (action) {
		case ACT_OPEN:
		case ACT_COPY:
#if defined(STREMIO_PS4)
			return false; // no browser and no clipboard on the console
#else
			return ready;
#endif
		case ACT_SERVER: return true;
		case ACT_CONTINUE: return can_continue();
		case ACT_RETRY: return !ready;
	}
	return false;
}

int LoginScreen::next(int from, int dir) const {
	const int all[] = { ACT_OPEN, ACT_COPY, ACT_SERVER, ACT_CONTINUE, ACT_RETRY };
	const int count = (int)(sizeof(all) / sizeof(all[0]));
	int at = 0;
	for (int i = 0; i < count; i++) {
		if (all[i] == from) at = i;
	}
	for (int step = 1; step <= count; step++) {
		const int index = ((at + dir * step) % count + count) % count;
		if (available(all[index])) return all[index];
	}
	return from;
}

void LoginScreen::note(const std::string &text, bool error) {
	toast_.show(text, error);
	platform::log("login: %s", text.c_str());
}

void LoginScreen::perform(int action) {
	const LinkLogin &link = stremio().link();
	switch (action) {
		case ACT_OPEN:
			// The default browser, the same way any other program opens a link.
			if (platform::open_url(link.link)) {
				note("Opened the sign-in page in your browser. Approve the code there.", false);
			} else {
				note("The browser did not start. Use Copy link, then paste the address into a browser.", true);
			}
			break;
		case ACT_COPY:
			if (platform::copy_text(link.link)) {
				note("Link copied. Paste it into any browser on any device.", false);
			} else {
				note("Could not copy the link. The address is on screen; type it into a browser.", true);
			}
			break;
		case ACT_SERVER:
			nav_.push(std::unique_ptr<Screen>(new ConnectedServicesScreen(fonts_, nav_)));
			break;
		case ACT_CONTINUE:
			if (can_continue()) nav_.replace_root(std::unique_ptr<Screen>(new HomeScreen(fonts_, nav_)));
			break;
		case ACT_RETRY:
			stremio().start_link_login();
			note("Asking Stremio for a new sign-in link\xE2\x80\xA6", false);
			break;
	}
}

#if !defined(STREMIO_PS4)
void LoginScreen::mouse_hover(int target) {
	if (available(target)) choice_ = target;
}

bool LoginScreen::mouse_click(int target) {
	if (!available(target)) return false;
	choice_ = target;
	perform(target);
	return false; // the action already ran; do not also send Select
}

void LoginScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	choice_ = next(choice_, delta > 0 ? -1 : 1);
}
#endif

void LoginScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (!available(choice_)) choice_ = next(choice_, 1);
	if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) {
		choice_ = next(choice_, (pressed & platform::BUTTON_DOWN) ? 1 : -1);
	}
	if (pressed & platform::BUTTON_SQUARE) {
		// Square copies the link from anywhere on this screen: the fastest way
		// to move a long address to another device.
		if (available(ACT_COPY)) {
			choice_ = ACT_COPY;
			perform(ACT_COPY);
		}
	}
	if (pressed & platform::BUTTON_ACCEPT) perform(choice_);
}

void LoginScreen::draw(Renderer &r) {
	const LinkLogin &link = stremio().link();
	const bool ready = !link.link.empty();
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
	const float bw = S(880), bh = S(76), gap = S(14);
	float y = panel_y + S(56);
	r.text(fonts_.page_header, "Stremio", x, y, theme::BASE_CONTENT);
	y += S(64);
	r.text(fonts_.section, "Sign in with your phone", x, y, theme::BASE_CONTENT);
	y += S(44);
	r.text(fonts_.body, "Scan the QR code, or open this link on any device:", x, y, theme::BASE_CONTENT_MUTED);
	y += S(34);

	auto button = [&](int action, const std::string &title, const std::string &subtitle) {
		if (choice_ == action) ui::begin_focus(r, x, y, bw, bh, theme::radius_field(), 1.0f, 1.03f);
		r.rounded_rect(x, y, bw, bh, theme::radius_field(),
				choice_ == action ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
		r.text(fonts_.card_title, title, x + S(28), y + bh / 2 + S(9), theme::BASE_CONTENT);
		r.text(fonts_.small, subtitle, x + S(28), y + bh / 2 - S(20), theme::BASE_CONTENT_MUTED);
		if (choice_ == action) ui::end_focus(r, x, y, bw, bh, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(action, x, y, bw, bh);
#endif
		y += bh + gap;
	};

	if (ready) {
#if defined(STREMIO_PS4)
		// The console has neither a browser nor a clipboard: show the short
		// address, which is typed into the Stremio app on a phone.
		r.text(fonts_.card_title, link.link, x, y + S(24), theme::BASE_CONTENT);
		y += S(60) + gap;
		r.text(fonts_.body, link.status, x, y + S(6), link.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
		y += S(46);
#else
		// The address is the button itself: a click opens it, and the Copy row
		// puts it on the clipboard so nobody has to type it by hand.
		button(ACT_OPEN, link.link, "Open in your default browser");
		button(ACT_COPY, "Copy link", "Put the address on the clipboard");
		r.text(fonts_.body, link.status, x, y + S(6), link.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
		y += S(46);
#endif
	} else {
		// No address yet: say what happened and what to do, instead of a blank
		// space where the link should be.
		button(ACT_RETRY, link.error ? "Try again" : "Getting a link\xE2\x80\xA6",
				link.error ? "Ask Stremio for a new sign-in link" : "Waiting for Stremio");
		const std::string why = link.error
				? (link.status.empty() ? std::string("The Stremio sign-in server did not answer.") : link.status)
				: std::string("No sign-in link yet. This page fills in when Stremio answers.");
		r.text(fonts_.body, why, x, y + S(6), link.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
		r.text(fonts_.small, "Check the internet connection, then choose Try again. A media server below works without Stremio.",
				x, y + S(38), theme::BASE_CONTENT_MUTED);
		y += S(76);
	}

	// A way in without Stremio: Prism can browse a Jellyfin server on its own.
	button(ACT_SERVER, "Connect a media server", "Jellyfin, without a Stremio account");
	if (can_continue()) {
		button(ACT_CONTINUE, "Continue to Prism", "Your connected services are ready");
	}

	std::vector<ui::Hint> hints = { { ui::Prompt::UpDown, "Choose" }, { ui::Prompt::Accept, "Select" } };
#if !defined(STREMIO_PS4)
	if (ready) hints.push_back({ ui::Prompt::Square, "Copy link" });
#endif
	ui::hints(r, fonts_.small, hints, x, 1080 - S(46));
	if (toast_.visible()) toast_.draw(r, fonts_.small, W / 2, H - S(150));
}
