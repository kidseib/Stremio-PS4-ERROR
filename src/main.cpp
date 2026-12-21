// Prism (formerly Stremio PS4): native PS4 client (OpenOrbis homebrew), also buildable on
// desktop with SDL2 for development. See README.md.

#include "core/data_migration.h"
#include "core/profile_controls.h"
#include "core/stremio.h"
#include "core/update.h"
#include "providers/connection_store.h"
#include "net/http.h"
#include "net/images.h"
#include "platform/platform.h"
#if defined(PRISM_SWITCH)
#include "platform/platform_switch.h" // the start-up trace the console shows on screen
#endif
#include "render/font.h"
#include "render/renderer.h"
#include "ui/components.h"
#include "ui/home_screen.h"
#include "ui/details_screen.h"
#include "ui/playback_intent.h"
#include "ui/login_screen.h"
#include "ui/prism.h"
#include "ui/player_screen.h"
#include "ui/profile_screen.h"
#include "ui/screensaver.h"
#include "ui/tab_bar.h"
#include "ui/theme.h"
#include "ui/youtube_account_screen.h"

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

// 1.9.13: the interface scale is a per-profile setting. Applying it after a
// sign-in, a sign-out or a profile switch gives that profile its own size, and
// rebuilding the font atlases keeps the text crisp at the new size.
void apply_profile_scale(Fonts &fonts) {
	const int chosen = profile_controls::current().ui_scale;
	if (chosen == theme::ui_scale_chosen()) return;
	theme::set_ui_scale(chosen);
	fonts.resize();
	platform::log("interface scale: %d%% (profile)", theme::ui_scale_percent());
}

// Older builds kept one global percentage in ui_scale.txt. Adopt it into the
// profile once, then remove the file so it cannot override a later choice.
void adopt_legacy_scale(int legacy_percent) {
	if (legacy_percent < theme::UI_SCALE_MIN) return;
	if (profile_controls::current().ui_scale != theme::UI_SCALE_AUTO) return;
	profile_controls::Settings settings = profile_controls::current();
	settings.ui_scale = legacy_percent;
	if (!profile_controls::save(settings)) return; // keep the file and try next launch
	theme::set_ui_scale(legacy_percent);
	theme::forget_legacy_ui_scale();
	platform::log("interface scale: adopted %d%% from ui_scale.txt", legacy_percent);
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

#if defined(PRISM_SWITCH)
// The start-up trace drawn over the first frames: every step the platform layer
// took, including a failure and its code, in the built-in font's fallback chain
// and also in sdmc:/switch/prism/boot.log. A black screen is then never silent.
void draw_boot_panel(Renderer &renderer, Fonts &fonts, double age, bool keep) {
	const int count = platform::boot_line_count();
	if (count <= 0) return;
	if (!keep && age > 14.0) return; // the trace is a start-up aid, not a permanent panel
	if (!fonts.small.loaded()) return; // no font file: the text console carries the list instead
	const float line_height = 26.0f;
	const float x = 40.0f, y = 40.0f;
	const float width = std::min(theme::canvas_w() - 2 * x, 1600.0f);
	renderer.rect(x, y, width, 18.0f + line_height * (float)count, Color{ 0.04f, 0.04f, 0.06f, 0.90f });
	for (int i = 0; i < count; i++) {
		const char *text = platform::boot_line(i);
		const std::string line(text ? text : "");
		const bool bad = line.find("FAILED") != std::string::npos || line.find("NOT ") != std::string::npos ||
				line.find("MISSING") != std::string::npos || line.find("WARNING") != std::string::npos;
		fonts.small.draw(renderer, line, x + 14.0f, y + 24.0f + line_height * (float)i,
				bad ? Color{ 1.0f, 0.42f, 0.42f, 1.0f } : Color{ 0.92f, 0.94f, 1.0f, 1.0f });
	}
}
#endif

int main(int argc, char **argv) {
	// Switch: argv[0] is the .nro the homebrew menu started, so the assets can
	// sit beside it. Other platforms ignore the call.
	platform::set_program_path(argc > 0 && argv ? argv[0] : nullptr);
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
	Renderer renderer;
	static Fonts fonts; // large (glyph atlases); keep off the stack
	bool ok = renderer.init(WIDTH, HEIGHT);
	platform::log("renderer init: %d", ok);
#if defined(PRISM_SWITCH)
	platform::boot_note("renderer: %s", ok ? "ready" : "FAILED, see the shader lines above");
#endif
	// The legacy global file is read first only so the very first font atlas is
	// built at the size the owner already had; the profile's choice replaces it
	// below, once the session knows which profile is active.
	const int legacy_scale = theme::load_legacy_ui_scale();
	theme::set_ui_scale(legacy_scale);
	theme::load_palette();
	// 2.0.5: the prompt set is read before the first frame. A saved choice of
	// pad glyphs is used, and the log says which set is on screen.
	theme::load_prompt_style();
	platform::log("prompts: %s", theme::prompt_style_note());
	tabs::load_rail_mode();
	ok = ok && load_fonts(fonts);
	platform::log("fonts: %d", ok);
	providers::load_store();
	ok = ok && http::init(HTTP_WORKERS);
	platform::log("http: %d", ok);
#if defined(PRISM_SWITCH)
	platform::boot_note("start-up: %s", ok ? "all steps done, drawing the UI" : "FAILED, holding this list");
#endif
	if (!ok) {
		platform::log("startup failed");
#if defined(PRISM_SWITCH)
		// Drawing here may be impossible (a shader failed), so the same list goes
		// back to the text console as well, where nothing but libnx is needed.
		if (!ok) platform::boot_console_retry();
#endif
		for (;;) { // keep the process alive on PS4 so the log can be read
			uint32_t held;
			if (!platform::poll(held) || platform::should_quit()) {
				return 1;
			}
#if defined(PRISM_SWITCH)
			renderer.begin_frame(theme::BASE_100);
			draw_boot_panel(renderer, fonts, 0.0, true);
			renderer.end_frame();
#endif
			platform::present();
		}
	}

	Stremio &s = stremio();
	s.init();
	adopt_legacy_scale(legacy_scale);
	apply_profile_scale(fonts);
#if defined(STREMIO_DEV)
	if (!s.logged_in() && getenv("STREMIO_PS4_DEMO")) {
		s.start_demo();
		if (getenv("STREMIO_PS4_DEMO_PROFILES")) s.start_demo_profiles();
	}
#endif
	platform::log("Prism %s (unified media center)", APP_VERSION);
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
		void replace_player_with_details(std::unique_ptr<Screen> screen) override {
			const bool underlying_details = screens.size() >= 2 &&
				dynamic_cast<PlayerScreen *>(screens.back().get()) &&
				dynamic_cast<DetailsScreen *>(screens[screens.size() - 2].get());
			to_pop += playback_intent::autoplay_pop_count(underlying_details, screens.size() > 2);
			to_push.push_back(std::move(screen));
		}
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
	// PRISM_TRACE=1 prints a frame heartbeat on every platform, so "is it
	// drawing?" is answered by a moving frame number even while nobody moves
	// the pointer.
	const bool trace_enabled = std::getenv("PRISM_TRACE") != nullptr;
#if defined(_WIN32)
	// The target under the pointer last frame, so hover is sent only on change.
	int mouse_over = -1;
	const bool g_mouse_log_ui = getenv("PRISM_MOUSE_LOG") != nullptr;
#endif
	// Launch splash: the Prism lockup over the app for a moment, then it fades
	// out. It also covers the first profile/catalog requests.
	double splash_left = 1.7;
#if defined(PRISM_SWITCH)
	double boot_panel_since = -1.0; // start of the on-screen start-up trace
#endif
	InputRepeater input;
	// 1.8.6 screensaver: idle time is counted only away from playback. Any
	// controller input dismisses it and is consumed, so waking never also
	// activates the control under the cursor; the screen stack is untouched, so
	// the exact focus comes back.
	screensaver::Settings saver = screensaver::load();
	// Wall-clock inactivity: see screensaver::idle_seconds(). The splash time
	// counts, so the first activation is a full timeout after launch.
	double saver_reload = 0, saver_since = 0;
	screensaver::IdleTracker idle;
	screensaver::WakeInput wake_input;
	bool saver_active = false, saver_preview = false;
	double last = platform::now();
	uint32_t held = 0;
	while (platform::poll(held) && !platform::should_quit()) {
		const double now = platform::now();
		const double dt = std::min(now - last, 0.1);
		last = now;

		http::poll();
		// images::update() owns the playback gate (images::g_playback), so the
		// Stremio-only player flag must not decide this for provider playback.
		images::update();
		s.update(dt);
		if (s.auth_rev != seen_auth_rev) {
			const bool switched = s.profile_switch_rev != seen_switch_rev;
			seen_auth_rev = s.auth_rev;
			seen_switch_rev = s.profile_switch_rev;
			// A new sign-in, a sign-out or a profile switch: the new profile's own
			// interface scale applies before its screens are built.
			apply_profile_scale(fonts);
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
#if defined(_WIN32)
				// Test hook, desktop only: PRISM_START=profile opens the profile page at
				// once, so a screenshot run does not depend on where the pointer is.
				// PRISM_START=youtube opens the YouTube account page the same way.
				if (const char *want = std::getenv("PRISM_START"); want) {
					const std::string start = want;
					if (start == "profile")
						stack.screens.push_back(std::unique_ptr<Screen>(new ProfileScreen(fonts, stack, true)));
					else if (start == "youtube")
						stack.screens.push_back(std::unique_ptr<Screen>(new YouTubeAccountScreen(fonts, stack, true)));
				}
#endif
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
#if defined(_WIN32)
		// The pointer drives the same actions as the pad. The targets were
		// collected during the last draw, so the hit test is one lookup; a click
		// that means "Select" only adds the Accept bit, and the screen's own
		// console logic runs unchanged.
		// A window resize or an interface-scale change leaves that list measured
		// for the old window until the next draw. Drop it, so a click in that
		// frame hits nothing instead of the control that used to be there.
		static float sized_w = 0, sized_h = 0;
		static int sized_scale = -1;
		if (sized_w != theme::canvas_w() || sized_h != theme::canvas_h() ||
				sized_scale != theme::ui_scale_percent()) {
			sized_w = theme::canvas_w();
			sized_h = theme::canvas_h();
			sized_scale = theme::ui_scale_percent();
			ui::mouse_begin_frame();
		}
		const platform::Mouse &mouse = platform::mouse();
		const int over = mouse.inside ? ui::mouse_hit(mouse.x, mouse.y) : -1;
		ui::mouse_set_state(over, over, mouse.left_held);
#if !defined(PRISM_CONSOLE)
		// 2.0.2: the pointer shows what is under it: the Prism mark on empty
		// space, a hand on a control, an I-beam on a field that takes typing.
		platform::set_pointer(over < 0 ? platform::Pointer::Arrow
				: (ui::mouse_is_text(over) ? platform::Pointer::Text : platform::Pointer::Hand));
#endif
		if (over != mouse_over) {
			mouse_over = over;
			top.mouse_hover(over);
		}
		if (mouse.right_clicked && over >= 0) top.mouse_right_click(over, mouse.x, mouse.y);
		// Press, drag and release: a slider follows the held pointer, the same
		// way the player's progress bar does on the console.
		if (mouse.left_clicked) top.mouse_down(over, mouse.x, mouse.y);
		// 2.0.6: every frame the button is held, because Windows does not report a
		// relative motion for every move, so a seek bar drag would stop updating.
		// A screen that owns a draggable control reads the position itself.
		if (mouse.left_held) top.mouse_drag(over, mouse.x, mouse.y);
		if (mouse.left_up) top.mouse_up(over, mouse.x, mouse.y);
		if (mouse.left_clicked) {
			bool accept_click = top.mouse_click(over);
			// A rail row opens on one click, exactly as Select on that row does.
			if (!accept_click && over >= tabs::TabBar::MOUSE_BASE) {
				top.mouse_hover(over);
				accept_click = true;
			}
			if (g_mouse_log_ui) {
				platform::log("mouse click target %d accept %d at %.0f,%.0f (%d targets)", over,
						accept_click ? 1 : 0, mouse.x, mouse.y, ui::mouse_count());
				if (over < 0) { // say what was on screen where the click landed
					int shown = 0;
					for (int i = 0; i < ui::mouse_count() && shown < 8; i++) {
						int id = -1;
						float x = 0, y = 0, w = 0, h = 0;
						if (!ui::mouse_rect(i, id, x, y, w, h) || id >= tabs::TabBar::MOUSE_BASE) continue;
						platform::log("  on screen: target %d rect %.0f,%.0f %.0fx%.0f", id, x, y, w, h);
						shown++;
					}
				}
			}
			if (g_mouse_log_ui) {
				// The rail draws last and covers the page, so name its rows too: a
				// click that misses must show what the rail really covers.
				int seen = 0;
				for (int i = 0; i < ui::mouse_count() && seen < 24; i++) {
					int id = -1;
					float x = 0, y = 0, w = 0, h = 0;
					if (!ui::mouse_rect(i, id, x, y, w, h) || id < tabs::TabBar::MOUSE_BASE) continue;
					platform::log("  rail row: target %d rect %.0f,%.0f %.0fx%.0f", id, x, y, w, h);
					seen++;
				}
			}
			if (accept_click) pressed |= platform::BUTTON_ACCEPT;
		}
		if (mouse.wheel != 0) top.mouse_wheel(mouse.wheel);
#endif
		auto activity = top.saver_activity();
		idle.observe(now, activity, held != 0);

		saver_reload -= dt;
		if (saver_reload <= 0 && !dynamic_cast<PlayerScreen *>(&top)) { // settings changed elsewhere are picked up
			saver = screensaver::load();
			saver_reload = 2.0;
		}
		PlayerScreen *player = dynamic_cast<PlayerScreen *>(&top);
		if (!screensaver::allows_idle(activity, saver)) {
			saver_active = false;
			saver_preview = false;
		}
		const bool preview_requested = screensaver::take_preview();
		if (!saver_active && preview_requested && screensaver::allows_idle(activity, saver)) {
			saver_active = true;
			saver_since = now;
			saver_preview = true;
			idle.observe(now, activity, true);
		}
		if (saver_active && saver_preview && now - saver_since >= 8.0) {
			saver_active = false; // a preview returns on its own
			saver_preview = false;
			idle.observe(now, activity, true);
		}
		const bool waking = saver_active && (pressed != 0 || held != 0);
		if (wake_input.consume(saver_active, held != 0, pressed != 0)) pressed = 0;
		if (waking) {
			// Consumed: the press only wakes Prism, so the control under the
			// cursor is not also activated. The stack and focus are untouched.
			saver_active = false;
			saver_preview = false;
			platform::log("screensaver: controller wake");
			pressed = 0;
			idle.observe(now, activity, true);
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
		if (!saver_active && screensaver::allows_idle(activity, saver) &&
				screensaver::should_activate(idle.seconds(now), saver_wait, saver, splash_left <= 0.0, false, false)) {
			saver_active = true;
			saver_since = now;
			platform::log("screensaver: %s after %.1f s idle", screensaver::mode_name(saver.mode), idle.seconds(now));
		}
		top.update(dt, pressed);
		// 2.0.0: the updater only runs while nothing is playing, and it closes the
		// app once the new version has been handed to the installer.
		update::set_busy(dynamic_cast<PlayerScreen *>(&top) != nullptr);
		update::tick(now);
		if (update::take_quit()) {
			platform::log("update: closing so the installer can replace this version");
			break;
		}
		// An update may begin playback or resume a paused video this frame.
		activity = top.saver_activity();
		idle.observe(now, activity);
		if (!screensaver::allows_idle(activity, saver)) {
			saver_active = false;
			saver_preview = false;
		}
#if defined(_WIN32)
		// Draw at the window's own pixel size. The canvas, the projection and the
		// pointer all become the client area in device pixels, so the layout is
		// computed for the room that is really there: no stretch, no letterbox,
		// no black strip, and text drawn at 4K is 4K text.
		static int canvas_px_w = 0, canvas_px_h = 0;
		int win_w = 0, win_h = 0;
		platform::window_pixels(win_w, win_h);
		if (win_w != canvas_px_w || win_h != canvas_px_h) {
			canvas_px_w = win_w;
			canvas_px_h = win_h;
			theme::set_canvas((float)win_w, (float)win_h);
			platform::set_logical_size(win_w, win_h);
			renderer.set_logical_size(win_w, win_h);
			fonts.resize(); // glyphs at the new pixel size
			platform::log("canvas %dx%d (window pixels)", win_w, win_h);
		}
#endif
		renderer.begin_frame(theme::BASE_100);
#if defined(_WIN32)
		ui::mouse_begin_frame(); // this draw collects the click targets
#endif
		if (!player_open) prism::theme_backdrop(renderer);
		top.draw(renderer);
#if defined(_WIN32)
		// The hover and press tints, then Prism's own arrow at the pointer.
		ui::mouse_draw_states(renderer);
		// The outlines are a test aid only: absent from a normal run, and off when
		// the variable is empty or "0" so a leftover "0" cannot switch them on.
		static const char *hits_flag = std::getenv("PRISM_DEBUG_HITS");
		const bool debug_hits = hits_flag && *hits_flag && std::string(hits_flag) != "0";
		if (debug_hits) ui::mouse_draw_debug(renderer);
		// 2.0.3: no pointer is drawn here any more. The window itself carries the
		// Prism cursor (platform::set_pointer), so drawing a sprite at the pointer
		// position put two pointers on the screen at once.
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
		if (const char *shot = std::getenv("PRISM_SHOT")) {
			// Save one BMP per layout size, but only after the size has been stable for
			// a few frames, so the picture is the settled layout and not a frame in
			// the middle of a resize.
			static int pending_w = 0, pending_h = 0, settle = 0, saved = 0;
			// A run may save at most this many frames: a capture loop that keeps
			// writing cannot spin forever and starve the frame it is meant to show.
			const int shot_limit = 12;
			const int w = (int)theme::canvas_w(), h = (int)theme::canvas_h();
			if (*shot) {
				if (w != pending_w || h != pending_h) {
					pending_w = w;
					pending_h = h;
					settle = 12;
				} else if (settle > 0 && --settle == 0 && saved < shot_limit) {
					const std::string path = std::string(shot) + "/prism_" + std::to_string(w) + "x" + std::to_string(h) + ".bmp";
					if (renderer.save_frame(path)) platform::log("shot %s", path.c_str());
					if (++saved == shot_limit) platform::log("shot done, %d frames saved", saved);
				}
			}
		}
		renderer.end_frame();
#if defined(PRISM_SWITCH)
		// The trace stays over the UI for its first seconds, then goes away.
		if (boot_panel_since < 0) boot_panel_since = now;
		draw_boot_panel(renderer, fonts, now - boot_panel_since, false);
#endif
		platform::present();
		stack.apply();
		if (!stack.screens.empty() && stack.screens.back().get() != shown) {
			shown = stack.screens.back().get();
			shown->on_show();
		}
		if (++frames == 1) platform::log("first frame drawn");
		// PRISM_TRACE=1 prints a heartbeat twice a second, so "is it drawing?" is
		// answered by a moving frame number even while nobody moves the pointer.
		if (trace_enabled) {
			static double last_trace = 0;
			if (now - last_trace >= 0.5) {
				last_trace = now;
				platform::log("trace frame=%d canvas=%dx%d", frames, (int)theme::canvas_w(), (int)theme::canvas_h());
			}
		}
	}
#if !defined(PRISM_CONSOLE)
	std::quick_exit(0);
#endif
	return 0;
}
