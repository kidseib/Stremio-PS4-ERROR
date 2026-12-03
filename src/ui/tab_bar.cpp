#include "tab_bar.h"

#include "../core/stremio.h"
#include "../platform/platform.h"
#include "../providers/connection_store.h"
#include "discover_screen.h"
#include "home_screen.h"
#include "library_screen.h"
#include "prism.h"
#include "profile_screen.h"
#include "provider_screen.h"
#include "search_screen.h"
#include "settings_screen.h"

#include <algorithm>

namespace tabs {

namespace {
using theme::S;
const float W = 1920, H = 1080;
const char *LABELS[COUNT] = { "Home", "Discover", "Search", "Library", "Settings" };

float items_top() { return S(178); }
float item_gap() { return S(4); }
float item_pitch() { return item_h() + item_gap(); }
float profile_top() { return H - S(44) - S(86); }
const int ICON_SERVER = 5; // glyph() draws a small server stack

// A small geometric glyph per tab, drawn from rectangles and triangles so the
// rail reads at a glance without an icon font (or a texture).
void glyph(Renderer &r, float x, float cy, int which, const Color &c) {
	const float s = S(16);
	switch (which) {
		case HOME: // roof over a body
			r.triangle(x, cy + S(1), x + s / 2, cy - s * 0.62f, x + s, cy + S(1), c);
			r.rect(x + s * 0.16f, cy + S(1), s * 0.68f, s * 0.55f, c);
			break;
		case DISCOVER: // a diamond: light through a prism
			r.triangle(x, cy, x + s / 2, cy - s * 0.62f, x + s, cy, c);
			r.triangle(x, cy, x + s / 2, cy + s * 0.62f, x + s, cy, c);
			break;
		case SEARCH: // ring and handle
			r.rounded_rect(x, cy - s * 0.60f, s * 0.72f, s * 0.72f, s * 0.36f, c);
			r.rounded_rect(x + s * 0.16f, cy - s * 0.44f, s * 0.40f, s * 0.40f, s * 0.20f, theme::BASE_100);
			r.rect(x + s * 0.54f, cy + s * 0.12f, s * 0.46f, S(3), c);
			break;
		case LIBRARY: // three spines
			r.rect(x, cy - s * 0.55f, S(4), s * 1.1f, c);
			r.rect(x + S(6), cy - s * 0.40f, S(4), s * 0.95f, c);
			r.rect(x + S(12), cy - s * 0.55f, S(4), s * 1.1f, c);
			break;
		case ICON_SERVER: // stacked drives: a connected service
			r.rounded_rect(x, cy - s * 0.52f, s, s * 0.36f, S(3), c);
			r.rounded_rect(x, cy + s * 0.10f, s, s * 0.36f, S(3), c);
			r.rect(x + S(3), cy - s * 0.40f, S(2), S(2), theme::BASE_100);
			r.rect(x + S(3), cy + s * 0.22f, S(2), S(2), theme::BASE_100);
			break;
		default: // two sliders
			r.rect(x, cy - s * 0.30f, s, S(3), c);
			r.rounded_rect(x + s * 0.62f, cy - s * 0.44f, S(7), S(7), S(4), c);
			r.rect(x, cy + s * 0.30f, s, S(3), c);
			r.rounded_rect(x + s * 0.24f, cy + s * 0.16f, S(7), S(7), S(4), c);
			break;
	}
}

// One rail row: glass fill and a lit edge while focused, a cyan accent bar for
// the current page, and a geometric glyph.
void nav_item(Renderer &r, Font &font, const std::string &label, float x, float y, float w, bool active,
		bool focused, float focus, int icon) {
	const float R = theme::radius_field();
	const float h = item_h();
	if (focused && focus > 0.02f) {
		prism::glass(r, x, y, w, h, R, 0.55f + 0.35f * focus, 0.35f * focus, theme::PRIMARY, 0.30f * focus);
	} else if (active) {
		r.rounded_rect(x, y, w, h, R, theme::BASE_200.with_alpha(0.55f));
	}
	if (active) {
		r.rounded_rect(x, y + h * 0.22f, S(3), h * 0.56f, S(2), theme::PRIMARY);
	}
	const Color fg = focused ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED;
	const Color mark = focused || active ? theme::PRIMARY : theme::BASE_CONTENT_MUTED;
	glyph(r, x + S(22), y + h / 2, icon, mark);
	r.text(font, font.ellipsize(label, w - S(74)), x + S(52), y + h / 2 + font.size() * 0.36f, fg);
}
} // namespace

std::vector<ProviderShortcut> provider_shortcuts() {
	std::vector<ProviderShortcut> out;
	for (const providers::Connection *c : providers::store().rail_shortcuts()) {
		out.push_back({ c->id, c->label.empty() ? providers::kind_name(c->kind) : c->label });
	}
	return out;
}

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

void open_provider(const std::string &connection_id, Fonts &fonts, Navigator &nav) {
	nav.replace_root(std::unique_ptr<Screen>(new ProviderScreen(fonts, nav, connection_id)));
}

bool TabBar::handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	int step = 0;
	if (pressed & platform::BUTTON_R1) step = 1;
	if (pressed & platform::BUTTON_L1) step = -1;
	if (step == 0) return false;
	open((Tab)((active_ + step + COUNT) % COUNT), fonts, nav);
	return true;
}

int TabBar::default_index() const {
	if (!provider_root_) return active_;
	const auto list = provider_shortcuts();
	for (int i = 0; i < (int)list.size(); i++) {
		if (list[i].id == provider_id_) return COUNT + i;
	}
	return COUNT; // the service vanished: start on the first shortcut
}

bool TabBar::handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	const auto services = provider_shortcuts();
	const int profile = profile_index();
	const int items = profile + 1;
	if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
	if (pressed & platform::BUTTON_DOWN) index_ = std::min(items - 1, index_ + 1);
	if (pressed & platform::BUTTON_ACCEPT) {
		if (index_ == profile) { // the profile: "Who's watching?" again
			nav.push(std::unique_ptr<Screen>(new ProfileScreen(fonts, nav, false)));
			return true;
		}
		if (index_ < COUNT) {
			if (provider_root_ || index_ != active_) {
				open((Tab)index_, fonts, nav);
				return true;
			}
		} else if (index_ - COUNT < (int)services.size()) {
			const std::string id = services[index_ - COUNT].id;
			if (!provider_root_ || id != provider_id_) {
				open_provider(id, fonts, nav);
				return true;
			}
		}
	}
	return (bool)(pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN | platform::BUTTON_ACCEPT));
}

void TabBar::update(double dt, bool focused) {
	focused_ = focused;
	if (!focused) index_ = default_index(); // re-entering the rail starts on the current page
	const int items = std::min(MAX_ITEMS, profile_index() + 1);
	for (int i = 0; i < items; i++) focus_[i] = ui::approach(focus_[i], (focused && i == index_) ? 1.0f : 0.0f, dt);
	expand_ = ui::approach(expand_, focused ? 1.0f : 0.0f, dt);
	toast_.update(dt);
}

void TabBar::draw(Renderer &r, Fonts &fonts) {
	// The rail is glass over the artwork: one left-to-right scrim instead of a
	// slab, a short vertical wash behind the brand, and a single faint edge.
	// (A flat panel here would cut a hard rectangle out of the backdrop.)
	const float w = rail_w() + (rail_expanded_w() - rail_w()) * expand_;
	r.horizontal_fade(0, 0, w + S(150), H, theme::BASE_100, 0.90f + 0.05f * expand_, 0.0f);
	r.vertical_fade(0, 0, w + S(40), S(170), theme::BASE_100, 0.60f, 0.0f);
	r.vertical_fade(0, H - S(150), w + S(40), S(150), theme::BASE_100, 0.0f, 0.55f);
	r.rect(w - S(1), 0, S(1), H, theme::HIGHLIGHT.with_alpha(0.05f));

	// Brand: the Prism mark and wordmark, with the app's nature under it.
	const float mx = S(20), my = S(38), msize = S(34);
	prism::mark(r, mx, my, msize);
	prism::wordmark(r, fonts.card_title, mx + msize + S(12), my + msize * 0.5f + fonts.card_title.size() * 0.36f,
			theme::BASE_CONTENT, 0.12f);
	r.text(fonts.small, "UNOFFICIAL STREMIO", S(20), my + msize + S(26), theme::BASE_CONTENT_MUTED);

	for (int i = 0; i < COUNT; i++) {
		nav_item(r, fonts.body, LABELS[i], S(12), items_top() + i * item_pitch(), w - S(24),
				!provider_root_ && i == active_, focused_ && i == index_, focus_[i], i);
	}

	// Connected services: their own pages, under a quiet divider. They are
	// shortcuts, not tabs: opening one leaves the Stremio account alone.
	const auto services = provider_shortcuts();
	if (!services.empty()) {
		const float divider_y = items_top() + COUNT * item_pitch() + S(6);
		r.text(fonts.small, "CONNECTED", S(24), divider_y, theme::BASE_CONTENT_MUTED);
		r.rect(S(24), divider_y + S(6), w - S(58), S(1), theme::HIGHLIGHT.with_alpha(0.07f));
		for (int i = 0; i < (int)services.size() && COUNT + i < MAX_ITEMS; i++) {
			const bool active = provider_root_ && services[i].id == provider_id_;
			nav_item(r, fonts.small, services[i].label, S(12), divider_y + S(20) + i * item_pitch(), w - S(24), active,
					focused_ && index_ == COUNT + i, focus_[COUNT + i], ICON_SERVER);
		}
	}

	// The signed-in profile, at the foot of the rail: avatar, name, and the
	// next action, in a glass card.
	const auto &s = stremio();
	const int profile = profile_index();
	const float py = profile_top();
	const float pfocus = profile < MAX_ITEMS ? focus_[profile] : 0.0f;
	const float px = S(6), pw = w - S(12);
	if (pfocus > 0.02f) {
		prism::glass(r, px, py, pw, S(86), theme::radius_field(), 0.60f, 0.40f * pfocus, theme::PRIMARY, 0.34f * pfocus);
	} else {
		r.rounded_rect(px, py, pw, S(86), theme::radius_field(), theme::BASE_200.with_alpha(0.45f));
	}
	const float av = S(34);
	ui::avatar(r, fonts.card_title, s.profile_label(), px + S(10), py + (S(86) - av) / 2, av);
	const float tx = px + S(10) + av + S(10);
	const float room = pw - (tx - px) - S(10);
	// The rail is narrow: the name uses the small face so a longer profile name
	// ("Account owner", a real first name) is not cut to an ellipsis.
	r.text(fonts.small, fonts.small.ellipsize(s.profile_label(), room), tx, py + S(36), theme::BASE_CONTENT);
	r.text(fonts.small, fonts.small.ellipsize(pfocus > 0.5f ? "Switch profile" : "Watch profile", room), tx, py + S(62),
			pfocus > 0.5f ? theme::PRIMARY : theme::BASE_CONTENT_MUTED);

	toast_.draw(r, fonts.body, W / 2, H - S(120));
}

} // namespace tabs
