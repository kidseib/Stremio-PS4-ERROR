#include "settings_screen.h"

#include "about_screen.h"
#include "display_settings_screen.h"

#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../core/update.h"
#include "../providers/connection_store.h"
#include "../platform/platform.h"
#include "../video/video_player.h"
#include "components.h"
#include "nav_policy.h"
#include "connected_services_screen.h"
#include "profile_controls_screen.h"
#include "profile_screen.h"
#include "theme.h"

#include <algorithm>
#include <iterator>

namespace {
using theme::S;
float margin_x() { return tabs::content_left(); }
// A large interface scale narrows this column instead of pushing it past the
// window's right edge; the label and value ellipsize inside it.
float item_w() { return std::max(S(240), std::min(S(900), tabs::content_right() - margin_x())); }
float item_h() { return S(84); }
float item_gap() { return S(16); }
float items_top() { return S(140); }
const float SIGN_OUT_CONFIRM_SECONDS = 3.0f;
class CatalogSettingsScreen final : public Screen {
public:
	CatalogSettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {}

	void update(double, uint32_t pressed) override {
		auto &s = stremio();
		if (s.switching_profile()) return;
		if (pressed & platform::BUTTON_BACK) {
			if (mode_ == Menu) nav_.pop();
			else mode_ = mode_ == Pin ? Profiles : Menu;
			return;
		}
		const int step = (pressed & platform::BUTTON_DOWN ? 1 : 0) - (pressed & platform::BUTTON_UP ? 1 : 0);
		if (mode_ == Catalogs) {
			const auto size = static_cast<int>(s.board_status().catalogs.size());
			const int page = (pressed & platform::BUTTON_RIGHT ? 1 : 0) - (pressed & platform::BUTTON_LEFT ? 1 : 0);
			cursor_ = std::clamp(cursor_ + step + page * 7, 0, std::max(0, size - 1));
		} else if (mode_ == Profiles) {
			const auto profiles = s.profiles();
			if (profiles.empty()) return;
			cursor_ = std::clamp(cursor_ + step, 0, static_cast<int>(profiles.size()) - 1);
			if ((pressed & platform::BUTTON_ACCEPT) && !profiles[cursor_].selected) {
				profile_ = profiles[cursor_].id;
				if (profiles[cursor_].pin) {
					mode_ = Pin;
					digits_ = "0000";
					digit_ = 0;
				} else {
					s.switch_profile(profile_, "");
				}
			}
		} else if (mode_ == Pin) {
			if (pressed & platform::BUTTON_LEFT) digit_ = std::max(0, digit_ - 1);
			if (pressed & platform::BUTTON_RIGHT) digit_ = std::min(3, digit_ + 1);
			digits_[digit_] = static_cast<char>('0' + (digits_[digit_] - '0' - step + 10) % 10);
			if (pressed & platform::BUTTON_ACCEPT) {
				s.switch_profile(profile_, digits_);
				digits_.assign(4, '0');
			}
		} else {
			menu_ = std::clamp(menu_ + step, 0, 4);
			if (!(pressed & platform::BUTTON_ACCEPT)) return;
			status_.clear();
			switch (menu_) {
			case 0: s.refresh_catalogs(); break;
			case 1: mode_ = Catalogs; cursor_ = 0; break;
			case 2:
				status_ = s.clear_catalog_cache() ? "Catalog cache cleared" : "Could not clear catalog cache";
				break;
			case 3:
				status_ = s.export_diagnostics() ? "Saved to " + platform::data_dir() + "diagnostics.txt" : "Could not export diagnostics";
				break;
			case 4: mode_ = Profiles; cursor_ = 0; break;
			}
		}
	}

	void draw(Renderer &r) override {
		auto &s = stremio();
		const auto &b = s.board_status();
		const char *title = mode_ == Profiles ? "Switch Stremio profile" : mode_ == Pin ? "Profile PIN" :
				mode_ == Catalogs ? "Catalog Status" : "Add-ons & Catalogs";
		r.text(fonts_.page_header, title, margin_x(), S(92), theme::BASE_CONTENT);
		line(r, "Active profile  " + s.profile_label(), S(143));
		if (mode_ == Profiles || mode_ == Pin) {
			draw_profiles(r);
			return;
		}
		size_t visible = 0, hidden = 0, unmatched = 0, failed = 0;
		for (const auto &catalog : b.catalogs) {
			visible += catalog.visible;
			hidden += catalog.hidden;
			unmatched += catalog.unmatched;
			failed += catalog.failed;
		}
		line(r, "Installed " + std::to_string(b.catalogs.size()) + " from " + std::to_string(b.installed_addons) +
				" add-ons    Visible " + std::to_string(visible) + "    Hidden " + std::to_string(hidden) +
				"    Unmatched " + std::to_string(unmatched) + "    Failed " + std::to_string(failed), S(192));
		line(r, b.source + "  |  " + b.message, S(235), b.source != "Live account" || !s.board_error().empty());
		line(r, "Last complete live sync  " + (b.last_success > 0 ? format_time(b.last_success) : "Never") +
				"    Invalid weights " + std::to_string(b.invalid_weights), S(278));
		if (mode_ == Catalogs) {
			draw_catalogs(r);
		} else {
			const char *labels[] = { "Refresh Add-ons & Catalogs", "Check Catalog Status", "Clear catalog cache",
				"Export sanitized diagnostics", "Switch Stremio profile" };
			// The menu starts under the three status lines and shows the rows that
			// fit above the footer; the focused row is always one of them.
			const float top = body_top() + S(3 * 43 + 20);
			int first = 0, visible = 0;
			window(top, 5, menu_, S(64), first, visible);
			const float y0 = std::min(top, body_bottom() - visible * S(64));
			for (int i = first; i < first + visible; ++i) choice(r, labels[i], y0 + (i - first) * S(64), i == menu_);
#if !defined(STREMIO_PS4)
			// The menu rows are click targets, measured from the same rectangle.
			for (int i = first; i < first + visible; ++i)
				ui::mouse_target(MOUSE_MENU + i, margin_x(), y0 + (i - first) * S(64), row_w(), S(52));
#endif
			if (!status_.empty()) line(r, status_, footer_y() - S(26));
		}
#if defined(STREMIO_PS4)
		line(r, mode_ == Catalogs ? "D-pad  Browse / Page     Circle  Back" : "Cross  Select     Circle  Back", footer_y());
#else
		// The PC names its own keys: no pad words on a keyboard footer.
		const std::string back = ui::prompt_name(ui::Prompt::Back);
		line(r, (mode_ == Catalogs ? std::string("Arrows  Browse / Page")
											: std::string(ui::prompt_name(ui::Prompt::Accept)) + "  Select") +
						"     " + back + "  Back", footer_y());
#endif
	}

private:
	// The page's own column: the window's content area, never a fixed 1920.
	float row_w() const { return std::max(S(240), tabs::content_right() - margin_x()); }
	// The page's own height: the header and the footer stay put, and the rows
	// between them are the ones that fit. At 200% in a short window the list
	// shows fewer rows instead of drawing over the footer.
	float body_top() const { return S(150); }
	float footer_y() const { return theme::canvas_h() - S(46); }
	float body_bottom() const { return footer_y() - S(28); }
	// First row to draw and how many, keeping `selected` inside the window.
	void window(float top, int count, int selected, float pitch, int &first, int &visible) const {
		const float room = std::max(S(52), body_bottom() - top);
		const int fits = std::max(1, (int)(room / pitch));
		visible = std::min(count, fits);
		first = std::clamp(selected - visible + 1, 0, std::max(0, count - visible));
	}

	// y is in canvas pixels, so a caller can place a line from the window.
	void line(Renderer &r, const std::string &value, float y, bool warning = false) {
		r.text(fonts_.small, fonts_.small.ellipsize(value, row_w()), margin_x(),
				y, warning ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}

	void choice(Renderer &r, const std::string &value, float y, bool selected) {
		r.rounded_rect(margin_x(), y, row_w(), S(52), theme::radius_field(),
				selected ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200);
		r.text(fonts_.body, fonts_.body.ellipsize(value, row_w() - S(36)),
				margin_x() + S(18), y + S(34), theme::BASE_CONTENT);
	}

	void draw_profiles(Renderer &r) {
		const auto &s = stremio();
		if (mode_ == Pin) {
			std::string display;
			for (int i = 0; i < 4; ++i) {
				display += i == digit_ ? "[" + digits_.substr(i, 1) + "]   " : "*   ";
			}
			choice(r, display, body_top(), true);
#if defined(STREMIO_PS4)
			line(r, "Up / Down  Change digit     Left / Right  Move     Cross  Submit     Circle  Back",
					body_top() + S(78));
#else
			line(r, "Up / Down  Change digit     Left / Right  Move     " +
							std::string(ui::prompt_name(ui::Prompt::Accept)) + "  Submit     " +
							ui::prompt_name(ui::Prompt::Back) + "  Back", body_top() + S(78));
#endif
		} else {
			const auto profiles = s.profiles();
			const int count = std::min<int>(8, (int)profiles.size());
			float top = body_top();
			if (profiles.size() < 2) {
				line(r, "The current sign-in has no other available profiles.", top);
				top += S(56);
			}
			int first = 0, visible = 0;
			window(top, count, cursor_, S(55), first, visible);
			const float y0 = std::min(top, body_bottom() - visible * S(55));
			for (int i = first; i < first + visible; ++i) {
				const auto &p = profiles[i];
				choice(r, p.name + (p.selected ? "  (active)" : p.pin ? "  (PIN)" : ""), y0 + (i - first) * S(55),
						i == cursor_);
#if !defined(STREMIO_PS4)
			// Each profile row is a click target, from the same rectangle.
			for (int i = first; i < first + visible; ++i)
				ui::mouse_target(MOUSE_PROFILE + i, margin_x(), y0 + (i - first) * S(55), row_w(), S(52));
#endif
			}
		}
		if (s.switching_profile()) line(r, "Authenticating profile...", footer_y() - S(26));
		else if (!s.profile_error().empty()) line(r, s.profile_error(), footer_y() - S(26), true);
#if defined(STREMIO_PS4)
		line(r, "Circle  Back", footer_y());
#else
		line(r, std::string(ui::prompt_name(ui::Prompt::Back)) + "  Back", footer_y());
#endif
	}

	void draw_catalogs(Renderer &r) {
		const auto &rows = stremio().board_status().catalogs;
		if (rows.empty()) {
			line(r, "No catalog data. Refresh Add-ons & Catalogs to try again.", body_top() + S(24));
			return;
		}
		const int selected = std::min(cursor_, static_cast<int>(rows.size()) - 1);
		// The two detail lines take the bottom of the body; the list gets the rest.
		const float detail_h = S(62);
		const float top = body_top() + S(3 * 43 + 20);
		const float list_bottom = std::max(top + S(56), body_bottom() - detail_h);
		const int fits = std::max(1, (int)((list_bottom - top) / S(56)));
		const int visible = std::min((int)rows.size(), fits);
		const int first = std::clamp(selected - visible + 1, 0, std::max(0, (int)rows.size() - visible));
		const float y0 = std::min(top, list_bottom - visible * S(56));
		for (int i = first; i < first + visible; ++i) {
			const auto &row = rows[i];
			const char *state = row.hidden ? "Hidden" : row.failed ? "Failed" : row.visible ? "Visible" : "Not shown";
			std::string title = row.addon + "  /  " + row.title + "  |  " + state;
			if (row.order) title += "  #" + std::to_string(row.order);
			choice(r, title, y0 + (i - first) * S(56), i == selected);
		}
#if !defined(STREMIO_PS4)
		// Each catalog row is a click target, from the same rectangle.
		for (int i = first; i < first + visible; ++i)
			ui::mouse_target(MOUSE_CATALOG + i, margin_x(), y0 + (i - first) * S(56), row_w(), S(52));
#endif
		const auto &row = rows[selected];
		line(r, std::to_string(selected + 1) + " / " + std::to_string(rows.size()) + "  |  " + row.name +
				"  |  " + row.type + " / " + row.id, body_bottom() - S(46));
		line(r, row.mapping + (row.weight ? "  |  signed weight " + std::to_string(row.weight) : ""),
				body_bottom() - S(16));
	}

	enum Mode { Menu, Catalogs, Profiles, Pin };
#if !defined(STREMIO_PS4)
	// The PC pointer: the menu, the catalog list and the profile list are click
	// targets, and the wheel walks whichever one is on screen.
	void mouse_hover(int target) override {
		const int menu = target - MOUSE_MENU, catalog = target - MOUSE_CATALOG, profile = target - MOUSE_PROFILE;
		if (mode_ == Menu && menu >= 0 && menu <= 4) menu_ = menu;
		else if (mode_ == Catalogs && catalog >= 0 && catalog < 200) cursor_ = catalog;
		else if (mode_ == Profiles && profile >= 0 && profile < 64) cursor_ = profile;
	}
	bool mouse_click(int target) override {
		const int menu = target - MOUSE_MENU, catalog = target - MOUSE_CATALOG, profile = target - MOUSE_PROFILE;
		if (mode_ == Menu && menu >= 0 && menu <= 4) {
			menu_ = menu;
			return true; // the Accept path runs the item, as Cross does
		}
		if (mode_ == Catalogs && catalog >= 0 && catalog < 200) {
			cursor_ = catalog;
			return false; // the list only moves its highlight
		}
		if (mode_ == Profiles && profile >= 0 && profile < 64) {
			cursor_ = profile;
			return true; // the Accept path switches profile, as Cross does
		}
		return false;
	}
	void mouse_wheel(float delta) override {
		if (delta == 0) return;
		const int step = delta > 0 ? -1 : 1;
		if (mode_ == Menu) {
			menu_ = std::clamp(menu_ + step, 0, 4);
		} else if (mode_ == Catalogs) {
			const int size = (int)stremio().board_status().catalogs.size();
			cursor_ = std::clamp(cursor_ + step, 0, std::max(0, size - 1));
		} else if (mode_ == Profiles) {
			const int size = (int)stremio().profiles().size();
			if (size > 0) cursor_ = std::clamp(cursor_ + step, 0, size - 1);
		}
	}
	static const int MOUSE_MENU = 16300;    // + menu row
	static const int MOUSE_CATALOG = 16400; // + catalog row
	static const int MOUSE_PROFILE = 16700; // + profile row
#endif
	Fonts &fonts_;
	Navigator &nav_;
	Mode mode_ = Menu;
	int menu_ = 0, cursor_ = 0, digit_ = 0;
	std::string status_, profile_, digits_;
};
class PlaybackSettingsScreen final : public Screen {
public:
	PlaybackSettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav), settings_(smart::load_settings()) {}

	void update(double, uint32_t pressed) override {
		if (pressed & platform::BUTTON_BACK) {
			if (editing_) editing_ = false;
			else nav_.pop();
			return;
		}
		if (!editing_) {
			if (pressed & platform::BUTTON_ACCEPT) editing_ = true;
			return;
		}
		if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
		if (pressed & platform::BUTTON_DOWN) selected_ = std::min(3, selected_ + 1);
		if (!(pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_LEFT | platform::BUTTON_RIGHT))) return;
		switch (selected_) {
		case 0: settings_.sorting = !settings_.sorting; break;
		case 1: {
			const int choices[] = { 0, 480, 720, 1080 };
			const int current = static_cast<int>(std::find(std::begin(choices), std::end(choices), settings_.preferred_height) - choices);
			settings_.preferred_height = choices[(current + (pressed & platform::BUTTON_LEFT ? 3 : 1)) % 4];
			break;
		}
		case 2: settings_.hide_unsupported = !settings_.hide_unsupported; break;
		case 3: settings_.fallback = !settings_.fallback; break;
		}
		save_error_ = !smart::save_settings(settings_);
	}

	void draw(Renderer &r) override {
		r.text(fonts_.page_header, editing_ ? "Smart Stream Selection" : "Playback", margin_x(), S(96), theme::BASE_CONTENT);
		if (editing_) {
			row(r, "Stream sorting", settings_.sorting ? "Compatibility first" : "Add-on order", 0);
			row(r, "Preferred resolution", settings_.preferred_height ? std::to_string(settings_.preferred_height) + "p" : "Auto (up to 1080p)", 1);
			row(r, "Compatibility filtering", settings_.hide_unsupported ? "Hide known unsupported" : "Show all", 2);
			row(r, "Automatic fallback", settings_.fallback ? "On" : "Off", 3);
			if (save_error_) r.text(fonts_.small, "Could not save playback preferences", margin_x(), S(610), theme::ERROR);
		} else {
			row(r, "Smart Stream Selection", "", 0);
		}
#if defined(STREMIO_PS4)
		r.text(fonts_.small, "Cross  Select     Circle  Back", margin_x(), S(750), theme::BASE_CONTENT_MUTED);
#else
		r.text(fonts_.small, std::string(ui::prompt_name(ui::Prompt::Accept)) + "  Select     " +
						ui::prompt_name(ui::Prompt::Back) + "  Back", margin_x(), S(750), theme::BASE_CONTENT_MUTED);
#endif
	}
private:
	void row(Renderer &r, const char *label, const std::string &value, int i) {
		const float y = items_top() + i * (item_h() + item_gap());
		const auto background = selected_ == i ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200;
		r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), background);
		r.text(fonts_.card_title, label, margin_x() + S(28), y + S(52), theme::BASE_CONTENT);
		r.text(fonts_.body, value, margin_x() + item_w() - S(28) - fonts_.body.measure(value), y + S(52), theme::BASE_CONTENT_MUTED);
#if !defined(STREMIO_PS4)
		// The row is a click target, measured from the same rectangle.
		ui::mouse_target(MOUSE_ROW + i, margin_x(), y, item_w(), item_h());
#endif
	}

#if !defined(STREMIO_PS4)
	// The PC pointer: a click selects a row and runs it, the wheel moves.
	void mouse_hover(int target) override {
		if (target < MOUSE_ROW) return;
		const int row = target - MOUSE_ROW;
		if (row >= 0 && row < 4) selected_ = row;
	}
	bool mouse_click(int target) override {
		if (target < MOUSE_ROW) return false;
		const int row = target - MOUSE_ROW;
		if (row < 0 || row >= 4) return false;
		selected_ = row;
		return true; // the Accept path changes the value, as Cross does
	}
	void mouse_wheel(float delta) override {
		if (delta == 0) return;
		selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, 3);
	}
	static const int MOUSE_ROW = 16100; // + row index
#endif

	Fonts &fonts_;
	Navigator &nav_;
	smart::Settings settings_;
	bool editing_ = false, save_error_ = false;
	int selected_ = 0;
};

// 1.9.0: the four built-in Home rows can each be turned off. This is a
// presentation choice, not a restriction: browsing, search, Library, Discover
// and every add-on catalog remain available.
class HomeRowsScreen final : public Screen {
public:
	HomeRowsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav), settings_(profile_controls::current()) {}

	void update(double, uint32_t pressed) override {
		if (pressed & platform::BUTTON_BACK) {
			nav_.pop();
			return;
		}
		if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
		if (pressed & platform::BUTTON_DOWN) index_ = std::min(ROWS - 1, index_ + 1);
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
			const bool was_enabled = settings_.home_row_enabled(keys()[index_]);
			settings_.home_rows[keys()[index_]] = was_enabled;
			save_error_ = !profile_controls::save(settings_);
		}
	}

	void draw(Renderer &r) override {
		r.text(fonts_.page_header, "Home rows", margin_x(), S(96), theme::BASE_CONTENT);
		// 2.0.10: the line is cut to the column, so it no longer runs off the
		// right edge in a narrow window or at a high interface scale.
		r.text(fonts_.small, fonts_.small.ellipsize("The four built-in rows, in their fixed order. Turning one off only hides that shelf; everything stays reachable in Discover, Search and Library.", item_w()),
				margin_x(), S(150), theme::BASE_CONTENT_MUTED);
		for (int i = 0; i < ROWS; i++) {
			const float y = items_top() + i * (item_h() + item_gap());
			const bool enabled = settings_.home_row_enabled(keys()[i]);
			const auto background = index_ == i ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200;
			r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), background);
			r.text(fonts_.card_title, labels()[i], margin_x() + S(28), y + S(52), theme::BASE_CONTENT);
			const std::string value = enabled ? "Shown" : "Hidden";
			r.text(fonts_.body, value, margin_x() + item_w() - S(28) - fonts_.body.measure(value), y + S(52),
					enabled ? theme::ACCENT : theme::BASE_CONTENT_MUTED);
		}
#if !defined(STREMIO_PS4)
		// Each row is a click target, measured from the same rectangle.
		for (int i = 0; i < ROWS; i++)
			ui::mouse_target(MOUSE_ROW + i, margin_x(), items_top() + i * (item_h() + item_gap()), item_w(), item_h());
#endif
		if (save_error_) r.text(fonts_.small, "Could not save this profile's Home rows", margin_x(), S(640), theme::ERROR);
#if defined(STREMIO_PS4)
		r.text(fonts_.small, "Cross  Show / hide     Circle  Back", margin_x(), S(750), theme::BASE_CONTENT_MUTED);
#else
		r.text(fonts_.small, std::string(ui::prompt_name(ui::Prompt::Accept)) + "  Show / hide     " +
						ui::prompt_name(ui::Prompt::Back) + "  Back", margin_x(), S(750), theme::BASE_CONTENT_MUTED);
#endif
	}

private:
#if !defined(STREMIO_PS4)
	// The PC pointer: a click selects a row and shows or hides it, the wheel moves.
	void mouse_hover(int target) override {
		if (target >= MOUSE_ROW && target < MOUSE_ROW + ROWS) index_ = target - MOUSE_ROW;
	}
	bool mouse_click(int target) override {
		if (target < MOUSE_ROW || target >= MOUSE_ROW + ROWS) return false;
		index_ = target - MOUSE_ROW;
		return true; // the Accept path shows or hides it, as Cross does
	}
	void mouse_wheel(float delta) override {
		if (delta == 0) return;
		index_ = std::clamp(index_ + (delta > 0 ? -1 : 1), 0, ROWS - 1);
	}
	static const int MOUSE_ROW = 16200; // + row index
#endif
	static const char *const *keys() {
		static const char *const values[] = { "continue-watching", "watch-later", "favorites", "recently-added" };
		return values;
	}
	static const char *const *labels() {
		static const char *const values[] = { "Continue Watching", "Watch Later", "Favorites", "Recently Added" };
		return values;
	}
	static const int ROWS = 4;
	Fonts &fonts_;
	Navigator &nav_;
	profile_controls::Settings settings_;
	int index_ = 0;
	bool save_error_ = false;
};
} // namespace

SettingsScreen::SettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	avplayer_ = VideoPlayer::hardware_selected();
	refresh_items();
}

void SettingsScreen::refresh_items() {
        std::vector<Item> items;
        const bool armed = sign_out_armed_ > 0;
        auto header = [&](const char *label) { items.push_back({ ABOUT, label, "", false, true }); };
        auto add = [&](Action action, const std::string &label, const std::string &value, bool danger = false) {
                items.push_back({ action, label, value, danger, false });
        };

        header("Profiles & Family");
        if (stremio().logged_in()) {
                add(PROFILE, "Switch profile", stremio().profile_label());
                add(REMEMBER_PROFILE, "Remember last profile", stremio().remember_profile() ? "On" : "Off");
                add(PROFILE_CONTROLS, "This profile", "Shortcuts & restrictions");
                add(SIGN_OUT, armed ? "Press " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " again to sign out"
									: std::string("Sign out"), stremio().user_email(), armed);
        } else {
                add(PROFILE_CONTROLS, "This profile", "Shortcuts & restrictions");
        }

        header("Connected Services");
        const size_t servers = providers::store().all().size();
        add(CONNECTED_SERVICES, "Connected services",
                (stremio().logged_in() ? std::string("Stremio") : std::string("No Stremio")) +
                        (servers == 0 ? "  \xC2\xB7  No servers" : "  \xC2\xB7  " + std::to_string(servers) +
                                                                                                (servers == 1 ? " server" : " servers")));
        add(YOUTUBE, "YouTube", profile_controls::current().youtube_enabled ? "On  \xC2\xB7  Built in" : "Off");

        header("Home & Catalogs");
        add(CATALOG_SETTINGS, "Catalog order & add-ons", "");
        {
                const profile_controls::Settings &home = profile_controls::current();
                int shown = 0;
                for (const char *key : { "continue-watching", "watch-later", "favorites", "recently-added" })
                        if (home.home_row_enabled(key)) shown++;
                add(HOME_ROWS, "Home rows", std::to_string(shown) + " of 4 shown");
        }

        header("Appearance");
        add(THEME, "Theme", theme::palette_name(theme::palette()));
        // 1.9.13: the Interface scale slider lives on the Display page, where it
        // can be dragged; this row shows the value and steps it here as well.
        const int chosen_scale = theme::ui_scale_chosen();
        add(UI_SCALE, "Interface scale",
                chosen_scale == theme::UI_SCALE_AUTO ? std::string("Auto") : std::to_string(chosen_scale) + "%");
        add(RAIL_MODE, "Navigation rail", std::string(tabs::rail_mode_name(tabs::rail_mode())));
#if !defined(STREMIO_PS4)
        // 2.0.5: a PC speaks the keyboard and the mouse by default. The pad's
        // glyphs are an opt-in choice here, never a result of a pad plugged in.
        add(PROMPT_STYLE, "Button prompts", theme::prompt_style_label(theme::prompt_style()));
#endif

        header("Playback");
        add(PLAYBACK_SETTINGS, "Playback", "Stream quality and compatibility");

        header("Display & Screensaver");
        add(DISPLAY, "Display & Screensaver", screensaver::mode_name(screensaver::load().mode));

#if defined(STREMIO_PS4)
        header("Performance");
        add(VIDEO_PLAYER, "Video player", avplayer_ ? "PS4 hardware (MP4 only)" : "FFmpeg (plays everything)");
#endif

        header("Advanced");
        add(EXPORT_DIAGNOSTICS, "Export sanitized diagnostics", "");

        header("Updates");
        add(VERSION, "This version", APP_VERSION);
        add(CHECK_UPDATES, "Check now",
                update::status().message.empty() ? std::string("Not checked yet") : update::status().message);
        add(AUTO_UPDATE, "Auto-update", update::auto_update_enabled() ? "On  \xC2\xB7  once a day" : "Off");

        header("About Prism");
        add(ABOUT, "About Prism", APP_VERSION);

        for (size_t i = 0; i < items.size() && i < items_.size(); i++) items[i].focus = items_[i].focus;
        items_.swap(items);
}

// Left / Right on "Interface scale": everything resizes at once. The slider
// positions are Auto, then 75..200, so one press is exactly one step and Auto
// is reachable from the lowest percentage.
void SettingsScreen::step_scale(int steps) {
	const int position = theme::ui_scale_position(theme::ui_scale_chosen());
	const int next = std::clamp(position + steps, 0, theme::UI_SCALE_POSITIONS - 1);
	const int percent = theme::ui_scale_at_position(next);
	if (percent == theme::ui_scale_chosen()) return;
	theme::set_ui_scale(percent);
	fonts_.resize();
	profile_controls::Settings settings = profile_controls::current();
	settings.ui_scale = theme::ui_scale_chosen();
	if (!profile_controls::save(settings)) {
		bar_.show_toast("Could not save the interface scale");
		return;
	}
	bar_.show_toast(percent == theme::UI_SCALE_AUTO ? "Interface scale: Auto"
																			: "Interface scale " + std::to_string(percent) + "%");
}

void SettingsScreen::step_rail(int steps) {
	const int next = ((int)tabs::rail_mode() + (steps > 0 ? 1 : 2)) % 3;
	const tabs::RailMode mode = (tabs::RailMode)next;
	tabs::set_rail_mode(mode);
	bar_.show_toast(std::string("Navigation rail: ") + tabs::rail_mode_name(mode));
	refresh_items();
}


void SettingsScreen::activate() {
	const Action action = items_[index_].action;
	if (action == PROFILE) {
		navigator_.push(std::make_unique<ProfileScreen>(fonts_, navigator_, false));
	} else if (action == REMEMBER_PROFILE) {
		const bool on = !stremio().remember_profile();
		stremio().set_remember_profile(on);
		bar_.show_toast(on ? "Launch will remember the last profile (PINs still asked)"
											 : "Launch will ask who is watching");
	} else if (action == SIGN_OUT) {
		if (sign_out_armed_ > 0) {
			stremio().logout(); // the app switches to the sign-in screen
			return;
		}
		sign_out_armed_ = SIGN_OUT_CONFIRM_SECONDS;
	} else if (action == PLAYBACK_SETTINGS) {
		navigator_.push(std::make_unique<PlaybackSettingsScreen>(fonts_, navigator_));
	} else if (action == CONNECTED_SERVICES) {
		navigator_.push(std::make_unique<ConnectedServicesScreen>(fonts_, navigator_));
	} else if (action == HOME_ROWS) {
		navigator_.push(std::make_unique<HomeRowsScreen>(fonts_, navigator_));
	} else if (action == PROFILE_CONTROLS) {
		navigator_.push(std::make_unique<ProfileControlsScreen>(fonts_, navigator_));
	} else if (action == DISPLAY) {
		navigator_.push(std::make_unique<DisplaySettingsScreen>(fonts_, navigator_));
        } else if (action == CHECK_UPDATES) {
                update::check();
                bar_.show_toast("Checking GitHub for a newer version");
        } else if (action == AUTO_UPDATE) {
                const bool on = !update::auto_update_enabled();
                update::set_auto_update_enabled(on);
                bar_.show_toast(on ? "Prism will update itself when a newer version is out"
                                   : "Auto-update is off; use Check for updates");
        } else if (action == VERSION) {
                // Nothing to open: the row shows the version this build reports.
        } else if (action == EXPORT_DIAGNOSTICS) {
                const bool saved = stremio().export_diagnostics();
                bar_.show_toast(saved ? "Saved diagnostics.txt to the data folder" : "Could not save diagnostics");
	} else if (action == ABOUT) {
		navigator_.push(std::make_unique<AboutScreen>(fonts_, navigator_));
	} else if (action == CATALOG_SETTINGS) {
		navigator_.push(std::make_unique<CatalogSettingsScreen>(fonts_, navigator_));
	} else if (action == THEME) {
		if (!theme::set_palette(theme::Palette::Stock)) bar_.show_toast("Could not save theme");
	} else if (action == UI_SCALE) {
		// Cross opens the Display page, where the slider can be dragged.
		navigator_.push(std::make_unique<DisplaySettingsScreen>(fonts_, navigator_));
	} else if (action == RAIL_MODE) {
		step_rail(1);
#if !defined(STREMIO_PS4)
	} else if (action == PROMPT_STYLE) {
		const theme::PromptStyle next = theme::next_prompt_style();
		if (!theme::set_prompt_style(next)) {
			bar_.show_toast("Could not save the button prompts");
		} else {
			platform::log("prompts: %s", theme::prompt_style_note());
			bar_.show_toast(std::string("Button prompts: ") + theme::prompt_style_label(next));
			refresh_items();
		}
#endif
	} else if (action == VIDEO_PLAYER) {
		avplayer_ = !avplayer_;
		VideoPlayer::select_hardware(avplayer_);
		bar_.show_toast(avplayer_ ? "Videos will use the PS4's hardware player (MP4 only)" : "Videos will use FFmpeg");
	}
}

float SettingsScreen::row_height(int i) const {
	return items_[i].header ? S(34) : item_h() + item_gap();
}

float SettingsScreen::row_top(int i) const {
	float y = 0;
	for (int k = 0; k < i && k < (int)items_.size(); k++) y += row_height(k);
	return y;
}

float SettingsScreen::list_height() const { return row_top((int)items_.size()); }

float SettingsScreen::view_height() const { return std::max(S(80), theme::canvas_h() - S(96) - items_top()); }

void SettingsScreen::clamp_scroll() {
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, list_height() - view_height()));
}

// Keys move the selection, so the row they land on must come into view. Only
// this path moves the view for the selection; a click or the wheel never does.
void SettingsScreen::reveal(int i) {
	clamp_scroll();
	const float top = row_top(i), h = row_height(i);
	if (top - scroll_ < 0) scroll_ = top;
	else if (top + h - scroll_ > view_height()) scroll_ = top + h - view_height();
	clamp_scroll();
}

void SettingsScreen::step_row(int direction) {
        int next = index_;
        for (;;) {
                next += direction;
                if (next < 0 || next >= (int)items_.size()) return;
                if (!items_[next].header) break;
        }
        index_ = next;
}

void SettingsScreen::update(double dt, uint32_t pressed) {
	// A finished update check (automatic or asked here) says its result once.
	{
		bool available = false;
		std::string text;
		if (update::take_result(available, text)) bar_.show_toast(text);
	}
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;
	// Back from the main Settings list focuses and expands the rail; the list
	// keeps its row. Sub-settings screens are pushed, so they pop instead.
	if ((pressed & platform::BUTTON_BACK) && nav::focuses_rail({ on_bar_ })) {
		on_bar_ = true;
		sign_out_armed_ = 0; // leaving the list also cancels a pending sign-out
		pressed &= ~platform::BUTTON_BACK;
	}
	if (on_bar_) {
		// Right (or Cross on the current page) returns to the list, which kept
		// its row. Back on the rail is inert by policy, so this is the way back.
		if (pressed & platform::BUTTON_RIGHT) {
			on_bar_ = false;
			return;
		}
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
	} else {
		if (pressed & platform::BUTTON_UP) {
			index_ = std::max(0, index_ - 1);
			reveal(index_);
		}
		if (pressed & platform::BUTTON_DOWN) {
			index_ = std::min((int)items_.size() - 1, index_ + 1);
			reveal(index_);
		}
		if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) sign_out_armed_ = 0;
		if (items_[index_].action == THEME && (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT))) {
			const int step = pressed & platform::BUTTON_LEFT ? -1 : 1;
			const int count = theme::palette_count();
			if (!theme::set_palette(static_cast<theme::Palette>(((int)theme::palette() + step + count) % count)))
				bar_.show_toast("Could not save theme");
		}
		if (items_[index_].action == UI_SCALE) {
			if (pressed & platform::BUTTON_LEFT) step_scale(-1);
			if (pressed & platform::BUTTON_RIGHT) step_scale(1);
		}
		if (items_[index_].action == RAIL_MODE) {
			if (pressed & platform::BUTTON_LEFT) step_rail(-1);
			if (pressed & platform::BUTTON_RIGHT) step_rail(1);
		}
		if (pressed & platform::BUTTON_ACCEPT) activate();
	}
	if (sign_out_armed_ > 0) sign_out_armed_ -= (float)dt;
	refresh_items();
	for (int i = 0; i < (int)items_.size(); i++) {
		items_[i].focus = ui::approach(items_[i].focus, (!on_bar_ && i == index_) ? 1.0f : 0.0f, dt);
	}
	bar_.update(dt, on_bar_);
}

void SettingsScreen::draw(Renderer &r) {
	r.text(fonts_.page_header, "Settings", margin_x(), S(72), theme::BASE_CONTENT);
	const float R = theme::radius_field();
        // Section labels take less room than a row, and the list scrolls just
        // enough to keep the focused row above the footer.
        auto row_height = [&](int i) {
                return items_[i].header ? S(34) : item_h() + item_gap();
        };
        const float bottom = theme::canvas_h() - S(96);
        // The view follows its own offset, clamped to the list. A redraw cannot
        // move it, and the wheel cannot change which row is selected.
        clamp_scroll();
        float y = items_top() - scroll_;
        for (int i = 0; i < (int)items_.size(); i++) {
                const Item &item = items_[i];
                // A row outside the view is neither drawn nor a click target, so a
                // scrolled-off row cannot take a click meant for what is shown.
                if (y + row_height(i) < items_top() - S(2) || y > bottom) {
                        y += row_height(i);
                        continue;
                }
                if (item.header) {
                        r.text(fonts_.small, item.label, margin_x() + S(4), y + S(24), theme::BASE_CONTENT_MUTED);
                        y += row_height(i);
                        continue;
                }
                const Color tone = item.danger ? theme::ERROR : theme::PRIMARY;
                ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, item.focus, 1.03f, tone);
                r.rounded_rect(margin_x(), y, item_w(), item_h(), R, item.danger ? mix(theme::BASE_200, theme::ERROR, 0.2f) : theme::BASE_200);
                // Both halves are bounded: a long value at 130% scale used to run under
                // the label instead of clipping, and a long label could reach the value.
                const float value_max = item_w() * 0.46f;
                const std::string value = fonts_.body.ellipsize(item.value, value_max);
                const float vw = fonts_.body.measure(value);
                const float label_max = item_w() - S(56) - vw - S(20);
                r.text(fonts_.card_title, fonts_.card_title.ellipsize(item.label, label_max), margin_x() + S(28),
                                y + item_h() / 2 + S(9), item.danger ? theme::ERROR : theme::BASE_CONTENT);
                r.text(fonts_.body, value, margin_x() + item_w() - S(28) - vw, y + item_h() / 2 + S(8), theme::BASE_CONTENT_MUTED);
                ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, item.focus);
#if !defined(STREMIO_PS4)
                // The row is a click target, measured from the rectangle just drawn,
                // so it holds at any window size and any interface scale.
                ui::mouse_target(MOUSE_ROW + i, margin_x(), y, item_w(), item_h());
#endif
                y += row_height(i);
        }
	const float hints_y = theme::canvas_h() - S(46);
	std::vector<ui::Hint> hints = { { "\xC3\x97", "Open" }, { "\xE2\x97\x8B", "Rail" } };
	if (items_[index_].action == THEME) hints = { { "◀ ▶", "Theme" }, { "×", "Restore Stock" }, { "○", "Rail" } };
	if (items_[index_].action == UI_SCALE) hints = { { "◀ ▶", "Scale" }, { "×", "Slider page" }, { "○", "Rail" } };
	if (on_bar_) hints = { { "\xE2\x96\xB6", "Back to list" }, { "\xE2\x97\x8B", "Rail" } };
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y);

	// Version in the header, not under the list: seven rows at a larger UI scale
	// reach the footer, and a line below them collided with the hints.
	const std::string info = std::string("Prism ") + APP_VERSION + "  \xC2\xB7  Unified media center";
	r.text(fonts_.small, info, tabs::content_right() - fonts_.small.measure(info), S(96), theme::BASE_CONTENT_MUTED);
	bar_.draw(r, fonts_);
}

#if !defined(STREMIO_PS4)
void SettingsScreen::mouse_hover(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		on_bar_ = true;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return;
	}
	if (target < MOUSE_ROW) return;
	const int row = target - MOUSE_ROW;
	if (row < 0 || row >= (int)items_.size() || items_[row].header) return;
	on_bar_ = false;
	if (index_ != row) sign_out_armed_ = 0;
	index_ = row;
}

bool SettingsScreen::mouse_click(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		on_bar_ = true;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		// Open the page now, as Select on that row would, instead of relying on
		// this screen already counting the rail as focused.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, navigator_);
		return false;
	}
	if (target < MOUSE_ROW) return false;
	const int row = target - MOUSE_ROW;
	if (row < 0 || row >= (int)items_.size() || items_[row].header) return false;
	on_bar_ = false;
	if (index_ != row) sign_out_armed_ = 0;
	index_ = row;
	// The row's action runs here, so the click is not replayed as Select.
	activate();
	return false;
}

void SettingsScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	// 2.0.1: the wheel moves the view only. It used to step the selected row,
	// and every redraw then re-centred the list on that row, so a scroll jumped
	// back to the top. The selection, the rail and a pending sign-out are left
	// alone; only the offset changes, and it is clamped to the list.
	scroll_ -= delta * S(70);
	clamp_scroll();
}
#endif
