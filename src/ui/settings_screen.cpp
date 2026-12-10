#include "settings_screen.h"

#include "about_screen.h"
#include "display_settings_screen.h"

#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../core/system_profile.h"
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
#include <cstdlib>
#include <iterator>

namespace {
using theme::S;
float margin_x() { return tabs::content_left(); }
float item_w() { return S(900); }
float item_h() { return S(84); }
float item_gap() { return S(16); }
float items_top() { return S(140); }
const float SIGN_OUT_CONFIRM_SECONDS = 3.0f;
class CatalogSettingsScreen final : public Screen {
public:
	CatalogSettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {}

#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override {
		if (mode_ == Pin) return;
		if (mode_ == Menu && target >= 0 && target < 5) menu_ = target;
		else if (mode_ == Catalogs && target >= 0 && target < (int)stremio().board_status().catalogs.size()) cursor_ = target;
		else if (mode_ == Profiles && target >= 0 && target < (int)stremio().profiles().size()) cursor_ = target;
	}
	bool mouse_click(int target) override {
		if (mode_ == Pin) {
			if (target != 0) return false;
			digits_[digit_] = static_cast<char>('0' + (digits_[digit_] - '0' + 1) % 10);
			return false;
		}
		mouse_hover(target);
		if (mode_ == Menu) return target >= 0 && target < 5;
		if (mode_ == Catalogs) return target >= 0 && target < (int)stremio().board_status().catalogs.size();
		if (mode_ == Profiles) return target >= 0 && target < (int)stremio().profiles().size();
		return false;
	}
	void mouse_wheel(float delta) override {
		if (delta == 0) return;
		const int step = delta > 0 ? -1 : 1;
		if (mode_ == Menu) menu_ = std::clamp(menu_ + step, 0, 4);
		else if (mode_ == Catalogs) cursor_ = std::clamp(cursor_ + step, 0, std::max(0, (int)stremio().board_status().catalogs.size() - 1));
		else if (mode_ == Profiles) cursor_ = std::clamp(cursor_ + step, 0, std::max(0, (int)stremio().profiles().size() - 1));
	}
#endif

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
		line(r, "Active profile  " + s.profile_label(), 143);
		if (mode_ == Profiles || mode_ == Pin) {
			draw_profiles(r);
#if !defined(STREMIO_PS4)
			ui::mouse_back_edge(margin_x());
#endif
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
				"    Unmatched " + std::to_string(unmatched) + "    Failed " + std::to_string(failed), 192);
		line(r, b.source + "  |  " + b.message, 235, b.source != "Live account" || !s.board_error().empty());
		line(r, "Last complete live sync  " + (b.last_success > 0 ? format_time(b.last_success) : "Never") +
				"    Invalid weights " + std::to_string(b.invalid_weights), 278);
		if (mode_ == Catalogs) {
			draw_catalogs(r);
		} else {
			const char *labels[] = { "Refresh Add-ons & Catalogs", "Check Catalog Status", "Clear catalog cache",
				"Export sanitized diagnostics", "Switch Stremio profile" };
			for (int i = 0; i < 5; ++i) {
				choice(r, labels[i], 322 + i * 64, i == menu_);
#if !defined(STREMIO_PS4)
				ui::mouse_target(i, margin_x(), S(322 + i * 64), 1920 - 2 * margin_x(), S(52));
#endif
			}
			if (!status_.empty()) line(r, status_, 671);
		}
		if (mode_ == Catalogs) {
			ui::hints(r, fonts_.small, { { ui::Prompt::UpDown, "Browse" }, { ui::Prompt::LeftRight, "Page" },
				{ ui::Prompt::Back, "Back" } }, margin_x(), S(787));
		} else {
			ui::hints(r, fonts_.small, { { ui::Prompt::UpDown, "Browse" }, { ui::Prompt::Accept, "Select" },
				{ ui::Prompt::Back, "Back" } }, margin_x(), S(787));
		}
#if !defined(STREMIO_PS4)
		ui::mouse_back_edge(margin_x());
#endif
	}

private:
	void line(Renderer &r, const std::string &value, float y, bool warning = false) {
		r.text(fonts_.small, fonts_.small.ellipsize(value, 1920 - 2 * margin_x()), margin_x(),
				S(y), warning ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}

	void choice(Renderer &r, const std::string &value, float y, bool selected) {
		r.rounded_rect(margin_x(), S(y), 1920 - 2 * margin_x(), S(52), theme::radius_field(),
				selected ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200);
		r.text(fonts_.body, fonts_.body.ellipsize(value, 1920 - 2 * margin_x() - S(36)),
				margin_x() + S(18), S(y + 34), theme::BASE_CONTENT);
	}

	void draw_profiles(Renderer &r) {
		const auto &s = stremio();
		if (mode_ == Pin) {
			std::string display;
			for (int i = 0; i < 4; ++i) {
				display += i == digit_ ? "[" + digits_.substr(i, 1) + "]   " : "*   ";
			}
			choice(r, display, 240, true);
#if !defined(STREMIO_PS4)
			ui::mouse_target(0, margin_x(), S(240), 1920 - 2 * margin_x(), S(52));
#endif
			ui::hints(r, fonts_.small, { { ui::Prompt::UpDown, "Change digit" }, { ui::Prompt::LeftRight, "Move" },
				{ ui::Prompt::Accept, "Submit" }, { ui::Prompt::Back, "Back" } }, margin_x(), S(325));
		} else {
			const auto profiles = s.profiles();
			if (profiles.size() < 2) line(r, "The current sign-in has no other available profiles.", 211);
			for (size_t i = 0; i < profiles.size() && i < 8; ++i) {
				const auto &p = profiles[i];
				choice(r, p.name + (p.selected ? "  (active)" : p.pin ? "  (PIN)" : ""), 250 + i * 55, static_cast<int>(i) == cursor_);
#if !defined(STREMIO_PS4)
				ui::mouse_target((int)i, margin_x(), S(250 + i * 55), 1920 - 2 * margin_x(), S(52));
#endif
			}
		}
		if (s.switching_profile()) line(r, "Authenticating profile...", 728);
		else if (!s.profile_error().empty()) line(r, s.profile_error(), 728, true);
		ui::hints(r, fonts_.small, { { ui::Prompt::Back, "Back" } }, margin_x(), S(787));
	}

	void draw_catalogs(Renderer &r) {
		const auto &rows = stremio().board_status().catalogs;
		if (rows.empty()) {
			line(r, "No catalog data. Refresh Add-ons & Catalogs to try again.", 350);
			return;
		}
		const int selected = std::min(cursor_, static_cast<int>(rows.size()) - 1);
		const int first = (selected / 7) * 7;
		for (int i = first; i < std::min(first + 7, static_cast<int>(rows.size())); ++i) {
			const auto &row = rows[i];
			const char *state = row.hidden ? "Hidden" : row.failed ? "Failed" : row.visible ? "Visible" : "Not shown";
			std::string title = row.addon + "  /  " + row.title + "  |  " + state;
			if (row.order) title += "  #" + std::to_string(row.order);
			choice(r, title, 310 + (i - first) * 56, i == selected);
#if !defined(STREMIO_PS4)
			ui::mouse_target(i, margin_x(), S(310 + (i - first) * 56), 1920 - 2 * margin_x(), S(52));
#endif
		}
		const auto &row = rows[selected];
		line(r, std::to_string(selected + 1) + " / " + std::to_string(rows.size()) + "  |  " + row.name +
				"  |  " + row.type + " / " + row.id, 724);
		line(r, row.mapping + (row.weight ? "  |  signed weight " + std::to_string(row.weight) : ""), 755);
	}

	enum Mode { Menu, Catalogs, Profiles, Pin };
	Fonts &fonts_;
	Navigator &nav_;
	Mode mode_ = Menu;
	int menu_ = 0, cursor_ = 0, digit_ = 0;
	std::string status_, profile_, digits_;
};
class PlaybackSettingsScreen final : public Screen {
public:
	PlaybackSettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav), settings_(smart::load_settings()) {}

#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override {
		if (target < 0 || target > 3) return;
		editing_ = true;
		selected_ = target;
	}
	bool mouse_click(int target) override {
		if (target < 0 || target > 3) return false;
		mouse_hover(target);
		return true; // Select toggles the focused value
	}
	void mouse_wheel(float delta) override {
		if (!editing_ || delta == 0) return;
		selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, 3);
	}
#endif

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
			const int choices[] = { 0, 480, 720, 1080, 2160 };
			const int current = static_cast<int>(std::find(std::begin(choices), std::end(choices), settings_.preferred_height) - choices);
			settings_.preferred_height = choices[(current + (pressed & platform::BUTTON_LEFT ? 4 : 1)) % 5];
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
			row(r, "Preferred resolution", settings_.preferred_height ? std::to_string(settings_.preferred_height) + "p" : "Any", 1);
			row(r, "Compatibility filtering", settings_.hide_unsupported ? "Hide known unsupported" : "Show all", 2);
			row(r, "Automatic fallback", settings_.fallback ? "On" : "Off", 3);
#if !defined(STREMIO_PS4)
			for (int i = 0; i < 4; i++)
				ui::mouse_target(i, margin_x(), items_top() + i * (item_h() + item_gap()), item_w(), item_h());
#endif
			if (save_error_) r.text(fonts_.small, "Could not save playback preferences", margin_x(), S(610), theme::ERROR);
		} else {
			row(r, "Smart Stream Selection", "", 0);
#if !defined(STREMIO_PS4)
			ui::mouse_target(0, margin_x(), items_top(), item_w(), item_h());
#endif
		}
		ui::hints(r, fonts_.small, { { ui::Prompt::Accept, "Select" }, { ui::Prompt::Back, "Back" } },
				margin_x(), S(750));
#if !defined(STREMIO_PS4)
		ui::mouse_back_edge(margin_x());
#endif
	}
private:
	void row(Renderer &r, const char *label, const std::string &value, int i) {
		const float y = items_top() + i * (item_h() + item_gap());
		const auto background = selected_ == i ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200;
		r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), background);
		r.text(fonts_.card_title, label, margin_x() + S(28), y + S(52), theme::BASE_CONTENT);
		r.text(fonts_.body, value, margin_x() + item_w() - S(28) - fonts_.body.measure(value), y + S(52), theme::BASE_CONTENT_MUTED);
	}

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

#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override {
		if (target >= 0 && target < ROWS) index_ = target;
	}
	bool mouse_click(int target) override {
		if (target < 0 || target >= ROWS) return false;
		mouse_hover(target);
		return true; // Select shows or hides the row
	}
	void mouse_wheel(float delta) override {
		if (delta != 0) index_ = std::clamp(index_ + (delta > 0 ? -1 : 1), 0, ROWS - 1);
	}
#endif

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
		r.text(fonts_.small, "The four built-in rows, in their fixed order. Turning one off only hides that shelf; everything stays reachable in Discover, Search and Library.",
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
#if !defined(STREMIO_PS4)
			ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
		}
		if (save_error_) r.text(fonts_.small, "Could not save this profile's Home rows", margin_x(), S(640), theme::ERROR);
		ui::hints(r, fonts_.small, { { ui::Prompt::UpDown, "Row" }, { ui::Prompt::Accept, "Show / hide" },
				{ ui::Prompt::Back, "Back" } }, margin_x(), S(750));
#if !defined(STREMIO_PS4)
		ui::mouse_back_edge(margin_x());
#endif
	}

private:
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

// One page for the on-screen button choice, so the three values and the help
// line fit without crowding the main list.
class PromptSettingsScreen final : public Screen {
public:
	PromptSettingsScreen(Fonts &fonts, Navigator &nav)
			: fonts_(fonts), nav_(nav), selected_((int)theme::prompt_style()) {}

#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override {
		if (target >= 0 && target < 3) selected_ = target;
	}
	bool mouse_click(int target) override {
		if (target < 0 || target >= 3) return false;
		mouse_hover(target);
		return true; // Select applies the style
	}
	void mouse_wheel(float delta) override {
		if (delta != 0) selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, 2);
	}
#endif

	void update(double dt, uint32_t pressed) override {
		if (pressed & platform::BUTTON_BACK) {
			nav_.pop();
			return;
		}
		if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
		if (pressed & platform::BUTTON_DOWN) selected_ = std::min(2, selected_ + 1);
		if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) {
			int choice = selected_;
			if (pressed & platform::BUTTON_RIGHT) choice = (selected_ + 1) % 3;
			if (pressed & platform::BUTTON_LEFT) choice = (selected_ + 2) % 3;
			selected_ = choice;
			if (theme::set_prompt_style((theme::PromptStyle)choice)) {
				status_.clear();
				status_error_ = false;
			} else {
				status_ = "Could not save the on-screen button setting";
				status_error_ = true;
			}
		}
		for (int i = 0; i < 3; i++) focus_[i] = ui::approach(focus_[i], i == selected_ ? 1.0f : 0.0f, dt);
	}

	void draw(Renderer &r) override {
		r.text(fonts_.page_header, "On-screen buttons", margin_x(), S(96), theme::BASE_CONTENT);
		r.text(fonts_.small, "Off shows keyboard keys. Xbox and PlayStation show pad buttons.",
				margin_x(), S(150), theme::BASE_CONTENT_MUTED);
		const char *labels[] = { "Off", "Xbox", "PlayStation" };
		const char *notes[] = { "Keyboard words: Enter, Esc, Backspace",
			"A, B, X, Y and the Xbox buttons", "in controller colours" };
		const float list_top = S(220); // below the title and its one help line
		for (int i = 0; i < 3; i++) {
			const float y = list_top + i * (item_h() + item_gap());
			const Color bg = selected_ == i ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200;
			ui::begin_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i], 1.0f);
			r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), bg);
			r.text(fonts_.card_title, labels[i], margin_x() + S(28), y + S(38), theme::BASE_CONTENT);
			if (i == 2) {
				// The line names the colours, so draw its shapes in those colours
				// instead of leaving the glyphs grey.
				const char *glyphs[] = { "\xC3\x97", "\xE2\x97\x8B", "\xE2\x96\xB3", "\xE2\x96\xA1" };
				const Color colours[] = { rgb(0x74B4FF), rgb(0xFF8494), rgb(0x74E6A2), rgb(0xFF9ADB) };
				float gx = margin_x() + S(28);
				for (int g = 0; g < 4; g++) {
					r.text(fonts_.small, glyphs[g], gx, y + S(66), colours[g]);
					gx += fonts_.small.measure(glyphs[g]) + S(8);
				}
				r.text(fonts_.small, notes[i], gx + S(6), y + S(66), theme::BASE_CONTENT_MUTED);
			} else {
				r.text(fonts_.small, notes[i], margin_x() + S(28), y + S(66), theme::BASE_CONTENT_MUTED);
			}
			if ((int)theme::prompt_style() == i)
				ui::status(r, margin_x() + item_w() - S(34), y + item_h() / 2, theme::ACCENT);
			ui::end_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i]);
#if !defined(STREMIO_PS4)
			ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
		}
		if (!status_.empty())
			r.text(fonts_.small, status_, margin_x(), S(640), status_error_ ? theme::ERROR : theme::ACCENT);
		ui::hints(r, fonts_.small, { { ui::Prompt::Accept, "Choose" }, { ui::Prompt::Back, "Back" } },
				margin_x(), 1080 - S(46));
#if !defined(STREMIO_PS4)
		ui::mouse_back_edge(margin_x());
#endif
	}

private:
	Fonts &fonts_;
	Navigator &nav_;
	int selected_;
	float focus_[3] = {};
	std::string status_;
	bool status_error_ = false;
};

// The start-up profile and the owner's own choices. Every row shows the value
// that is in force; a change is saved as his override (the profile cannot take
// it back at the next start), and Reset clears them all.
class PerformanceScreen final : public Screen {
public:
	PerformanceScreen(Fonts &fonts, Navigator &nav)
			: fonts_(fonts), nav_(nav), settings_(system_profile::overrides()) {}

#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override {
		if (target >= 0 && target < ROWS) selected_ = target;
	}
	bool mouse_click(int target) override {
		if (target < 0 || target >= ROWS) return false;
		mouse_hover(target);
		if (target == RESET) apply_profile();
		else step(1);
		return true;
	}
	void mouse_wheel(float delta) override {
		if (delta != 0) selected_ = std::clamp(selected_ + (delta > 0 ? -1 : 1), 0, ROWS - 1);
	}
#endif

	void update(double dt, uint32_t pressed) override {
		if (pressed & platform::BUTTON_BACK) {
			nav_.pop();
			return;
		}
		if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
		if (pressed & platform::BUTTON_DOWN) selected_ = std::min(ROWS - 1, selected_ + 1);
		if (selected_ == RESET) {
			if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) apply_profile();
		} else {
			if (pressed & platform::BUTTON_LEFT) step(-1);
			else if (pressed & (platform::BUTTON_ACCEPT | platform::BUTTON_RIGHT)) step(1);
		}
		for (int i = 0; i < ROWS; i++) focus_[i] = ui::approach(focus_[i], i == selected_ ? 1.0f : 0.0f, dt);
	}

	void draw(Renderer &r) override {
		const system_profile::Profile &profile = system_profile::current();
		r.text(fonts_.page_header, "Performance", margin_x(), S(96), theme::BASE_CONTENT);
		const std::string chosen = fonts_.small.ellipsize(profile.summary, item_w() - S(48));
		r.text(fonts_.small, chosen, margin_x() + S(24), S(150), theme::ACCENT);
		const std::string reason = fonts_.small.ellipsize(profile.reason, item_w() - S(48));
		r.text(fonts_.small, reason, margin_x() + S(24), S(184), theme::BASE_CONTENT_MUTED);
		r.text(fonts_.small, "Your choices below always win over the profile.", margin_x() + S(24), S(218),
				theme::BASE_CONTENT_MUTED);
		const float list_top = S(260);
		for (int i = 0; i < ROWS; i++) {
			const float y = list_top + i * (item_h() + item_gap());
			const Color bg = selected_ == i ? mix(theme::BASE_200, theme::PRIMARY, 0.28f) : theme::BASE_200;
			ui::begin_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i], 1.0f);
			r.rounded_rect(margin_x(), y, item_w(), item_h(), theme::radius_field(), bg);
			r.text(fonts_.card_title, labels()[i], margin_x() + S(28), y + item_h() / 2 + S(9),
					i == RESET ? theme::ACCENT : theme::BASE_CONTENT);
			if (i != RESET) {
				const std::string value = current_value(i);
				r.text(fonts_.body, value, margin_x() + item_w() - S(28) - fonts_.body.measure(value),
						y + item_h() / 2 + S(8), theme::BASE_CONTENT_MUTED);
			}
			ui::end_focus(r, margin_x(), y, item_w(), item_h(), theme::radius_field(), focus_[i]);
#if !defined(STREMIO_PS4)
			ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
		}
		if (!status_.empty())
			r.text(fonts_.small, status_, margin_x(), S(880), status_error_ ? theme::ERROR : theme::ACCENT);
		ui::hints(r, fonts_.small, { { ui::Prompt::LeftRight, "Change" }, { ui::Prompt::Back, "Back" } },
				margin_x(), 1080 - S(46));
#if !defined(STREMIO_PS4)
		ui::mouse_back_edge(margin_x());
#endif
	}

private:
	enum Row { THREADS, READAHEAD, ART, PROBES, PEERS, RESET, ROWS };
	static const int ROW_COUNT = 6;

	static const char *const *labels() {
		static const char *const values[] = { "Decode threads", "Read-ahead", "Art cache", "Streams probed",
			"Torrent peers", "Use the profile again" };
		return values;
	}

	static std::vector<int> choices_for(int row) {
		switch (row) {
		case THREADS: return { 1, 2, 4, 8, 0 }; // 0 = FFmpeg chooses
		case READAHEAD: return { 12, 24, 36, 48 };
		case ART: return { 64, 96, 160, 256 };
		case PROBES: return { 0, 1, 2, 3, 4 };
		case PEERS: return { 15, 30, 50, 80 };
		default: return {};
		}
	}

	static int value_for(int row) {
		const system_profile::Values &v = system_profile::values();
		switch (row) {
		case THREADS: return v.decode_threads;
		case READAHEAD: return v.range_ahead_mb;
		case ART: return v.art_cache_mb;
		case PROBES: return v.probe_streams;
		case PEERS: return v.torrent_peers;
		default: return 0;
		}
	}

	static std::string current_value(int row) {
		if (row == PROBES && value_for(row) == 0) return "Off (fastest start)";
		if (row == THREADS && value_for(row) == 0) return "Auto";
		std::string value = std::to_string(value_for(row));
		if (row == READAHEAD) value += " MiB";
		else if (row == ART) value += " MB";
		else if (row == PEERS) value += " peers";
		return value;
	}

	void step(int direction) {
		const std::vector<int> choices = choices_for(selected_);
		if (choices.empty()) return;
		const int current = value_for(selected_);
		int index = 0;
		for (size_t i = 0; i < choices.size(); i++)
			if (choices[i] == current) index = (int)i;
		const int count = (int)choices.size();
		index = ((index + (direction > 0 ? 1 : -1)) % count + count) % count;
		const int value = choices[index];
		switch (selected_) {
		case THREADS: settings_.decode_threads = value; break;
		case READAHEAD: settings_.range_ahead_mb = value; break;
		case ART: settings_.art_cache_mb = value; break;
		case PROBES: settings_.probe_streams = value; break;
		case PEERS: settings_.torrent_peers = value; break;
		default: return;
		}
		status_error_ = !system_profile::set_overrides(settings_);
		if (status_error_) status_ = "Could not save the performance choices";
		else status_.clear();
	}

	void apply_profile() {
		status_error_ = !system_profile::use_profile();
		settings_ = system_profile::overrides();
		status_ = status_error_ ? "Could not save the performance choices" : "Profile applied";
	}

	Fonts &fonts_;
	Navigator &nav_;
	system_profile::Overrides settings_;
	int selected_ = 0;
	float focus_[ROW_COUNT] = {};
	std::string status_;
	bool status_error_ = false;
};
} // namespace

SettingsScreen::SettingsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	avplayer_ = VideoPlayer::hardware_selected();
	refresh_items();
}

#if !defined(STREMIO_PS4)
void SettingsScreen::mouse_hover(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		on_bar_ = true;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		sign_out_armed_ = 0;
		return;
	}
	if (target >= 0 && target < (int)items_.size()) {
		on_bar_ = false;
		index_ = target;
		sign_out_armed_ = 0;
	}
}

bool SettingsScreen::mouse_click(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		return true; // Select opens the rail row
	}
	if (target >= 0 && target < (int)items_.size()) {
		mouse_hover(target);
		return true; // Select opens the setting
	}
	return false;
}

void SettingsScreen::mouse_wheel(float delta) {
	if (delta == 0 || items_.empty() || on_bar_) return;
	const float pitch = item_h() + item_gap();
	const float view = std::max(1.0f, 1080 - S(70) - items_top());
	const float content_h = (float)items_.size() * pitch - item_gap();
	const float max_scroll = std::max(0.0f, content_h - view);
	scroll_ = std::clamp(scroll_ - delta * S(90), 0.0f, max_scroll);
}
#endif

void SettingsScreen::refresh_items() {
	std::vector<Item> items;
	const bool armed = sign_out_armed_ > 0;
	// These act on a Stremio session. A local-only household sees Connected
	// services instead of dead profile rows that would sign nobody out.
	if (stremio().logged_in()) {
		items.push_back({ PROFILE, "Switch profile", stremio().profile_label() });
		items.push_back({ REMEMBER_PROFILE, "Remember last profile", stremio().remember_profile() ? "On" : "Off" });
		const std::string sign_out_label = armed
				? "Press " + ui::prompt_name(ui::Prompt::Accept) + " again to sign out"
				: std::string("Sign out");
		items.push_back({ SIGN_OUT, sign_out_label, stremio().user_email(), armed });
	}
	// "◀ 110% ▶", with an arrow only where there's further to go.
	const int pct = theme::ui_scale_percent();
	items.push_back({ CATALOG_SETTINGS, "Add-ons & Catalogs", "" });
	items.push_back({ PLAYBACK_SETTINGS, "Playback", "" });
	const size_t servers = providers::store().all().size();
	items.push_back({ CONNECTED_SERVICES, "Connected services",
		(stremio().logged_in() ? std::string("Stremio") : std::string("No Stremio")) +
			(servers == 0 ? "  \xC2\xB7  No servers" : "  \xC2\xB7  " + std::to_string(servers) +
														(servers == 1 ? " server" : " servers")) });
	{
		const profile_controls::Settings &home = profile_controls::current();
		int shown = 0;
		for (const char *key : { "continue-watching", "watch-later", "favorites", "recently-added" })
			if (home.home_row_enabled(key)) shown++;
		items.push_back({ HOME_ROWS, "Home rows", std::to_string(shown) + " of 4 shown" });
	}
	items.push_back({ THEME, "Appearance · Theme", theme::palette_name(theme::palette()) });
	items.push_back({ PROMPT_ICONS, "On-screen buttons", theme::prompt_style_name(theme::prompt_style()) });
	items.push_back({ UI_SCALE, "UI scale",
		std::string(pct > theme::UI_SCALE_MIN ? "\xE2\x97\x80  " : "") + std::to_string(pct) + "%" +
				(pct < theme::UI_SCALE_MAX ? "  \xE2\x96\xB6" : "") });
	// Auto collapses the rail to icons while browsing and expands it when the
	// rail takes the focus; the other two pin it.
	items.push_back({ RAIL_MODE, "Navigation rail", std::string(tabs::rail_mode_name(tabs::rail_mode())) });
	items.push_back({ PROFILE_CONTROLS, "This profile", "Shortcuts & restrictions" });
	items.push_back({ DISPLAY, "Display & Screensaver", screensaver::mode_name(screensaver::load().mode) });
#if !defined(STREMIO_PS4)
	{
		const system_profile::Profile &p = system_profile::current();
		std::string value = p.summary;
		if (system_profile::overrides().any()) value += "  \xC2\xB7  your settings";
		items.push_back({ PERFORMANCE, "Performance", value });
	}
#endif
#if defined(STREMIO_PS4)
	items.push_back({ VIDEO_PLAYER, "Video player", avplayer_ ? "PS4 hardware (MP4 only)" : "FFmpeg (plays everything)" });
#endif
	items.push_back({ ABOUT, "About & Credits", APP_VERSION });
	for (size_t i = 0; i < items.size() && i < items_.size(); i++) items[i].focus = items_[i].focus;
	items_.swap(items);
}

// Left / Right on "UI scale": everything resizes at once.
void SettingsScreen::step_rail(int steps) {
	const int next = ((int)tabs::rail_mode() + (steps > 0 ? 1 : 2)) % 3;
	const tabs::RailMode mode = (tabs::RailMode)next;
	tabs::set_rail_mode(mode);
	bar_.show_toast(std::string("Navigation rail: ") + tabs::rail_mode_name(mode));
	refresh_items();
}

void SettingsScreen::step_scale(int steps) {
	const int before = theme::ui_scale_percent();
	theme::set_ui_scale(before + steps * theme::UI_SCALE_STEP);
	if (theme::ui_scale_percent() == before) return;
	fonts_.resize();
	bar_.show_toast("UI scale " + std::to_string(theme::ui_scale_percent()) + "%");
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
#if !defined(STREMIO_PS4)
	} else if (action == PERFORMANCE) {
		navigator_.push(std::make_unique<PerformanceScreen>(fonts_, navigator_));
#endif
	} else if (action == ABOUT) {
		navigator_.push(std::make_unique<AboutScreen>(fonts_, navigator_));
	} else if (action == CATALOG_SETTINGS) {
		navigator_.push(std::make_unique<CatalogSettingsScreen>(fonts_, navigator_));
	} else if (action == PROMPT_ICONS) {
		navigator_.push(std::make_unique<PromptSettingsScreen>(fonts_, navigator_));
	} else if (action == THEME) {
		if (!theme::set_palette(theme::Palette::Stock)) bar_.show_toast("Could not save theme");
	} else if (action == UI_SCALE) {
		step_scale((100 - theme::ui_scale_percent()) / theme::UI_SCALE_STEP); // Cross: back to 100%
	} else if (action == RAIL_MODE) {
		step_rail(1);
	} else if (action == VIDEO_PLAYER) {
		avplayer_ = !avplayer_;
		VideoPlayer::select_hardware(avplayer_);
		bar_.show_toast(avplayer_ ? "Videos will use the PS4's hardware player (MP4 only)" : "Videos will use FFmpeg");
	}
}

void SettingsScreen::update(double dt, uint32_t pressed) {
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
		if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
		if (pressed & platform::BUTTON_DOWN) index_ = std::min((int)items_.size() - 1, index_ + 1);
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
	// Keep the window around the focused row after a pad move, but let the
	// wheel leave the ring where it is while the pixels move under the pointer.
	{
		const float pitch = item_h() + item_gap();
		const float view = std::max(1.0f, 1080 - S(70) - items_top());
		const float content_h = items_.empty() ? 0.0f : (float)items_.size() * pitch - item_gap();
		const float max_scroll = std::max(0.0f, content_h - view);
		if (!on_bar_ && index_ >= 0 && index_ < (int)items_.size()) {
			const float top = index_ * pitch;
			if (top < scroll_) scroll_ = top;
			if (top + item_h() > scroll_ + view) scroll_ = top + item_h() - view;
		}
		scroll_ = std::clamp(scroll_, 0.0f, max_scroll);
	}
	for (int i = 0; i < (int)items_.size(); i++) {
		items_[i].focus = ui::approach(items_[i].focus, (!on_bar_ && i == index_) ? 1.0f : 0.0f, dt);
	}
	bar_.update(dt, on_bar_);
}

void SettingsScreen::draw(Renderer &r) {
	const float R = theme::radius_field();
	const float pitch = item_h() + item_gap();
	const int total = (int)items_.size();
	const float bottom = 1080 - S(70);
	for (int i = 0; i < total; i++) {
		const Item &item = items_[i];
		const float y = items_top() + i * pitch - scroll_;
		if (y + item_h() <= items_top() || y >= bottom) continue;
		const Color tone = item.danger ? theme::ERROR : theme::PRIMARY;
		ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, item.focus, 1.03f, tone);
		r.rounded_rect(margin_x(), y, item_w(), item_h(), R, item.danger ? mix(theme::BASE_200, theme::ERROR, 0.2f) : theme::BASE_200);
		// Both halves are bounded: a long value at 130% scale used to run under
		// the label instead of clipping, and a long label could reach the value.
		// The Performance row carries the whole profile line (cores, RAM, GPU).
		const float value_max = item_w() * (item.action == PERFORMANCE ? 0.65f : 0.46f);
		const std::string value = fonts_.body.ellipsize(item.value, value_max);
		const float vw = fonts_.body.measure(value);
		const float label_max = item_w() - S(56) - vw - S(20);
		r.text(fonts_.card_title, fonts_.card_title.ellipsize(item.label, label_max), margin_x() + S(28),
				y + item_h() / 2 + S(9), item.danger ? theme::ERROR : theme::BASE_CONTENT);
		r.text(fonts_.body, value, margin_x() + item_w() - S(28) - vw, y + item_h() / 2 + S(8), theme::BASE_CONTENT_MUTED);
		ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, item.focus);
#if !defined(STREMIO_PS4)
		if (y >= items_top() && y + item_h() <= bottom)
			ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
	}
	// The rows can start above the header while the wheel moves them; cover
	// that overflow, then put the title and version back on top.
	r.rect(0, 0, 1920, items_top(), theme::BASE_100);
	r.text(fonts_.page_header, "Settings", margin_x(), S(72), theme::BASE_CONTENT);
	const float hints_y = 1080 - S(46);
	r.rect(0, bottom, 1920, 1080 - bottom, theme::BASE_100);
	std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Open" }, { ui::Prompt::Back, "Rail" } };
	if (items_[index_].action == THEME)
		hints = { { ui::Prompt::LeftRight, "Theme" }, { ui::Prompt::Accept, "Restore Stock" },
			{ ui::Prompt::Back, "Rail" } };
	if (on_bar_) hints = { { ui::Prompt::Right, "Back to list" }, { ui::Prompt::Back, "Rail" } };
	ui::hints(r, fonts_.small, hints, margin_x(), hints_y);

	// Version in the header, not under the list: seven rows at a larger UI scale
	// reach the footer, and a line below them collided with the hints.
	const std::string info = std::string("Prism ") + APP_VERSION + "  \xC2\xB7  Unofficial Stremio client";
	r.text(fonts_.small, info, tabs::content_right() - fonts_.small.measure(info), S(96), theme::BASE_CONTENT_MUTED);
	bar_.draw(r, fonts_);
}
