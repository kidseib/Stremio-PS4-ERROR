#include "tab_bar.h"

#include "../core/stremio.h"
#include "../platform/platform.h"
#include "discover_screen.h"
#include "home_screen.h"
#include "library_screen.h"
#include "profile_screen.h"
#include "search_screen.h"
#include "settings_screen.h"

#include <algorithm>

namespace tabs {

namespace {
using theme::S;
const float W = 1920, H = 1080;
const char *LABELS[COUNT] = { "Home", "Discover", "Search", "Library", "Settings" };

float items_top() { return S(168); }
float item_gap() { return S(6); }
float item_pitch() { return item_h() + item_gap(); }
float profile_top() { return H - S(56) - S(76); }

// One rail row: an accent bar for the current tab, a filled primary row while
// focused. `icon` is a small geometric mark so the rail reads at a glance
// without an icon font.
void nav_item(Renderer &r, Font &font, const std::string &label, float x, float y, float w, bool active,
		bool focused, float focus, int icon) {
	const float R = theme::radius_field();
	const float h = item_h();
	if (focused && focus > 0.02f) {
		r.rounded_rect(x - S(2), y - S(2), w + S(4), h + S(4), R + S(2), theme::PRIMARY.with_alpha(0.5f * focus));
		r.rounded_rect(x, y, w, h, R, mix(theme::PRIMARY, theme::SECONDARY, 0.25f));
	}
	if (active) {
		r.rounded_rect(x, y, w, h, R, mix(theme::BASE_200, theme::PRIMARY, 0.18f + 0.22f * focus));
		r.rounded_rect(x, y + h * 0.24f, S(4), h * 0.52f, S(2), theme::PRIMARY);
	}
	const float tx = x + S(30);
	const Color fg = focused ? theme::PRIMARY_CONTENT : active ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED;
	r.text(font, label, tx, y + h / 2 + font.size() * 0.36f, fg);
}
} // namespace

void open(Tab tab, Fonts &fonts, Navigator &nav) {
	Screen *s = nullptr;
	switch (tab) {
		case HOME: s = new HomeScreen(fonts, nav); break;
		case DISCOVER: s = new DiscoverScreen(fonts, nav); break;
		case SEARCH: s = new SearchScreen(fonts, nav); break;
		case LIBRARY: s = new LibraryScreen(fonts, nav); break;
		default: s = new SettingsScreen(fonts, nav); break;
	}
	nav.replace_root(std::unique_ptr<Screen>(s));
}

bool TabBar::handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	int step = 0;
	if (pressed & platform::BUTTON_R1) step = 1;
	if (pressed & platform::BUTTON_L1) step = -1;
	if (step == 0) return false;
	open((Tab)((active_ + step + COUNT) % COUNT), fonts, nav);
	return true;
}

bool TabBar::handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
	if (pressed & platform::BUTTON_DOWN) index_ = std::min((int)COUNT, index_ + 1);
	if (pressed & platform::BUTTON_ACCEPT) {
		if (index_ == COUNT) { // the profile: "Who's watching?" again
			nav.push(std::unique_ptr<Screen>(new ProfileScreen(fonts, nav, false)));
			return true;
		}
		if (index_ != active_) {
			open((Tab)index_, fonts, nav);
			return true;
		}
	}
	return (bool)(pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN | platform::BUTTON_ACCEPT));
}

void TabBar::update(double dt, bool focused) {
	focused_ = focused;
	if (!focused) index_ = active_; // re-entering the rail starts on the current tab
	for (int i = 0; i <= COUNT; i++) focus_[i] = ui::approach(focus_[i], (focused && i == index_) ? 1.0f : 0.0f, dt);
	expand_ = ui::approach(expand_, focused ? 1.0f : 0.0f, dt);
	toast_.update(dt);
}

void TabBar::draw(Renderer &r, Fonts &fonts) {
	// The rail: a narrow band over the screen's backdrop, widening with focus.
	const float w = rail_w() + (rail_expanded_w() - rail_w()) * expand_;
	r.rect(0, 0, w, H, theme::BASE_100.with_alpha(0.94f));
	r.rect(w - S(1), 0, S(1), H, theme::BASE_200.with_alpha(0.9f));

	// Brand: the CS mark and the name on two tight lines.
	const float bx = S(22), by = S(40), mark = S(46);
	r.rounded_rect(bx, by, mark, mark, S(12), theme::PRIMARY);
	{
		const std::string cs = "CS";
		const float cw = fonts.card_title.measure(cs);
		r.text(fonts.card_title, cs, bx + (mark - cw) / 2, by + mark / 2 + fonts.card_title.size() * 0.36f,
				theme::PRIMARY_CONTENT);
	}
	r.text(fonts.small, "Catalog", bx + mark + S(14), by + S(14), theme::BASE_CONTENT);
	r.text(fonts.small, "Stream", bx + mark + S(14), by + S(36), theme::BASE_CONTENT_MUTED);

	for (int i = 0; i < COUNT; i++) {
		nav_item(r, fonts.body, LABELS[i], S(16), items_top() + i * item_pitch(), w - S(32), i == active_,
				focused_ && i == index_, focus_[i], i);
	}

	// The signed-in profile, at the foot of the rail: avatar, name, account.
	const auto &s = stremio();
	const float py = profile_top();
	const float pfocus = focus_[COUNT];
	if (pfocus > 0.02f) {
		r.rounded_rect(S(16), py, w - S(32), S(76), theme::radius_field(), theme::PRIMARY.with_alpha(0.92f * pfocus));
	}
	const float av = S(38);
	ui::avatar(r, fonts.body, s.profile_label(), S(24), py + (S(76) - av) / 2, av);
	const float tx = S(24) + av + S(12);
	const float room = w - tx - S(16);
	r.text(fonts.small, fonts.small.ellipsize(s.profile_label(), room), tx, py + S(30),
			pfocus > 0.5f ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);
	r.text(fonts.small, fonts.small.ellipsize(pfocus > 0.5f ? "Switch profile" : "Watch profile", room), tx, py + S(54),
			pfocus > 0.5f ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT_MUTED);

	toast_.draw(r, fonts.body, W / 2, H - S(120));
}

} // namespace tabs
