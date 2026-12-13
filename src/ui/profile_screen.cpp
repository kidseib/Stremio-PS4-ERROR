#include "profile_screen.h"

#include "../core/stremio.h"
#include "../platform/platform.h"
#include "components.h"
#include "home_screen.h"
#include "prism.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {

using theme::S;

// Layout is computed for the canvas the app is drawing into (the window's own
// pixel size), not a fixed 1920x1080, so the page fills the window at any size.
#define W (theme::canvas_w())
#define H (theme::canvas_h())
float title_baseline() { return S(212); }
float grid_top() { return S(300); }
float tile_max_w() { return S(300); }
float tile_ratio() { return 268.0f / 300.0f; } // the tile's shape, kept at every size
float tile_gap() { return S(36); }
// The footer's own band: chips live here, and no card or text may enter it.
float footer_band() { return S(104); }
float avatar_size() { return S(140); }

// A profile's initial in a circle, tinted deterministically from its name
// (Stremio profiles have no picture, and three identical dark circles read
// as one control).
Color tint(const std::string &name) {
	uint32_t h = 2166136261u;
	for (char c : name) h = (h ^ (unsigned char)c) * 16777619u;
	const Color palette[] = { rgb(0x2C6E9B), rgb(0x2F7D6B), rgb(0x6B4E8E), rgb(0x8A5A2B) };
	return palette[h % 4];
}

void profile_avatar(Renderer &r, Font &font, const std::string &name, float x, float y, float size, float focus) {
	r.rounded_rect(x, y, size, size, size / 2, mix(tint(name), theme::BASE_CONTENT, 0.08f * focus));
	size_t first = 0;
	std::string initial = "?";
	if (!name.empty()) {
		next_codepoint(name, first);
		initial = name.substr(0, first);
	}
	if (initial[0] >= 'a' && initial[0] <= 'z') initial[0] = (char)(initial[0] - 'a' + 'A');
	const float w = font.measure(initial);
	r.text(font, initial, x + (size - w) / 2, y + size / 2 + font.size() * 0.36f, theme::BASE_CONTENT);
}

} // namespace

ProfileScreen::ProfileScreen(Fonts &fonts, Navigator &nav, bool startup)
	: fonts_(fonts), nav_(nav), startup_(startup) {
	seen_auth_rev_ = stremio().auth_rev;
	seen_switch_rev_ = stremio().profile_switch_rev;
	rebuild();
}

ProfileScreen::~ProfileScreen() = default;

void ProfileScreen::rebuild() {
	Stremio &s = stremio();
	const std::string keep = selected_ < (int)tiles_.size() ? tiles_[selected_].id : "";
	tiles_.clear();
	for (const AccountProfile &p : s.profiles()) {
		Tile t;
		t.id = p.id;
		t.name = p.name;
		t.pin = p.pin;
		t.selected = p.selected;
		if (!tiles_.empty()) t.focus = tiles_.back().focus;
		tiles_.push_back(t);
	}
	selected_ = 0;
	for (size_t i = 0; i < tiles_.size(); i++) {
		if (tiles_[i].id == keep) selected_ = (int)i;
		else if (tiles_[i].selected) selected_ = (int)i;
	}
	layout();
}

// Tiles: centred in the width that is really there, sized from it, never in the
// footer band. Called every frame, so a resize re-lays the page out at once.
void ProfileScreen::layout() {
	const int n = (int)tiles_.size();
	if (n == 0) return;
	const float margin = S(72);
	const float usable_w = std::max(S(160), W - 2 * margin);
	const float top = grid_top();
	const float usable_h = std::max(S(120), H - footer_band() - top);
	float gap = tile_gap();
	// One row as long as it fits, up to five tiles; a narrow window uses fewer.
	int per_row = std::min(n, 5);
	float w = std::min(tile_max_w(), usable_w);
	if (per_row > 1) w = std::min(w, (usable_w - (per_row - 1) * gap) / per_row);
	while (per_row > 1 && w < S(150)) {
		per_row--;
		w = std::min(tile_max_w(), (usable_w - (per_row - 1) * gap) / per_row);
	}
	if (w < S(80)) { gap = S(16); w = std::max(S(80), (usable_w - (per_row - 1) * gap) / per_row); }
	float h = w * tile_ratio();
	const int rows = (n + per_row - 1) / per_row;
	const float row_gap = S(28);
	// Never taller than the room above the footer band.
	float group = rows * h + (rows - 1) * row_gap;
	if (group > usable_h) {
		const float k = usable_h / group;
		w *= k;
		h *= k;
		group = usable_h;
	}
	const float y0 = top + std::max(0.0f, (usable_h - group) / 2);
	for (int i = 0; i < n; i++) {
		Tile &t = tiles_[i];
		const int row = i / per_row;
		const int count = std::min(per_row, n - row * per_row);
		const float row_total = count * w + (count - 1) * gap;
		t.x = (W - row_total) / 2 + (i % per_row) * (w + gap);
		t.y = y0 + row * (h + row_gap);
		t.w = w;
		t.h = h;
	}
}

void ProfileScreen::activate() {
	if (tiles_.empty()) return;
	const Tile &t = tiles_[selected_];
	if (t.pin) {
		mode_ = PIN;
		digits_ = "0000";
		digit_ = 0;
		status_.clear();
		status_is_error_ = false;
		return;
	}
	Stremio &s = stremio();
#if defined(STREMIO_DEV)
	if (s.demo_profiles()) {
		// The demo roster switches like a real account: the fixture used to call
		// finish() for every tile, so no test could ever see a profile change.
		if (t.id == s.profile_id()) {
			finish();
			return;
		}
		target_id_ = t.id;
		s.mark_profile_ready();
		s.switch_profile(t.id, "");
		waiting_ = true;
		mode_ = BUSY;
		status_ = "Signing in as " + t.name + "\xE2\x80\xA6";
		status_is_error_ = false;
		return;
	}
#endif
	if (t.id == s.profile_id()) {
		finish();
		return;
	}
	target_id_ = t.id;
	s.mark_profile_ready();
	s.switch_profile(t.id, "");
	waiting_ = true;
	mode_ = BUSY;
	status_ = "Signing in as " + t.name + "\xE2\x80\xA6";
	status_is_error_ = false;
}

void ProfileScreen::submit_pin() {
	if (tiles_.empty()) return;
	Stremio &s = stremio();
	target_id_ = tiles_[selected_].id;
	s.mark_profile_ready();
	s.switch_profile(target_id_, digits_);
	waiting_ = true;
	mode_ = BUSY;
	status_ = "Checking PIN\xE2\x80\xA6";
	status_is_error_ = false;
}

void ProfileScreen::finish() {
	Stremio &s = stremio();
	s.mark_profile_ready();
	if (startup_) {
		nav_.replace_root(std::unique_ptr<Screen>(new HomeScreen(fonts_, nav_)));
		return;
	}
	nav_.pop();
}

#if !defined(PRISM_CONSOLE)
void ProfileScreen::mouse_hover(int target) {
	if (mode_ != PICK || target < 0 || target >= (int)tiles_.size()) return;
	selected_ = target;
}

bool ProfileScreen::mouse_click(int target) {
	if (mode_ == PIN) {
		if (target != 100) return false;
		digits_[digit_] = (char)('0' + (digits_[digit_] - '0' + 1) % 10);
		return false; // a digit is edited directly; Enter still submits
	}
	if (mode_ != PICK || target < 0 || target >= (int)tiles_.size()) return false;
	selected_ = target;
	return true; // Select opens this profile (or its PIN)
}

void ProfileScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	if (mode_ == PIN) {
		digits_[digit_] = (char)('0' + (digits_[digit_] - '0' + (delta > 0 ? 1 : 9)) % 10);
		return;
	}
	if (mode_ != PICK || tiles_.empty()) return;
	selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, (int)tiles_.size() - 1);
}
#endif

void ProfileScreen::update(double dt, uint32_t pressed) {
	Stremio &s = stremio();
	time_ += (float)dt;
	appear_ = ui::approach(appear_, 1.0f, dt);
	if (tiles_.empty() && s.startup_profile_pending()) roster_wait_ += (float)dt;
	if (!tiles_.empty()) roster_wait_ = 0;
	if (s.auth_rev != seen_auth_rev_) { // the roster (or the active profile) changed
		seen_auth_rev_ = s.auth_rev;
		rebuild();
	}
	if (s.profile_switch_rev != seen_switch_rev_) {
		seen_switch_rev_ = s.profile_switch_rev;
		finish();
		return;
	}
	// "Remember last profile" (off by default): sign straight in to the last
	// profile on launch. A locked profile is only preselected; its PIN is
	// always asked for, and a profile that no longer exists falls back to the
	// picker.
	if (startup_ && !auto_tried_ && !waiting_ && s.remember_profile() && s.profiles_known()) {
		auto_tried_ = true;
		for (size_t i = 0; i < tiles_.size(); i++) {
			if (tiles_[i].id != s.remembered_profile()) continue;
			selected_ = (int)i;
			if (tiles_[i].pin || tiles_[i].id == s.profile_id()) break;
			activate();
			return;
		}
	}
	if (waiting_ && !s.switching_profile()) {
		waiting_ = false;
		if (!s.profile_error().empty()) {
			status_ = s.profile_error();
			status_is_error_ = true;
			mode_ = PIN;
			if (startup_) s.request_startup_profile();
		} else {
			finish();
			return;
		}
	}

	if (mode_ == PIN) {
		if (pressed & platform::BUTTON_BACK) {
			mode_ = PICK;
			status_.clear();
			status_is_error_ = false;
			if (startup_) s.mark_profile_ready();
			return;
		}
		if (pressed & platform::BUTTON_LEFT) digit_ = std::max(0, digit_ - 1);
		if (pressed & platform::BUTTON_RIGHT) digit_ = std::min(3, digit_ + 1);
		const int step = (pressed & platform::BUTTON_DOWN ? 1 : 0) - (pressed & platform::BUTTON_UP ? 1 : 0);
		digits_[digit_] = (char)('0' + (digits_[digit_] - '0' - step + 10) % 10);
		if (pressed & platform::BUTTON_ACCEPT) submit_pin();
		return;
	}
	if (mode_ == BUSY) {
		if (pressed & platform::BUTTON_BACK) {
			finish();
		}
		return;
	}

	// PICK
	if (pressed & platform::BUTTON_BACK) {
		if (startup_) { // no profile chosen yet: keep the picker, but allow the current one
			status_ = "Choose a profile to continue.";
			status_is_error_ = false;
			return;
		}
		nav_.pop();
		return;
	}
	if ((pressed & platform::BUTTON_SQUARE) && startup_) { // skip while the roster is still loading
		finish();
		return;
	}
	if (!tiles_.empty()) {
		const int n = (int)tiles_.size();
		if (pressed & platform::BUTTON_LEFT) selected_ = (selected_ - 1 + n) % n;
		if (pressed & platform::BUTTON_RIGHT) selected_ = (selected_ + 1) % n;
		if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 5);
		if (pressed & platform::BUTTON_DOWN) selected_ = std::min(n - 1, selected_ + 5);
		if (pressed & platform::BUTTON_ACCEPT) activate();
	}
	for (int i = 0; i < (int)tiles_.size(); i++) {
		tiles_[i].focus = ui::approach(tiles_[i].focus, i == selected_ ? 1.0f : 0.0f, dt);
	}
}

void ProfileScreen::draw(Renderer &r) {
	layout(); // the canvas is the window's size now, so the page is laid out per frame
	Stremio &s = stremio();
	// The Prism canvas: ink with two refracted washes behind the tiles.
	prism::empty_backdrop(r);
	r.vertical_fade(0, 0, W, S(420), theme::PRIMARY, 0.14f, 0.0f);

	const float slide = (1.0f - appear_) * S(24);

	// Brand lockup above the question.
	{
		const float msize = S(44);
		const float wm = fonts_.card_title.measure("PRISM") + 5 * fonts_.card_title.size() * 0.18f;
		const float total = msize + S(14) + wm;
		const float bx = (W - total) / 2;
		prism::mark(r, bx, S(64), msize);
		prism::wordmark(r, fonts_.card_title, bx + msize + S(14), S(64) + msize * 0.5f + fonts_.card_title.size() * 0.36f,
				theme::BASE_CONTENT, 0.18f);
	}
	r.push(W / 2, H / 2, 1.0f, std::min(1.0f, appear_));

	const std::string title = "Who's watching?";
	r.text(fonts_.page_header, title, (W - fonts_.page_header.measure(title)) / 2, title_baseline() + slide,
			theme::BASE_CONTENT);
	const std::string email = s.user_email();
	r.text(fonts_.body, email, (W - fonts_.body.measure(email)) / 2, title_baseline() + S(48) + slide,
			theme::BASE_CONTENT_MUTED);

	if (tiles_.empty()) {
		// Only claim to be loading while a request can still fill the grid. An
		// account with a single profile (or no roster at all) used to sit on
		// "Loading your profiles…" forever with no way to understand why.
		const bool loading = s.switching_profile() ||
				(s.startup_profile_pending() && s.profile_error().empty() && roster_wait_ < 10.0f);
		const std::string line = !s.profile_error().empty() ? s.profile_error()
				: loading ? std::string("Loading your profiles\xE2\x80\xA6")
						  : s.startup_profile_pending() || s.switching_profile()
								? std::string("Couldn't load profiles. Continue as " + s.profile_label() + ".")
								: std::string("No profiles were returned for this account.");
		r.text(fonts_.card_title, line, (W - fonts_.card_title.measure(line)) / 2, grid_top() + S(80),
				theme::BASE_CONTENT_MUTED);
		const std::vector<ui::Hint> hints = { { ui::Prompt::Square, "Continue as " + s.profile_label() } };
		ui::hints(r, fonts_.small, hints, (W - ui::hints_width(fonts_.small, hints)) / 2, H - S(120));
		r.pop();
		return;
	}

	for (int pass = 0; pass < 2; pass++) { // the focused tile last, over its neighbours
		for (int i = 0; i < (int)tiles_.size(); i++) {
			const Tile &t = tiles_[i];
			if ((pass == 0) == (t.focus > 0.5f)) continue;
			const float R = theme::radius_box();
			ui::begin_focus(r, t.x, t.y, t.w, t.h, R, t.focus, 1.06f);
			prism::glass(r, t.x, t.y, t.w, t.h, R, 0.60f + 0.24f * t.focus, 0.30f * t.focus, theme::PRIMARY, 0.20f + 0.22f * t.focus);
			if (t.selected) { // "in use" dot on the current profile
				ui::status(r, t.x + t.w - S(22), t.y + S(22));
			}
			// The avatar and the name follow the tile, so a shrunken tile (or a huge
			// window) keeps the same look instead of spilling out of its card.
			const float av = std::min(avatar_size(), t.w * 0.47f);
			profile_avatar(r, fonts_.page_header, t.name, t.x + (t.w - av) / 2, t.y + (t.h - av) * 0.28f, av, t.focus);
			const std::string name = fonts_.card_title.ellipsize(t.name, t.w - S(28));
			r.text(fonts_.card_title, name, t.x + (t.w - fonts_.card_title.measure(name)) / 2, t.y + t.h * 0.835f,
					theme::BASE_CONTENT);
			if (t.pin) {
				const std::string pin = "PIN";
				const float pw = ui::badge_width(fonts_.small, pin);
				ui::badge(r, fonts_.small, pin, t.x + (t.w - pw) / 2, t.y + t.h * 0.895f, theme::BASE_300, theme::BASE_CONTENT);
			}
			ui::end_focus(r, t.x, t.y, t.w, t.h, R, t.focus);
#if !defined(PRISM_CONSOLE)
			if (mode_ == PICK) ui::mouse_target(i, t.x, t.y, t.w, t.h);
#endif
		}
	}

	if (mode_ == PIN) {
		// Keypad sheet over a dimmed picker: four digits, the active one bracketed.
		r.rect(0, 0, W, H, theme::BASE_100.with_alpha(0.62f));
		const float w = S(720), h = S(260), x = (W - w) / 2, y = H - S(330);
		prism::glass(r, x, y, w, h, theme::radius_box(), 0.88f, 0.10f);
		const std::string who = "PIN for " + (selected_ < (int)tiles_.size() ? tiles_[selected_].name : "");
		r.text(fonts_.body, who, x + (w - fonts_.body.measure(who)) / 2, y + S(48), theme::BASE_CONTENT_MUTED);
		std::string shown;
		for (int i = 0; i < 4; i++) {
			if (i > 0) shown += "   ";
			shown += i == digit_ ? "[" + digits_.substr(i, 1) + "]" : "*";
		}
		r.text(fonts_.page_header, shown, x + (w - fonts_.page_header.measure(shown)) / 2, y + S(140),
				theme::BASE_CONTENT);
		const std::vector<ui::Hint> hints = { { ui::Prompt::UpDown, "Digit" }, { ui::Prompt::LeftRight, "Move" },
			{ ui::Prompt::Accept, "Enter" }, { ui::Prompt::Back, "Back" } };
		ui::hints(r, fonts_.small, hints, x + (w - ui::hints_width(fonts_.small, hints)) / 2, y + S(206));
#if !defined(PRISM_CONSOLE)
		ui::mouse_target(100, x, y, w, h);
#endif
	}

	if (!status_.empty()) {
		const std::string shown = fonts_.body.ellipsize(status_, S(1200));
		r.text(fonts_.body, shown, (W - fonts_.body.measure(shown)) / 2, H - S(96),
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	} else if (mode_ != PIN) {
		const std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Select" },
			{ ui::Prompt::Back, startup_ ? "Stay here" : "Back" } };
		ui::hints(r, fonts_.small, hints, (W - ui::hints_width(fonts_.small, hints)) / 2, H - S(96));
	}
	r.pop();
#if !defined(PRISM_CONSOLE)
	if (!startup_) ui::mouse_back_edge(tabs::rail_width()); // the rail strip is not drawn here
#endif
}
