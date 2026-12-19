#include "tab_bar.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "connected_services_screen.h"
#include "discover_screen.h"
#include "home_screen.h"
#include "library_screen.h"
#include "profile_controls_screen.h"
#include "profile_screen.h"
#include "provider_screen.h"
#include "prism.h"
#include "search_screen.h"
#include "settings_screen.h"
#include "youtube_account_screen.h"

#include <algorithm>

namespace tabs {

namespace {

const char *LABELS[COUNT] = { "Home", "Discover", "Search", "Library", "Settings" };
const int ICON_HOME = 0, ICON_DISCOVER = 1, ICON_SEARCH = 2, ICON_LIBRARY = 3, ICON_SETTINGS = 4, ICON_SERVER = 5,
		  ICON_ADD = 6, ICON_STREMIO = 7, ICON_YOUTUBE = 8;

// The rail is laid out on the canvas the window is actually drawing, so it keeps
// its share of the width and its full height at any window size.
float W() { return theme::canvas_w(); }
float H() { return theme::canvas_h(); }

float S(float v) { return theme::S(v); }

// ~200ms to settle: a TV should react, not glide.
float approach_rail(float current, float target, double dt) {
	const float k = 1.0f - std::exp(-(float)dt * 3.0f / 0.20f);
	return current + (target - current) * k;
}

RailMode g_mode = RAIL_AUTO;
float g_width = 0;
bool g_focused = false;

float rail_target() {
	if (g_mode == RAIL_COLLAPSED) return rail_collapsed_w();
	if (g_mode == RAIL_EXPANDED) return g_focused ? rail_expanded_w() : rail_w();
	// Auto: icons while browsing, full labels while the rail has the keys.
	return g_focused ? rail_expanded_w() : rail_collapsed_w();
}

// The page's own top offset is S(148); the rail starts below the brand block.
// Every rail measurement lives in hit_map.h so the unit test can check the very
// numbers this file draws with.
float items_top() { return ui::rail_items_top(); }
float item_pitch() { return ui::rail_item_pitch(); }
float profile_top() { return ui::rail_profile_top(); }

// A small geometric glyph per tab, drawn from rectangles and triangles so the
// rail reads at a glance without an icon font (or a texture).
void glyph(Renderer &r, float x, float cy, int which, const Color &c) {
	const float s = S(16);
	switch (which) {
		case ICON_HOME: // roof over a body
			r.triangle(x, cy + S(1), x + s / 2, cy - s * 0.62f, x + s, cy + S(1), c);
			r.rect(x + s * 0.16f, cy + S(1), s * 0.68f, s * 0.55f, c);
			break;
		case ICON_DISCOVER: // a diamond: light through a prism
			r.triangle(x, cy, x + s / 2, cy - s * 0.62f, x + s, cy, c);
			r.triangle(x, cy, x + s / 2, cy + s * 0.62f, x + s, cy, c);
			break;
		case ICON_SEARCH: // ring and handle
			r.rounded_rect(x, cy - s * 0.60f, s * 0.72f, s * 0.72f, s * 0.36f, c);
			r.rounded_rect(x + s * 0.16f, cy - s * 0.44f, s * 0.40f, s * 0.40f, s * 0.20f, theme::BASE_100);
			r.rect(x + s * 0.54f, cy + s * 0.12f, s * 0.46f, S(3), c);
			break;
		case ICON_LIBRARY: // three spines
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
		case ICON_ADD: // plus, for Add service
			r.rect(x, cy - S(1), s, S(3), c);
			r.rect(x + s / 2 - S(1.5f), cy - s * 0.5f, S(3), s, c);
			break;
		case ICON_YOUTUBE:
            r.rounded_rect(x, cy - s * 0.40f, s, s * 0.80f, S(3), c);
            r.triangle(x+s*0.38f, cy-s*0.24f, x+s*0.38f, cy+s*0.24f, x+s*0.73f, cy, theme::BASE_100);
            break;
        case ICON_STREMIO: // a play mark in a rounded frame: Stremio's own hub
			r.rounded_rect(x, cy - s * 0.55f, s, s * 1.1f, S(4), c);
			r.triangle(x + s * 0.34f, cy - s * 0.30f, x + s * 0.34f, cy + s * 0.30f, x + s * 0.72f, cy, theme::BASE_100);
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
// the current page, and a geometric glyph. In the collapsed rail only the
// glyph is drawn, centred; labels come back as the rail widens.
void nav_item(Renderer &r, Font &font, const std::string &label, float x, float y, float w, bool active,
		bool focused, float focus, int icon, bool show_label) {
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
	const float gx = show_label ? x + S(22) : x + (w - S(16)) / 2;
	glyph(r, gx, y + h / 2, icon, mark);
	if (show_label) r.text(font, font.ellipsize(label, w - S(74)), x + S(52), y + h / 2 + font.size() * 0.36f, fg);
}

} // namespace

float rail_width() { return g_width > 0 ? g_width : rail_w(); }

void rail_tick(double dt, bool focused) {
	g_focused = focused;
	if (g_width <= 0) g_width = rail_target(); // first frame: no slide-in
	g_width = approach_rail(g_width, rail_target(), dt);
}

RailMode rail_mode() { return g_mode; }

void set_rail_mode(RailMode mode) {
	g_mode = mode;
	save_rail_mode();
}

const char *rail_mode_name(RailMode mode) {
	switch (mode) {
		case RAIL_EXPANDED: return "Expanded";
		case RAIL_COLLAPSED: return "Collapsed";
		default: return "Auto";
	}
}

void load_rail_mode() {
	std::string value;
	if (!platform::read_file(platform::data_dir() + "rail_mode.txt", value)) return;
	if (value.find("expanded") != std::string::npos) g_mode = RAIL_EXPANDED;
	else if (value.find("collapsed") != std::string::npos) g_mode = RAIL_COLLAPSED;
	else g_mode = RAIL_AUTO;
}

void save_rail_mode() {
	std::string value = g_mode == RAIL_EXPANDED ? "expanded" : g_mode == RAIL_COLLAPSED ? "collapsed" : "auto";
	value += "\n";
	platform::write_file(platform::data_dir() + "rail_mode.txt", value);
}

std::vector<ProviderShortcut> provider_shortcuts() {
	std::vector<ProviderShortcut> out;
	const profile_controls::Settings &controls = profile_controls::current();
	for (const providers::Connection *c : providers::store().rail_shortcuts()) {
		// Per-profile shortcut visibility: a hidden or blocked service keeps its
		// saved connection and token, it just has no rail row for this profile.
		if (controls.service(c->id) != profile_controls::Access::SHOWN) continue;
		out.push_back({ c->id, c->label.empty() ? providers::kind_name(c->kind) : c->label });
	}
	// Two servers often carry the same friendly name (both default to the
	// server's own name). The rail must still tell them apart, so every
	// duplicate gains its host; unique labels stay exactly as the user named
	// them.
	std::vector<int> duplicates;
	for (size_t i = 0; i < out.size(); i++) {
		int same = 0;
		for (size_t j = 0; j < out.size(); j++) same += (i != j && out[i].label == out[j].label);
		if (same > 0) duplicates.push_back((int)i);
	}
	for (int i : duplicates) {
		const providers::Connection *c = providers::store().find(out[i].id);
		if (!c) continue;
		// A port is enough to separate two accounts on the same address. It goes
		// first so the collapsed rail still shows what makes them different; the
		// friendly name is what gets ellipsized, not the distinguishing part.
		std::string host = jellyfin::server_label(c->base_url);
		const size_t colon = host.rfind(':');
		if (colon != std::string::npos && colon + 1 < host.size() &&
				host.find_first_not_of("0123456789", colon + 1) == std::string::npos)
			host = host.substr(colon + 1);
		out[i].label = host + "  \xC2\xB7  " + out[i].label;
	}
	// Two accounts on the same host and port would still be identical (and the
	// attr+order pair is what a household actually adds). Number the repeats
	// against the original labels: comparing against already-numbered ones
	// would collapse the third and later rows onto " (2)".
	std::vector<std::string> base;
	base.reserve(out.size());
	for (const ProviderShortcut &s : out) base.push_back(s.label);
	for (size_t i = 0; i < out.size(); i++) {
		int ordinal = 1;
		for (size_t j = 0; j < i; j++) ordinal += base[j] == base[i] ? 1 : 0;
		if (ordinal > 1) {
			// The rail truncates on the right, so a suffix would be invisible for
			// long names; put the ordinal beside the port instead.
			const size_t dot = base[i].find(" \xc2\xb7 ");
			const std::string tag = " #" + std::to_string(ordinal);
			out[i].label = dot == std::string::npos ? base[i] + tag
			                                      : base[i].substr(0, dot) + tag + base[i].substr(dot);
		}
	}
	return out;
}

// A destination is openable for this profile only when it is Shown. Hidden and
// Blocked are both refused here; only Blocked is presented to the user as a
// restriction, but neither may be reached by accident.
static bool destination_open(const char *key) {
	return profile_controls::current().destination(key) == profile_controls::Access::SHOWN;
}

void open(Tab tab, Fonts &fonts, Navigator &nav) {
	if (!destination_open(profile_controls::destination_key((int)tab))) {
		platform::log("navigation: %s is not available to this profile", profile_controls::destination_key((int)tab));
		return;
	}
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
	if (!profile_controls::current().can_open_service(connection_id)) {
		platform::log("navigation: service refused for this profile");
		return;
	}
	nav.replace_root(std::unique_ptr<Screen>(new ProviderScreen(fonts, nav, connection_id)));
}

void open_stremio_hub(Fonts &fonts, Navigator &nav) {
	// HIDDEN removes Stremio's own shortcut while its titles stay playable from
	// the shared shelves; the hub is a shortcut, so it follows `visible`.
	if (!stremio().logged_in() || !access_policy::stremio_visible(profile_controls::current())) {
		platform::log("navigation: Stremio hub refused for this profile");
		return;
	}
	nav.replace_root(std::unique_ptr<Screen>(new HomeScreen(fonts, nav, true)));
}

static void open_youtube_hub(Fonts &fonts, Navigator &nav) {
    if (access_policy::youtube_visible(profile_controls::current()))
        nav.replace_root(std::make_unique<YouTubeAccountScreen>(fonts, nav, false));
}

std::vector<TabBar::Item> TabBar::items() const {
	std::vector<Item> out;
	for (int i = 0; i < 4; i++) {
		if (destination_open(profile_controls::destination_key(i))) out.push_back({ ITEM_TAB, i, "", LABELS[i], i });
	}
	// 1.9.0: the main rail is exactly Home, Discover, Search and Library.
	// Stremio and server setup live in Settings -> Connected services; a
	// dedicated Stremio hub is still reachable from its row there and keeps
	// its identity on this rail while it is open.
	for (const ProviderShortcut &s : provider_shortcuts())
		out.push_back({ ITEM_SERVICE, HOME, s.id, s.label, ICON_SERVER });
	// Stremio belongs with the connected services, not above them: its hub is
	// one more service in the rail, below the server shortcuts.
	if (stremio().logged_in() && access_policy::stremio_visible(profile_controls::current()))
		out.push_back({ ITEM_STREMIO, HOME, "stremio", "Stremio", ICON_STREMIO });
	if (access_policy::youtube_visible(profile_controls::current()))
		out.push_back({ ITEM_YOUTUBE, HOME, "youtube", "YouTube", ICON_YOUTUBE });
	if (destination_open("settings")) out.push_back({ ITEM_SETTINGS, SETTINGS, "", "Settings", ICON_SETTINGS });
	return out;
}

int TabBar::profile_index() const { return (int)items().size(); }

int TabBar::default_index() const {
	const std::vector<Item> list = items();
	if (provider_root_) {
		for (int i = 0; i < (int)list.size(); i++) {
			if (list[i].kind == ITEM_SERVICE && list[i].id == provider_id_) return i;
		}
		return 0;
	}
	if (youtube_root_) {
		for (int i = 0; i < (int)list.size(); i++) if (list[i].kind == ITEM_YOUTUBE) return i;
		return 0;
	}
	if (stremio_root_) {
		for (int i = 0; i < (int)list.size(); i++) {
			if (list[i].kind == ITEM_STREMIO) return i;
		}
		return 0;
	}
	for (int i = 0; i < (int)list.size(); i++) {
		if (list[i].kind == ITEM_TAB && list[i].tab == active_) return i;
	}
	return 0;
}

int TabBar::capacity() const {
	// The services gap eats one row of height when it is visible. The count is
	// the room above the profile card, so no row is drawn through that card:
	// in a short window at 200% the rail shows fewer rows and scrolls.
	return ui::rail_capacity(items_top(), ui::rail_limit(), item_pitch());
}

float TabBar::row_y(int index) const {
	// The row grid comes from hit_map.h; only the CONNECTED break is decided
	// here, because it depends on which rows the profile may see. It is counted
	// from the live list, not a fixed tab count, so hiding a destination moves
	// the break up with it.
	const std::vector<Item> list = items();
	ui::RailGrid g;
	g.top = items_top();
	g.pitch = item_pitch();
	g.h = item_h();
	g.break_gap = ui::rail_break_gap();
	g.offset = offset_;
	g.break_at = -1;
	for (int i = 0; i < (int)list.size(); i++) {
		if (list[i].kind == ITEM_SERVICE || list[i].kind == ITEM_STREMIO || list[i].kind == ITEM_YOUTUBE) {
			g.break_at = i;
			break;
		}
	}
	return ui::rail_row_y(g, index);
}

void TabBar::keep_visible() {
	const int total = profile_index() + 1; // + profile
	const int cap = capacity();
	const int max_offset = std::max(0, total - cap);
	if (index_ < offset_) offset_ = index_;
	if (index_ >= offset_ + cap) offset_ = index_ - cap + 1;
	offset_ = std::clamp(offset_, 0, max_offset);
}

bool TabBar::handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	int step = 0;
	if (pressed & platform::BUTTON_R1) step = 1;
	if (pressed & platform::BUTTON_L1) step = -1;
	if (step == 0) return false;
	// Cycle only the destinations this profile actually shows: L1/R1 must never
	// land on a page the rail deliberately omits.
	std::vector<int> visible;
	for (int i = 0; i < COUNT; i++) {
		if (destination_open(profile_controls::destination_key(i))) visible.push_back(i);
	}
	if (visible.empty()) return true;
	int at = 0;
	for (int i = 0; i < (int)visible.size(); i++) {
		if (visible[i] == (int)active_) at = i;
	}
	const int next = (at + step + (int)visible.size()) % (int)visible.size();
	open((Tab)visible[next], fonts, nav);
	return true;
}

bool TabBar::handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	const std::vector<Item> list = items();
	const int last = (int)list.size();
	if (pressed & platform::BUTTON_UP) {
		index_ = std::clamp(index_ - 1, 0, last);
		keep_visible();
		return true;
	}
	if (pressed & platform::BUTTON_DOWN) {
		index_ = std::clamp(index_ + 1, 0, last);
		keep_visible();
		return true;
	}
	if (pressed & platform::BUTTON_ACCEPT) {
		if (index_ == last) {
			// The avatar is Prism's profile entry. With no Stremio account there
			// is no roster to switch, so it opens the local profile's controls
			// instead of an empty "Loading profiles" screen.
			if (stremio().logged_in())
				nav.push(std::unique_ptr<Screen>(new ProfileScreen(fonts, nav, false)));
			else
				nav.push(std::unique_ptr<Screen>(new ProfileControlsScreen(fonts, nav)));
			return true;
		}
		if (index_ < 0 || index_ >= last) return true;
		const Item &item = list[index_];
					switch (item.kind) {
			case ITEM_TAB: open((Tab)item.tab, fonts, nav); break;
			case ITEM_YOUTUBE: open_youtube_hub(fonts, nav); break;
			case ITEM_STREMIO: open_stremio_hub(fonts, nav); break;
			case ITEM_SERVICE: open_provider(item.id, fonts, nav); break;
			case ITEM_ADD: nav.push(std::unique_ptr<Screen>(new ConnectedServicesScreen(fonts, nav))); break;
			case ITEM_SETTINGS: open(SETTINGS, fonts, nav); break;
		}
		return true;
	}
	return (bool)(pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN | platform::BUTTON_ACCEPT));
}

#if !defined(PRISM_CONSOLE)
void TabBar::mouse_hover(int local) {
	if (local < 0 || local > (int)items().size()) return;
	index_ = local;
	keep_visible();
}
#endif

bool TabBar::click_row(int local, Fonts &fonts, Navigator &nav) {
	if (local < 0 || local > (int)items().size()) return false;
	// Hover marks the row; the click must also open what the row names, in this
	// frame. Relying on the main loop to replay the click as Select only worked
	// when the screen had already moved its focus to the rail, so a click could
	// leave the row highlighted and the page behind it unchanged. Running the
	// row's own action here removes that coupling.
	index_ = local;
	keep_visible();
	return handle_focused(platform::BUTTON_ACCEPT, fonts, nav);
}

void TabBar::update(double dt, bool focused) {
	focused_ = focused;
	if (!focused) {
		index_ = default_index();
		offset_ = 0;
	}
	const int total = std::min(MAX_ITEMS, profile_index() + 1);
	for (int i = 0; i < total; i++) focus_[i] = ui::approach(focus_[i], (focused && i == index_) ? 1.0f : 0.0f, dt);
	// The rail's own width is shared with every screen's content bounds.
	rail_tick(dt, focused);
	toast_.update(dt);
	// An empty rail (a service removed from another path) must not leave the
	// focus past the end.
	index_ = std::clamp(index_, 0, profile_index());
	keep_visible();
}

void TabBar::draw(Renderer &r, Fonts &fonts) {
	// The rail is glass over the artwork: one left-to-right scrim instead of a
	// slab, a short vertical wash behind the brand, and a single faint edge.
	const float w = rail_width();
	const float expand_ = std::clamp((w - rail_collapsed_w()) / (rail_expanded_w() - rail_collapsed_w()), 0.0f, 1.0f);
	const bool compact = w < S(150);
	r.horizontal_fade(0, 0, w + S(150), H(), theme::BASE_100, 0.90f + 0.05f * expand_, 0.0f);
	r.vertical_fade(0, 0, w + S(40), S(170), theme::BASE_100, 0.60f, 0.0f);
	r.vertical_fade(0, H() - S(150), w + S(40), S(150), theme::BASE_100, 0.0f, 0.55f);
	r.rect(w - S(1), 0, S(1), H(), theme::HIGHLIGHT.with_alpha(0.05f));

	// Brand: the Prism mark and wordmark, with the app's nature under it. In the
	// collapsed rail only the mark remains, centred like the glyphs.
	const float mx = compact ? (w - S(34)) / 2 : S(20), my = S(38), msize = S(34);
	prism::mark(r, mx, my, msize);
	if (!compact) {
		prism::wordmark(r, fonts.card_title, mx + msize + S(12), my + msize * 0.5f + fonts.card_title.size() * 0.36f,
				theme::BASE_CONTENT, 0.12f);
		r.text(fonts.small, "UNOFFICIAL MEDIA HUB", S(20), my + msize + S(26), theme::BASE_CONTENT_MUTED);
	}

	const std::vector<Item> list = items();
	const int total = (int)list.size() + 1; // + profile
	const int cap = capacity();
	offset_ = std::clamp(offset_, 0, std::max(0, total - cap));
	bool divider_drawn = false;
	for (int i = offset_; i < (int)list.size() && i < offset_ + cap; i++) {
		const Item &item = list[i];
		const float y = row_y(i);
		if (!divider_drawn && (item.kind == ITEM_SERVICE || item.kind == ITEM_STREMIO || item.kind == ITEM_YOUTUBE || item.kind == ITEM_ADD)) {
			// A quiet break between Prism's own pages and the connected services.
			if (!compact) r.text(fonts.small, "CONNECTED", S(24), y - S(30), theme::BASE_CONTENT_MUTED.with_alpha(0.72f));
			r.rect(compact ? S(18) : S(24), y - S(18), w - (compact ? S(36) : S(58)), S(1), theme::HIGHLIGHT.with_alpha(0.07f));
			divider_drawn = true;
		}
		bool active = false;
		if (item.kind == ITEM_TAB) active = !provider_root_ && !stremio_root_ && !youtube_root_ && item.tab == active_;
		if (item.kind == ITEM_SETTINGS) active = !provider_root_ && !stremio_root_ && !youtube_root_ && active_ == SETTINGS;
		if (item.kind == ITEM_YOUTUBE) active = youtube_root_;
		if (item.kind == ITEM_STREMIO) active = stremio_root_;
		if (item.kind == ITEM_SERVICE) active = provider_root_ && item.id == provider_id_;
		const bool focused = focused_ && index_ == i;
		nav_item(r, item.kind == ITEM_TAB ? fonts.body : fonts.small, item.label, S(12), y, w - S(24), active,
				focused, i < MAX_ITEMS ? focus_[i] : 0.0f, item.icon, !compact);
#if !defined(PRISM_CONSOLE)
		ui::mouse_target(ui::rail_id(i), S(12), y, w - S(24), item_h());
#endif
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
	ui::avatar(r, fonts.card_title, s.profile_label(), compact ? px + (pw - av) / 2 : px + S(10), py + (S(86) - av) / 2, av);
	if (!compact) {
		const float tx = px + S(10) + av + S(10);
		const float room = pw - (tx - px) - S(10);
		// The rail is narrow: the name uses the small face so a longer profile name
		// ("Account owner", a real first name) is not cut to an ellipsis.
		r.text(fonts.small, fonts.small.ellipsize(s.profile_label(), room), tx, py + S(36), theme::BASE_CONTENT);
		r.text(fonts.small, fonts.small.ellipsize(pfocus > 0.5f ? "Switch profile" : "Watch profile", room), tx, py + S(62),
				pfocus > 0.5f ? theme::PRIMARY : theme::BASE_CONTENT_MUTED);
	}
#if !defined(PRISM_CONSOLE)
	ui::mouse_target(ui::rail_id(profile), px, py, pw, S(86));
#endif

	toast_.draw(r, fonts.body, W() / 2, H() - S(120));
}

} // namespace tabs
