#include "profile_controls_screen.h"

#include "../core/stremio.h"
#include "../platform/platform.h"
#include "../providers/provider_client.h"
#include "../providers/connection_store.h"
#include "../core/access_policy.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "components.h"
#include "keyboard_screen.h"
#include "theme.h"

#include <algorithm>

namespace {

using theme::S;

float margin_x() { return tabs::content_left(); }
float item_w() { return S(980); }
float item_h() { return S(74); }
float item_gap() { return S(12); }
float items_top() { return S(180); }

const char *DESTINATION_LABELS[] = { "Home", "Discover", "Search", "Library", "Settings" };

profile_controls::Access next_access(profile_controls::Access access, int direction) {
	const int next = ((int)access + (direction > 0 ? 1 : 2)) % 3;
	return (profile_controls::Access)next;
}

} // namespace

ProfileControlsScreen::ProfileControlsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	// Prism owns this profile: a signed-out household still has the local
	// profile key, so restrictions remain editable without a Stremio account.
	settings_ = profile_controls::load(profile_controls::active_profile_id());
	locked_ = settings_.has_parent_pin();
	rebuild();
}

#if !defined(PRISM_CONSOLE)
void ProfileControlsScreen::mouse_hover(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		on_bar_ = true;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		clear_armed_ = 0;
		return;
	}
	if (target < 0 || target >= (int)rows_.size()) return;
	on_bar_ = false;
	index_ = target;
	clear_armed_ = 0;
}

bool ProfileControlsScreen::mouse_click(int target) {
	if (target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		// Open the page on the click itself, as Library does.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, nav_);
		return false;
	}
	if (target < 0 || target >= (int)rows_.size()) return false;
	mouse_hover(target);
	return true; // Select toggles the row, or asks for the parent PIN while locked
}

void ProfileControlsScreen::mouse_wheel(float delta) {
	if (delta == 0 || rows_.empty() || on_bar_ || locked_) return;
	index_ = std::clamp(index_ + (delta > 0 ? -1 : 1), 0, (int)rows_.size() - 1);
	clear_armed_ = 0;
}
#endif

void ProfileControlsScreen::rebuild() {
	rows_.clear();
	for (int i = 0; i < 5; i++) {
		Row row;
		row.kind = DESTINATION;
		row.key = profile_controls::destination_key(i);
		row.label = DESTINATION_LABELS[i];
		row.access = settings_.destination(row.key);
		row.value = profile_controls::access_name(row.access);
		rows_.push_back(row);
	}
	if (stremio().logged_in()) {
		Row row;
		row.kind = STREMIO;
		row.key = "stremio";
		row.label = "Stremio";
		row.access = settings_.stremio;
		row.value = profile_controls::access_name(row.access);
		rows_.push_back(row);
	}
	for (const providers::Connection &connection : providers::store().all()) {
		Row row;
		row.kind = SERVICE;
		row.key = connection.id;
		row.label = connection.label.empty() ? providers::kind_name(connection.kind) : connection.label;
		row.access = settings_.service(connection.id);
		row.value = profile_controls::access_name(row.access);
		rows_.push_back(row);
	}
	Row age;
	age.kind = AGE;
	age.label = "Age limit";
	age.value = settings_.age_limit ? "Up to " + std::to_string(settings_.max_age) + "+" : "Off";
	rows_.push_back(age);

	Row unrated;
	unrated.kind = UNRATED;
	unrated.label = "Unrated titles";
	unrated.value = settings_.allow_unrated ? "Allowed" : "Blocked (fail closed)";
	rows_.push_back(unrated);

	// Library allowlists: one row per browsable library on each permitted
	// server, so a parent can hide exactly one collection instead of a whole
	// account. Fetched once and bounded; a blocked profile cannot edit them.
	if (!libraries_asked_) {
		libraries_asked_ = true;
		std::weak_ptr<int> alive = alive_;
		for (const providers::Connection &connection : providers::store().all()) {
			if (!providers::supports(connection, providers::CAP_BROWSE)) continue;
			if (!access_policy::library_allowed(settings_, access_policy::library_key(connection.id, ""))) continue;
			libraries_pending_++;
			provider_client::fetch_views(connection,
					[this, alive, connection](bool ok, std::vector<jellyfin::Library> &views, const std::string &) {
						if (alive.expired()) return;
						libraries_pending_ = std::max(0, libraries_pending_ - 1);
						if (!ok) return;
						for (const jellyfin::Library &view : views) {
							if (!view.browsable()) continue;
							Row row;
							row.kind = LIBRARY;
							row.key = connection.id + "\n" + view.id;
							row.label = "  \xE2\x86\xB3  " + view.name +
									(connection.label.empty() ? std::string() : "  (" + connection.label + ")");
							row.value = access_policy::library_allowed(settings_,
									access_policy::library_key(connection.id, view.id)) ? "Allowed" : "Blocked";
							rows_.push_back(row);
						}
						index_ = std::clamp(index_, 0, (int)rows_.size() - 1);
					});
		}
	}

	Row pin;
	pin.kind = PIN;
	pin.label = "Parent PIN";
	pin.value = settings_.has_parent_pin()
			? "Set  (" + ui::prompt_name(ui::Prompt::Triangle) + " to change)"
			: std::string("Not set");
	rows_.push_back(pin);

	index_ = std::clamp(index_, 0, (int)rows_.size() - 1);
	for (size_t i = 0; i < rows_.size() && i < rows_.size(); i++) rows_[i].focus = 0;
}

void ProfileControlsScreen::save() {
	if (!profile_controls::save(settings_)) {
		status_ = "Could not save these controls";
		status_error_ = true;
	}
}

void ProfileControlsScreen::cycle(int direction) {
	if (locked_ || rows_.empty()) return;
	Row &row = rows_[index_];
	if (row.kind == STREMIO) {
		row.access = next_access(row.access, direction);
		settings_.stremio = row.access;
		row.value = profile_controls::access_name(row.access);
		save();
		status_ = "Stremio: " + row.value;
		status_error_ = false;
		return;
	}
	if (row.kind == AGE) {
		static const int ages[] = { 0, 7, 12, 13, 15, 16, 18 };
		int at = 0;
		for (int i = 0; i < 7; i++)
			if (ages[i] == (settings_.age_limit ? settings_.max_age : -1)) at = i;
		at = std::clamp(at + direction, 0, 6);
		settings_.age_limit = ages[at] > 0;
		settings_.max_age = ages[at] > 0 ? ages[at] : 7;
		row.value = settings_.age_limit ? "Up to " + std::to_string(settings_.max_age) + "+" : "Off";
		save();
		status_ = settings_.age_limit ? "Titles above " + std::to_string(settings_.max_age) +
						" are hidden and blocked; unknown ratings are blocked unless Unrated is allowed"
								  : "No age limit";
		status_error_ = false;
		return;
	}
	if (row.kind == UNRATED) {
		settings_.allow_unrated = !settings_.allow_unrated;
		row.value = settings_.allow_unrated ? "Allowed" : "Blocked (fail closed)";
		save();
		status_ = settings_.allow_unrated ? "Titles without a rating are allowed"
										 : "Titles without a rating are blocked while an age limit is on";
		status_error_ = false;
		return;
	}
	if (row.kind == LIBRARY) {
		const std::string key = row.key;
		const size_t split = key.find('\n');
		if (split != std::string::npos) {
			const std::string connection_id = key.substr(0, split);
			const std::string library_id = key.substr(split + 1);
			const bool allowed = !access_policy::library_allowed(settings_, access_policy::library_key(connection_id, library_id));
			access_policy::set_library_allowed(settings_, connection_id, library_id, allowed);
			row.value = allowed ? "Allowed" : "Blocked";
			save();
			status_ = row.label + (allowed ? " is allowed" : " is blocked everywhere");
			status_error_ = false;
		}
		return;
	}
	if (row.kind == INCLUDE_STREMIO) {
		settings_.unified_stremio = !settings_.unified_stremio;
		row.value = settings_.unified_stremio ? "On" : "Off";
		save();
		status_ = settings_.unified_stremio ? "Stremio may join Unified Home" : "Stremio stays its own Home";
		status_error_ = false;
		return;
	}
	if (row.kind == INCLUDE) {
		const bool now_on = !settings_.unified_service(row.key);
		settings_.unified_services[row.key] = now_on;
		row.value = now_on ? "On" : "Off";
		save();
		status_ = now_on ? "That service may join Unified Home when it is on"
						 : "That service stays independent";
		status_error_ = false;
		return;
	}
	if (row.kind == UNIFIED) {
		settings_.unified_home = !settings_.unified_home;
		row.value = settings_.unified_home ? "On" : "Off";
		save();
		status_ = settings_.unified_home
				? "Unified Home is on for included services; each server's own page is unchanged"
				: "Unified Home is off; every service keeps its own page only";
		status_error_ = false;
		return;
	}
	if (row.kind != DESTINATION && row.kind != SERVICE) return;
	row.access = next_access(row.access, direction);
	row.value = profile_controls::access_name(row.access);
	if (row.kind == DESTINATION) profile_controls::set_destination(settings_, row.key, row.access);
	else profile_controls::set_service(settings_, row.key, row.access);
	save();
	status_ = row.label + ": " + row.value;
	status_error_ = false;
}

void ProfileControlsScreen::activate() {
	if (rows_.empty()) return;
	const Row &row = rows_[index_];
	if (row.kind == PIN) {
		ask_pin(true);
		return;
	}
	if (locked_) {
		ask_pin_to_unlock();
		return;
	}
	cycle(1);
}

void ProfileControlsScreen::ask_pin(bool setting_new) {
	const std::string profile = profile_controls::active_profile_id();
	const bool had_pin = settings_.has_parent_pin();
	std::weak_ptr<int> alive = std::make_shared<int>(0); // this screen owns no async work
	(void)alive;
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_,
			setting_new ? "Parent PIN" : "Enter parent PIN",
			setting_new ? "Four digits. It unlocks these controls and is stored only as a fingerprint."
						: "Four digits to change this profile's controls.",
			std::string(), true,
			[this, profile, setting_new, had_pin](bool accepted, const std::string &text) {
				if (!accepted) return;
				if (!profile_controls::valid_pin(text)) {
					status_ = "The parent PIN must be four digits.";
					status_error_ = true;
					return;
				}
				if (setting_new) {
					profile_controls::set_parent_pin(settings_, text);
					locked_ = false;
					save();
					status_ = had_pin ? "Parent PIN changed" : "Parent PIN set; these controls now need it";
					status_error_ = false;
				} else {
					const profile_controls::PinResult result = profile_controls::pin_check(settings_, text);
					if (result == profile_controls::PinResult::Ok) {
						locked_ = false;
						status_ = "Controls unlocked for this visit";
						status_error_ = false;
						save(); // upgrades an old fingerprint and clears the counters
					} else if (result == profile_controls::PinResult::Throttled) {
						status_ = "Too many wrong PINs. Try again in " +
								std::to_string(profile_controls::pin_retry_after(settings_)) + "s.";
						status_error_ = true;
					} else {
						status_ = "That PIN does not match";
						status_error_ = true;
						save(); // persist the attempt count and any lockout
					}
				}
				rebuild();
			}));
}

void ProfileControlsScreen::ask_pin_to_unlock() {
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Parent PIN",
			"Enter the four-digit PIN to change " +
					(stremio().logged_in() ? stremio().profile_label() : std::string("this profile")) + "'s controls.",
			std::string(), true,
			[this](bool accepted, const std::string &text) {
				if (!accepted) return;
				const profile_controls::PinResult result = profile_controls::pin_check(settings_, text);
				if (result == profile_controls::PinResult::Ok) {
					locked_ = false;
					status_ = "Controls unlocked for this visit";
					status_error_ = false;
					save();
				} else if (result == profile_controls::PinResult::Throttled) {
					status_ = "Too many wrong PINs. Try again in " +
							std::to_string(profile_controls::pin_retry_after(settings_)) + "s.";
					status_error_ = true;
				} else {
					status_ = "That PIN does not match";
					status_error_ = true;
					save();
				}
			}));
}

void ProfileControlsScreen::update(double dt, uint32_t pressed) {
	if (bar_.handle_shoulders(pressed, fonts_, nav_)) return;
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (locked_ && !asked_) {
		asked_ = true;
		ask_pin_to_unlock();
	}
	if (clear_armed_ > 0) clear_armed_ -= (int)dt;
	if (!locked_ && (pressed & platform::BUTTON_UP)) index_ = std::max(0, index_ - 1);
	if (!locked_ && (pressed & platform::BUTTON_DOWN)) index_ = std::min((int)rows_.size() - 1, index_ + 1);
	if (!locked_ && (pressed & platform::BUTTON_LEFT)) cycle(-1);
	if (!locked_ && (pressed & platform::BUTTON_RIGHT)) cycle(1);
	if (!locked_ && (pressed & platform::BUTTON_TRIANGLE)) ask_pin(true);
	if (!locked_ && (pressed & platform::BUTTON_SQUARE) && rows_[index_].kind == PIN) {
		// Square removes the parent lock, but only after a second press: it is
		// the one action here that lowers protection.
		if (clear_armed_ > 0) {
			profile_controls::set_parent_pin(settings_, "");
			clear_armed_ = 0;
			save();
			status_ = "Parent PIN removed";
			status_error_ = false;
			rebuild();
		} else {
			clear_armed_ = 4;
			status_ = "Press " + ui::prompt_name(ui::Prompt::Square) + " again to remove the parent PIN";
			status_error_ = true;
		}
	}
	if (pressed & platform::BUTTON_ACCEPT) activate();
	for (int i = 0; i < (int)rows_.size(); i++) {
		rows_[i].focus = ui::approach(rows_[i].focus, !locked_ && i == index_ ? 1.0f : 0.0f, dt);
	}
}

void ProfileControlsScreen::draw(Renderer &r) {
	r.text(fonts_.page_header, "This profile", margin_x(), S(96), theme::BASE_CONTENT);
	const std::string who = (stremio().logged_in() ? stremio().profile_label() : std::string("Local profile")) +
			"  \xC2\xB7  " + (stremio().logged_in() ? stremio().user_email() : std::string("signed out"));
	r.text(fonts_.small, fonts_.small.ellipsize(who, tabs::content_right() - margin_x()), margin_x(), S(140),
			theme::BASE_CONTENT_MUTED);

	const float R = theme::radius_field();
	const float pitch = item_h() + item_gap();
	const int visible = std::max(1, (int)((S(800) - items_top()) / pitch));
	const int first = std::clamp(index_ - visible + 1, 0, std::max(0, (int)rows_.size() - visible));
	for (int i = first; i < (int)rows_.size() && i < first + visible; i++) {
		const Row &row = rows_[i];
		const float y = items_top() + (i - first) * pitch;
		const Color tone = row.access == profile_controls::Access::BLOCKED ? theme::ERROR : theme::PRIMARY;
		ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, row.focus, 1.02f, tone);
		r.rounded_rect(margin_x(), y, item_w(), item_h(), R, theme::BASE_200);
		r.text(fonts_.card_title, row.label, margin_x() + S(26), y + item_h() / 2 + S(8), theme::BASE_CONTENT);
		const Color value_color = row.access == profile_controls::Access::BLOCKED ? theme::ERROR
				: row.access == profile_controls::Access::HIDDEN          ? theme::BASE_CONTENT_MUTED
																		 : theme::ACCENT;
		const Color shown = row.kind == DESTINATION || row.kind == SERVICE ? value_color : theme::BASE_CONTENT_MUTED;
		const float vw = fonts_.body.measure(row.value);
		r.text(fonts_.body, row.value, margin_x() + item_w() - S(26) - vw, y + item_h() / 2 + S(8), shown);
		ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, row.focus);
#if !defined(PRISM_CONSOLE)
		ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
	}

	const float footer_y = items_top() + visible * pitch + S(18);
	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, item_w()), margin_x(), footer_y,
				status_error_ ? theme::ERROR : theme::ACCENT);
	}
	// Say what the states actually do, in one line: nothing here claims to be
	// more than it is.
	const char *legend = locked_ ? "Locked by the parent PIN: enter it to change anything here."
								 : "Shown: shortcut and page \xC2\xB7 Hidden: shortcut only \xC2\xB7 Blocked: refused even if reached.";
	r.text(fonts_.small, fonts_.small.ellipsize(legend, item_w()), margin_x(), footer_y + S(28),
			locked_ ? theme::WARNING : theme::BASE_CONTENT_MUTED);
	const std::vector<ui::Hint> hints = locked_
			? std::vector<ui::Hint>{ { ui::Prompt::Accept, "Enter PIN" }, { ui::Prompt::Back, "Back" } }
			: std::vector<ui::Hint>{ { ui::Prompt::Accept, "Toggle" }, { ui::Prompt::Triangle, "Set PIN" },
					  { ui::Prompt::Square, "Clear PIN" }, { ui::Prompt::Back, "Back" } };
	ui::hints(r, fonts_.small, hints, margin_x(), theme::canvas_h() - S(46));
	bar_.draw(r, fonts_);
}
