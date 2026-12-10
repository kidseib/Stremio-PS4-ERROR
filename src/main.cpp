// Prism (formerly Stremio PS4): native PS4 client (OpenOrbis homebrew), also buildable on
// desktop with SDL2 for development. See README.md.

#include "core/data_migration.h"
#include "core/profile_controls.h"
#include "core/stremio.h"
#if !defined(PRISM_NO_TORRENT)
#include "torrent/cache.h"
#endif
#include "core/system_profile.h"
#include "providers/connection_store.h"
#include "net/artwork.h"
#include "net/http.h"
#include "net/images.h"
#if defined(_WIN32)
// With MSYS2's sdl2-compat, pkg-config links SDL2main, whose WinMain calls
// SDL_main. This header renames main() so that entry point exists.
#include <SDL2/SDL_main.h>
#endif

#include "platform/platform.h"
#include "render/font.h"
#include "render/renderer.h"
#include "ui/components.h"
#include "ui/home_screen.h"
#include "ui/login_screen.h"
#include "ui/prism.h"
#include "ui/player_screen.h"
#include "ui/profile_screen.h"
#include "ui/screensaver.h"
#include "ui/tab_bar.h"
#include "ui/theme.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {

const int WIDTH = 1920, HEIGHT = 1080;
const int HTTP_WORKERS = 4;
const double REPEAT_DELAY = 0.4, REPEAT_INTERVAL = 0.12;

// Turns held buttons into "pressed this frame" events, with TV-style
// auto-repeat for the directions.
class InputRepeater {
public:
	// `repeat_back` is only set by screens that opt in (the on-screen keyboard,
	// where Circle is backspace with hold-to-repeat).
	uint32_t update(uint32_t held, double now, bool repeat_back) {
		uint32_t pressed = held & ~previous_;
		const uint32_t repeatable = platform::DIRECTIONS | (repeat_back ? (uint32_t)platform::BUTTON_BACK : 0u);
		for (int bit = 0; bit < 32; bit++) {
			const uint32_t b = 1u << bit;
			if (!(repeatable & b)) {
				continue;
			}
			if (pressed & b) {
				next_repeat_[bit] = now + REPEAT_DELAY;
			} else if ((held & b) && now >= next_repeat_[bit]) {
				pressed |= b;
				next_repeat_[bit] = now + REPEAT_INTERVAL;
			}
		}
		previous_ = held;
		return pressed;
	}

private:
	uint32_t previous_ = 0;
	double next_repeat_[32] = {};
};

// 1.9.0: Prism does not require a Stremio account. Any enabled native
// connection is a complete way in; without either, sign-in remains the first
// screen because there is nothing to browse yet.
bool has_enabled_service() {
	for (const providers::Connection &connection : providers::store().all()) {
		if (connection.enabled) return true;
	}
	return false;
}

bool load_fonts(Fonts &f) {
	auto font = [](const char *file) { return platform::asset_path(std::string("fonts/") + file); };
	// Scripts Inter lacks (subtitles and titles), tried in this order; the
	// big CJK font is opened only when a Chinese/Japanese/Korean character
	// shows up.
	std::vector<std::string> fallbacks;
	for (const char *script : { "Arabic", "Hebrew", "Devanagari", "Bengali", "Tamil", "Telugu", "Malayalam", "Kannada",
				 "Gujarati", "Gurmukhi", "Sinhala", "Thai", "Lao", "Khmer", "Myanmar", "Armenian", "Georgian", "Ethiopic" }) {
		fallbacks.push_back(platform::asset_path(std::string("fonts/NotoSans") + script + "-SemiBold.ttf"));
	}
	fallbacks.push_back(platform::asset_path("fonts/NotoSansCJKsc-Medium.ttf"));
	Font::set_fallbacks(fallbacks);
	return f.page_header.load(font("Inter-Bold.ttf"), theme::size_page_header()) &&
			f.section.load(font("Inter-SemiBold.ttf"), theme::size_section_header()) &&
			f.card_title.load(font("Inter-Medium.ttf"), theme::size_card_title()) &&
			f.body.load(font("Inter-Regular.ttf"), theme::size_body()) &&
			f.small.load(font("Inter-Regular.ttf"), theme::size_small()) &&
			f.subtitle.load(font("Inter-SemiBold.ttf"), theme::SIZE_SUBTITLE);
}

} // namespace

int main(int argc, char **argv) {
	(void)argc;
	(void)argv;
	if (!platform::init(WIDTH, HEIGHT)) {
		platform::log("platform init failed");
		return 1;
	}
	// 1.6.1 keeps Prism's data in its own folder. Copy the user files the shared
	// 1.6.0 folder holds, once, without touching the original folder.
	{
		const migration::Result moved = migration::migrate_legacy_data(platform::legacy_data_dir(), platform::data_dir());
		if (moved.ran || !moved.complete) platform::log("data migration: %s", moved.detail.c_str());
	}
	// The folder holds the Stremio session and Jellyfin tokens; tighten files an
	// older build may have written with a default umask.
	platform::harden_data_dir(platform::data_dir());
	// Size the player to this machine before the renderer, fonts or network
	// start. It is bounded to about 0.25 s, logs every reading, and never
	// throws: an unreadable machine gets the balanced profile.
	system_profile::initialize();
	// The picture cache on disk: its index and its size come from the same
	// profile, so a small machine keeps a smaller folder.
	artwork::init();
	Renderer renderer;
	static Fonts fonts; // large (glyph atlases); keep off the stack
	bool ok = renderer.init(WIDTH, HEIGHT);
	platform::log("renderer init: %d", ok);
	theme::load_ui_scale();
	theme::load_palette();
	theme::load_prompt_style();
	tabs::load_rail_mode();
	ok = ok && load_fonts(fonts);
	platform::log("fonts: %d", ok);
	if (!providers::load_store()) {
		platform::log("connections file could not be read; the old copy is saved as %sconnections.json.bad", platform::data_dir().c_str());
	}
	ok = ok && http::init(HTTP_WORKERS);
	platform::log("http: %d", ok);
	if (!ok) {
		platform::log("startup failed");
		return 1;
	}

	Stremio &s = stremio();
	s.init();
#if !defined(PRISM_NO_TORRENT)
	// Where verified torrent pieces are kept on disk, under the profile's cap.
	// A seek far ahead and a rewatch then come from the disk, not the swarm.
	{
		const int cap_mb = profile_controls::current().torrent_cache_mb;
		torrent::cache::set(platform::data_dir() + "torrent-cache/", (uint64_t)cap_mb << 20);
		platform::log("torrent: disk cache %s, cap %d MiB", (platform::data_dir() + "torrent-cache/").c_str(), cap_mb);
	}
#endif
#if defined(STREMIO_DEV)
	if (!s.logged_in() && getenv("STREMIO_PS4_DEMO")) {
		s.start_demo();
		if (getenv("STREMIO_PS4_DEMO_PROFILES")) s.start_demo_profiles();
	}
#endif
	platform::log("Prism %s (unofficial Stremio client)", APP_VERSION);
	platform::log("ready");

	// Screen stack: Home at the bottom when there is a Stremio session or any
	// enabled native service, otherwise sign-in; Details and Player are pushed
	// on top. The stack is rebuilt whenever the session changes.
	struct Stack : Navigator {
		std::vector<std::unique_ptr<Screen>> screens;
		std::vector<std::unique_ptr<Screen>> to_push;
		int to_pop = 0;
		std::unique_ptr<Screen> new_root;
		void push(std::unique_ptr<Screen> screen) override { to_push.push_back(std::move(screen)); }
		void pop() override { to_pop++; }
		void replace_root(std::unique_ptr<Screen> screen) override { new_root = std::move(screen); }
		void apply() {
			if (new_root) {
				while (!screens.empty()) screens.pop_back();
				screens.push_back(std::move(new_root));
			}
			for (; to_pop > 0 && screens.size() > 1; to_pop--) screens.pop_back();
			to_pop = 0;
			for (auto &s : to_push) screens.push_back(std::move(s));
			to_push.clear();
		}
		void clear() {
			new_root.reset();
			to_push.clear();
			to_pop = 0;
			while (!screens.empty()) screens.pop_back(); // top first
		}
	} stack;
	int seen_auth_rev = -1;
	int seen_switch_rev = s.profile_switch_rev;
	Screen *shown = nullptr;
	int frames = 0;
	// Launch splash: the Prism lockup over the app for a moment, then it fades
	// out. It also covers the first profile/catalog requests.
	double splash_left = 1.7;
	InputRepeater input;
	// 1.8.6 screensaver: idle time is counted only away from playback. Any
	// controller input dismisses it and is consumed, so waking never also
	// activates the control under the cursor; the screen stack is untouched, so
	// the exact focus comes back.
	screensaver::Settings saver = screensaver::load();
	// Wall-clock inactivity: see screensaver::idle_seconds(). The splash time
	// counts, so the first activation is a full timeout after launch.
	double saver_reload = 0, last_activity = platform::now(), saver_since = 0;
	bool saver_active = false, saver_preview = false;
#if defined(_WIN32)
	Screen *mouse_owner = nullptr;
	int last_mouse_hit = -1;
#endif
	double last = platform::now();
	uint32_t held = 0;
	// The torrent cache cap belongs to the profile, so a profile switch must not
	// wait for a restart: look again every couple of seconds, which costs one
	// cached settings read.
	double next_cap_check = 0;
	while (platform::poll(held) && !platform::should_quit()) {
		const double now = platform::now();
		const double dt = std::min(now - last, 0.1);
		last = now;
#if !defined(PRISM_NO_TORRENT)
		if (now >= next_cap_check) {
			next_cap_check = now + 2.0;
			const uint64_t cap = (uint64_t)profile_controls::current().torrent_cache_mb << 20;
			if (cap != torrent::cache::max_bytes()) torrent::cache::set_cap(cap);
		}
#endif

		http::poll();
		// images::update() owns the playback gate (images::g_playback), so the
		// Stremio-only player flag must not decide this for provider playback.
		images::update();
		s.update(dt);
		if (s.auth_rev != seen_auth_rev) {
			const bool switched = s.profile_switch_rev != seen_switch_rev;
			seen_auth_rev = s.auth_rev;
			seen_switch_rev = s.profile_switch_rev;
			stack.clear(); // destroy old screens first (stops link polling / playback)
			shown = nullptr;
			if (s.logged_in()) {
				// A fresh session asks who is watching; a profile switch does not.
				if (!switched) s.request_startup_profile();
				if (s.startup_profile_pending()) {
					stack.screens.push_back(std::unique_ptr<Screen>(new ProfileScreen(fonts, stack, true)));
				} else {
					stack.screens.push_back(std::unique_ptr<Screen>(new HomeScreen(fonts, stack)));
				}
				s.refresh();
			} else if (has_enabled_service()) {
				// Signed out of Stremio, or never signed in: the native services are
				// still a complete library, so Prism opens Home instead of blocking
				// on an account it does not need.
				stack.screens.push_back(std::unique_ptr<Screen>(new HomeScreen(fonts, stack)));
			} else {
				stack.screens.push_back(std::unique_ptr<Screen>(new LoginScreen(fonts, stack)));
			}
		}

#if defined(STREMIO_DEV)
		if (frames == 0) {
			const char *fixture = getenv("PRISM_QA_FIXTURE");
			if (fixture && std::string(fixture).rfind("http://127.0.0.1:", 0) == 0) {
				PlayerScreen::Args args;
				args.provider_id = "local-qa-fixture";
				args.title = "Playback fixture";
				args.stream.source = StreamItem::URL;
				args.stream.url = fixture;
				stack.screens.push_back(std::make_unique<PlayerScreen>(fonts, stack, args));
			}
		}
#endif
		Screen &top = *stack.screens.back();
		uint32_t pressed = input.update(held, now, top.wants_back_repeat());
		if (held != 0) last_activity = now;
#if defined(_WIN32)
		const platform::Mouse &m = platform::mouse();
		const bool mouse_activity = m.moved || m.left_clicked || m.wheel != 0;
		if (mouse_activity) last_activity = now;
		if (&top != mouse_owner) {
			mouse_owner = &top;
			last_mouse_hit = -1;
			ui::mouse_begin_frame(); // old screen's targets must not be hit
		}
#endif

		saver_reload -= dt;
		if (saver_reload <= 0 && !dynamic_cast<PlayerScreen *>(&top)) { // settings changed elsewhere are picked up
			saver = screensaver::load();
			saver_reload = 2.0;
		}
		PlayerScreen *player = dynamic_cast<PlayerScreen *>(&top);
		if (!saver_active && screensaver::take_preview()) {
			saver_active = true;
			saver_since = now;
			saver_preview = true;
			last_activity = now;
		}
		if (saver_active && saver_preview && now - saver_since >= 8.0) {
			saver_active = false; // a preview returns on its own
			saver_preview = false;
			last_activity = now;
		}
#if defined(_WIN32)
		const bool mouse_wake = saver_active && mouse_activity;
#endif
		if (saver_active && (pressed != 0 || held != 0
#if defined(_WIN32)
					|| mouse_activity
#endif
					)) {
			// Consumed: the input only wakes Prism, so the control under the
			// cursor is not also activated. The stack and focus are untouched.
			saver_active = false;
			saver_preview = false;
			platform::log("screensaver: wake");
			pressed = 0;
			last_activity = now;
		}
		double saver_wait = saver.timeout_minutes * 60.0;
#if defined(STREMIO_DEV)
		// The desktop harness can shorten the wait to prove activation/wake.
		if (const char *fast = getenv("STREMIO_PS4_SAVER_SECONDS")) saver_wait = std::max(0.5, atof(fast));
#endif
		// Never over active playback. A paused player may rest only when the
		// owner allowed "While paused"; the overlay sits over the paused frame and
		// the player keeps its state. The PlayerScreen, not a service flag, is the
		// truth about what is on screen.
		const bool player_open = player != nullptr;
		const bool player_paused = player && player->paused();
		if (!saver_active && screensaver::should_activate(screensaver::idle_seconds(now, last_activity), saver_wait, saver, splash_left <= 0.0,
				player_open, player_paused)) {
			saver_active = true;
			saver_since = now;
			platform::log("screensaver: %s after %.1f s idle", screensaver::mode_name(saver.mode), now - last_activity);
		}
#if defined(_WIN32)
		bool injected_select = false;
		bool pointer_back = false;
		if (!mouse_wake && !saver_active) {
			const int hit = m.inside ? ui::mouse_hit(m.x, m.y) : -1;
			const bool back = hit == ui::MOUSE_BACK;
			pointer_back = back;
			if (back) {
				if (last_mouse_hit >= 0 && last_mouse_hit != ui::MOUSE_BACK) top.mouse_hover(-1);
				if (m.left_clicked) pressed |= platform::BUTTON_BACK;
			} else {
				if (hit >= 0 && (m.moved || hit != last_mouse_hit)) top.mouse_hover(hit);
				else if (hit < 0 && last_mouse_hit >= 0) top.mouse_hover(-1); // clear hover-only state
				if (m.left_clicked && hit >= 0) {
					top.mouse_down(hit, m.x, m.y);
					injected_select = top.mouse_click(hit);
				}
			}
			last_mouse_hit = hit;
			if (m.left_held && m.moved) top.mouse_drag(hit, m.x, m.y);
			if (m.left_up) top.mouse_up(hit, m.x, m.y);
			if (m.wheel != 0) top.mouse_wheel(m.wheel);
			// A right-click opens the context menu of whatever is under it.
			if (m.right_clicked) top.mouse_right_click(hit, m.x, m.y);
			// Hover and pressed tints, drawn after the screen below.
			ui::mouse_set_state(hit, hit, m.left_held);
		}
		if (injected_select) pressed |= platform::BUTTON_ACCEPT;
#endif
		platform::set_text_input_active(top.wants_text_input());
		top.update(dt, pressed);
		renderer.begin_frame(theme::BASE_100);
		if (!player_open) prism::theme_backdrop(renderer);
#if defined(_WIN32)
		ui::mouse_begin_frame();
#endif
		top.draw(renderer);
#if defined(_WIN32)
		ui::mouse_draw_states(renderer);
#endif
		if (saver_active) {
			const float fade = (float)std::min(1.0, (now - saver_since) / 0.6);
			screensaver::draw(renderer, fonts, saver, now - saver_since, fade);
		}
		if (splash_left > 0) {
			const float t = (float)(splash_left / 1.7);
			const float alpha = std::min(1.0f, t / 0.32f); // hold, then fade
			prism::splash(renderer, fonts, alpha, 1.0f - t);
			splash_left -= dt;
		}
#if defined(_WIN32)
		if (m.visible && m.inside && !saver_active && splash_left <= 0) {
			if (pointer_back) ui::mouse_draw_back_pointer(renderer, m.x, m.y);
			else ui::mouse_draw_pointer(renderer, m.x, m.y);
		}
#endif
		renderer.end_frame();
		platform::present();
		stack.apply();
		if (!stack.screens.empty() && stack.screens.back().get() != shown) {
			shown = stack.screens.back().get();
			shown->on_show();
#if defined(_WIN32)
			// A new screen may reuse the old address; never keep its hit id.
			mouse_owner = nullptr;
			last_mouse_hit = -1;
#endif
		}
		if (++frames == 1) platform::log("first frame drawn");
	}
#if !defined(STREMIO_PS4)
	std::_Exit(0); // skip static destructors that wait on worker threads
#endif
	return 0;
}
