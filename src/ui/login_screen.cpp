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
#if defined(PRISM_CONSOLE)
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
				note("Opened the sign-in page in your browser. Approve the code there.");
			} else {
				note("The browser did not start. Use Copy link, then paste the address into a browser.", true);
			}
			break;
		case ACT_COPY:
			if (platform::copy_text(link.link)) {
				note("Link copied. Paste it into any browser on any device.");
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
			note("Asking Stremio for a new sign-in link\xE2\x80\xA6");
			break;
	}
}

void LoginScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	// The link arrives, or fails, while this screen is open: the focus must move
	// off a row that is no longer there.
	if (!available(choice_)) choice_ = next(choice_, 1);
	if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) {
		choice_ = next(choice_, (pressed & platform::BUTTON_DOWN) ? 1 : -1);
	}
	if (pressed & platform::BUTTON_ACCEPT) perform(choice_);
}

#if !defined(PRISM_CONSOLE)
// The pointer picks any row and runs it, exactly as Select does. The two link
// chips are mouse-only affordances, but Up/Down can reach them too (they are in
// the same cycle), so a keyboard can copy the link without a mouse.
void LoginScreen::mouse_hover(int target) {
	if (target >= ACT_OPEN && target <= ACT_RETRY && available(target)) choice_ = target;
}

bool LoginScreen::mouse_click(int target) {
	if (target < ACT_OPEN || target > ACT_RETRY || !available(target)) return false;
	choice_ = target;
	perform(target);
	return false; // the action already ran; do not also send Select
}

void LoginScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	choice_ = next(choice_, delta > 0 ? -1 : 1);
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

	// Instructions on the left, kept clear of the QR panel: a long sign-in link
	// must be cut with an ellipsis, never drawn under the code.
	const float x = 240;
	const float col_w = panel_x - x - S(48);
	auto fit = [&](Font &font, std::string text, float w) {
		if (font.measure(text) <= w) return text;
		while (!text.empty() && font.measure(text + "\xE2\x80\xA6") > w) text.pop_back();
		return text + "\xE2\x80\xA6";
	};

	// 2.0.8: everything on the left is laid out as one block, from the top of
	// the column to just above the footer, so a short window cannot stack the
	// chips on the status line or the button on the hints row.
	const float footer = S(46) + S(24);
	const bool two_rows = can_continue();
	const float gap = S(16);
	float bh = S(84);
	const float rows_h = (two_rows ? 2 * bh + gap : bh);
	const float block = S(70) + S(56) + S(40) + S(56) + S(28) + S(56) + S(48) + S(40) + rows_h;
	const float top = std::max(panel_y, (H - block) / 2.0f + S(20));
	float y = top;
	r.text(fonts_.page_header, "Stremio", x, y + S(48), theme::BASE_CONTENT);
	y += S(70);
	r.text(fonts_.section, "Sign in with your phone", x, y + S(38), theme::BASE_CONTENT);
	y += S(56);
	r.text(fonts_.body, fit(fonts_.body, "Scan the QR code, or open the link below:", col_w),
			x, y + S(28), theme::BASE_CONTENT_MUTED);
	y += S(40);
	std::string shown = link.link;
	for (const char *scheme : { "https://", "http://" }) {
		if (shown.rfind(scheme, 0) == 0) shown = shown.substr(strlen(scheme));
	}
	if (shown.empty()) shown = "\xE2\x80\xA6";
	// The address is the one thing here that must stay readable: take the
	// largest font that shows all of it before cutting anything off.
	Font *link_font = &fonts_.page_header;
	if (link_font->measure(shown) > col_w) link_font = &fonts_.section;
	if (link_font->measure(shown) > col_w) link_font = &fonts_.body;
	if (link_font->measure(shown) > col_w) link_font = &fonts_.small;
	r.text(*link_font, fit(*link_font, shown, col_w), x, y + S(40), theme::BASE_CONTENT);
	y += S(56);

	// The link is a real action on a PC: open it in the browser or copy it, so
	// the address never has to be typed by hand. Without a link the only useful
	// chip is the one that asks for another.
	const float ch = S(56), chip_y = y + S(8);
	auto link_chip = [&](int action, const char *label, float &cx) {
		const float cw = ui::chip_width(fonts_.small, label);
		const bool focused = choice_ == action;
		ui::chip(r, fonts_.small, label, cx, chip_y, cw, ch, false, focused ? 1.0f : 0.0f);
#if !defined(PRISM_CONSOLE)
		ui::mouse_target(action, cx, chip_y, cw, ch);
#endif
		cx += cw + S(14);
	};
	float cx = x;
	if (available(ACT_OPEN)) {
		link_chip(ACT_OPEN, "Open in browser", cx);
		link_chip(ACT_COPY, "Copy link", cx);
	} else if (available(ACT_RETRY)) {
		link_chip(ACT_RETRY, "Get a new link", cx);
	}
	y += S(28) + ch + S(40);
	r.text(fonts_.body, fit(fonts_.body, link.status, col_w), x, y + S(24),
			link.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	y += S(24);

	// A way in without Stremio: Prism can browse a Jellyfin server on its own.
	const float bw = std::min(S(620), col_w);
	float by = std::max(panel_y + panel + S(40), y + S(40));
	const float limit = H - footer;
	if (by + rows_h > limit) {
		// Short window: shrink the rows rather than run into the hints.
		bh = std::max(S(52), (limit - by - (two_rows ? gap : 0.0f)) / (two_rows ? 2.0f : 1.0f));
		by = std::max(panel_y + panel + S(30), limit - (two_rows ? 2 * bh + gap : bh));
	}
	auto button = [&](int action, const char *title, const char *subtitle) {
		if (choice_ == action) ui::begin_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f, 1.03f);
		r.rounded_rect(x, by, bw, bh, theme::radius_field(),
				choice_ == action ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
		r.text(fonts_.card_title, title, x + S(28), by + bh / 2 + S(9), theme::BASE_CONTENT);
		r.text(fonts_.small, fit(fonts_.small, subtitle, bw - S(56)), x + S(28), by + bh / 2 - S(20),
				theme::BASE_CONTENT_MUTED);
		if (choice_ == action) ui::end_focus(r, x, by, bw, bh, theme::radius_field(), 1.0f);
#if !defined(PRISM_CONSOLE)
		ui::mouse_target(action, x, by, bw, bh);
#endif
		by += bh + gap;
	};
	button(ACT_SERVER, "Connect a media server", "Jellyfin, Emby or Plex, without a Stremio account");
	if (two_rows) {
		button(ACT_CONTINUE, "Continue to Prism", "Your connected services are ready");
	}

	const std::vector<ui::Hint> hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Select" } };
	ui::hints(r, fonts_.small, hints, x, H - S(46));
	if (toast_.visible()) toast_.draw(r, fonts_.small, W / 2, H - S(120));
}
