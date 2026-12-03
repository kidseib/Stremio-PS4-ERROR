#include "connected_services_screen.h"

#include "../platform/platform.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "components.h"
#include "keyboard_screen.h"
#include "provider_screen.h"
#include "theme.h"

#include <algorithm>

namespace {
using theme::S;

float margin_x() { return tabs::content_left(); }
float item_w() { return S(1120); }
float item_h() { return S(92); }
float item_gap() { return S(14); }
float items_top() { return S(190); }
const float REMOVE_CONFIRM_SECONDS = 3.0f;

// The values of one add-service attempt, carried across the three entry steps.
struct Draft {
	std::string url, user, password;
};
} // namespace

ConnectedServicesScreen::ConnectedServicesScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	rebuild();
}

void ConnectedServicesScreen::rebuild() {
	std::vector<Row> rows;
	Row add;
	add.add = true;
	add.label = "Add Jellyfin server";
	add.detail = "Sign in to a Jellyfin server you already own";
	rows.push_back(add);
	for (const providers::Connection &c : providers::store().all()) {
		Row row;
		row.id = c.id;
		row.enabled = c.enabled;
		row.in_rail = c.in_rail;
		row.label = c.label;
		row.detail = std::string(providers::kind_name(c.kind)) + "  \xC2\xB7  " + c.base_url + "  \xC2\xB7  " +
				(c.enabled ? "Enabled" : "Disabled") + (c.in_rail ? "  \xC2\xB7  In rail" : "  \xC2\xB7  Hidden");
		rows.push_back(row);
	}
	const std::string keep = index_ < (int)rows_.size() ? rows_[index_].id : "";
	for (size_t i = 0; i < rows.size() && i < rows_.size(); i++) {
		if (!keep.empty() && rows[i].id == keep) index_ = (int)i;
	}
	rows_.swap(rows);
	index_ = std::clamp(index_, 0, (int)rows_.size() - 1);
}

void ConnectedServicesScreen::begin_add() {
	status_.clear();
	status_is_error_ = false;
	auto draft = std::make_shared<Draft>();
	// The address is normalized before any credential is typed, so a typo
	// fails fast and cannot reach a server the user did not mean.
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Add Jellyfin server",
			"Server address, e.g. 192.168.1.5:8096 or https://media.example/jellyfin", std::string(), false,
			[this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				std::string url, error;
				if (!providers::normalize_base_url(text, url, error)) {
					status_ = error;
					status_is_error_ = true;
					return;
				}
				draft->url = url;
				if (url.rfind("http://", 0) == 0) {
					status_ = "That server is not encrypted: sign-in works, but the password crosses the network in the clear.";
					status_is_error_ = false;
				}
				ask_user(draft);
			}));
}

void ConnectedServicesScreen::ask_user(std::shared_ptr<Draft> draft) {
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Jellyfin user name",
			"The account on " + draft->url + " to sign in as", draft->user, false,
			[this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				if (text.empty()) {
					status_ = "Enter the Jellyfin user name";
					status_is_error_ = true;
					return;
				}
				draft->user = text;
				ask_password(draft, std::string());
			}));
}

void ConnectedServicesScreen::ask_password(std::shared_ptr<Draft> draft, const std::string &reason) {
	const std::string prompt = reason.empty() ? "Password for " + draft->user
											  : reason + "  Press Done to try again.";
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Jellyfin password", prompt, std::string(), true,
			[this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				draft->password = text;
				sign_in(draft);
			}));
}

void ConnectedServicesScreen::sign_in(std::shared_ptr<Draft> draft) {
	status_ = "Signing in to " + draft->url + "\xE2\x80\xA6";
	status_is_error_ = false;
	providers::Connection connection;
	connection.kind = providers::Kind::JELLYFIN;
	connection.base_url = draft->url;
	connection.username = draft->user;
	connection.device_id = providers::new_device_id(connection.kind);
	std::weak_ptr<int> alive = alive_;
	jellyfin::login(connection, draft->user, draft->password,
			[this, alive, connection](bool ok, const jellyfin::Auth &auth, const std::string &error) {
				if (alive.expired()) return;
				if (!ok) {
					status_ = error;
					status_is_error_ = true;
					auto again = std::make_shared<Draft>();
					// Re-enter only the password: the address and user are known.
					again->url = connection.base_url;
					again->user = connection.username;
					ask_password(again, error);
					return;
				}
				providers::Connection saved = connection;
				saved.label = auth.server_name.empty() ? jellyfin::server_label(connection.base_url) : auth.server_name;
				saved.username = auth.user_name;
				saved.user_id = auth.user_id;
				saved.token = auth.token;
				providers::store().add(saved);
				const bool ok_save = providers::save_store();
				status_ = ok_save ? "Connected to " + saved.label + " as " + saved.username
								  : "Connected to " + saved.label + ", but the connection could not be saved";
				status_is_error_ = !ok_save;
				rebuild();
			});
}

void ConnectedServicesScreen::activate() {
	if (rows_.empty()) return;
	if (rows_[index_].add) {
		begin_add();
		return;
	}
	// Open this server on its own page. Cross used to toggle "enabled", which
	// left no way to browse a connection from setup; Left/Right still toggles it.
	providers::Connection *c = providers::store().find(rows_[index_].id);
	if (!c) return;
	nav_.push(std::make_unique<ProviderScreen>(fonts_, nav_, c->id, true));
}

void ConnectedServicesScreen::toggle_enabled() {
	if (rows_.empty() || rows_[index_].add) return;
	providers::Connection *c = providers::store().find(rows_[index_].id);
	if (!c) return;
	c->enabled = !c->enabled;
	const bool saved = providers::save_store();
	status_ = saved ? std::string(c->enabled ? "Enabled " : "Disabled ") + c->label
					: "Could not save the connection list";
	status_is_error_ = !saved;
	rebuild();
}

void ConnectedServicesScreen::toggle_rail() {
	if (rows_.empty() || rows_[index_].add) return;
	providers::Connection *c = providers::store().find(rows_[index_].id);
	if (!c) return;
	c->in_rail = !c->in_rail;
	const bool saved = providers::save_store();
	status_ = saved ? std::string(c->in_rail ? "Showing " : "Hiding ") + c->label + (c->in_rail ? " in the rail" : " from the rail")
					: "Could not save the connection list";
	status_is_error_ = !saved;
	rebuild();
}

void ConnectedServicesScreen::remove_selected() {
	if (rows_.empty() || rows_[index_].add) return;
	if (remove_armed_ <= 0) {
		remove_armed_ = REMOVE_CONFIRM_SECONDS;
		status_ = "Press Triangle again to remove " + rows_[index_].label;
		status_is_error_ = false;
		return;
	}
	const std::string label = rows_[index_].label;
	providers::store().remove(rows_[index_].id);
	remove_armed_ = 0;
	const bool saved = providers::save_store();
	status_ = saved ? "Removed " + label : "Removed " + label + ", but the list could not be saved";
	status_is_error_ = !saved;
	index_ = std::max(0, index_ - 1);
	rebuild();
}

void ConnectedServicesScreen::update(double dt, uint32_t pressed) {
	if (remove_armed_ > 0) remove_armed_ -= (float)dt;
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
	if (pressed & platform::BUTTON_DOWN) index_ = std::min((int)rows_.size() - 1, index_ + 1);
	if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) toggle_enabled();
	if (pressed & platform::BUTTON_ACCEPT) activate();
	if (pressed & platform::BUTTON_SQUARE) toggle_rail();
	if (pressed & platform::BUTTON_OPTIONS) test_selected();
	if (pressed & platform::BUTTON_TRIANGLE) remove_selected();
}

// Options probes the saved session on the server without changing it. A 401
// here means the token itself is no longer accepted (revoked device, restored
// server, legacy-only auth on a newer Jellyfin): the row still exists, and
// opening it offers "Sign in again".
void ConnectedServicesScreen::test_selected() {
	if (rows_.empty() || rows_[index_].add) {
		status_ = "Add a Jellyfin server first; Options then checks its session.";
		status_is_error_ = false;
		return;
	}
	const providers::Connection *found = providers::store().find(rows_[index_].id);
	if (!found) return;
	const providers::Connection probe = *found; // the store may move under us later
	status_ = "Checking " + probe.label + "\xE2\x80\xA6";
	status_is_error_ = false;
	std::weak_ptr<int> alive = alive_;
	jellyfin::test_connection(probe, [this, alive](bool ok, const std::string &detail) {
		if (alive.expired()) return;
		status_ = detail;
		status_is_error_ = !ok;
	});
}

void ConnectedServicesScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, 1920, 1080, theme::BASE_100, 0.0f, 0.45f);
	r.text(fonts_.page_header, "Connected services", margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.small, "Native connections that live inside Prism. Independent of your Stremio account and usable without it.",
			margin_x(), S(150), theme::BASE_CONTENT_MUTED);

	for (int i = 0; i < (int)rows_.size(); i++) {
		const Row &row = rows_[i];
		const float y = items_top() + i * (item_h() + item_gap());
		const bool focused = i == index_;
		const float R = theme::radius_field();
		if (focused) ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f, 1.01f);
		r.rounded_rect(margin_x(), y, item_w(), item_h(), R, row.add ? mix(theme::BASE_200, theme::PRIMARY, 0.16f) : theme::BASE_200);
		r.text(fonts_.card_title, row.label, margin_x() + S(26), y + S(38), theme::BASE_CONTENT);
		r.text(fonts_.small, fonts_.small.ellipsize(row.detail, item_w() - S(52)), margin_x() + S(26), y + S(68),
				row.enabled ? theme::BASE_CONTENT_MUTED : theme::WARNING);
		if (!row.add) ui::status(r, margin_x() + item_w() - S(30), y + item_h() / 2, row.enabled ? theme::ACCENT : theme::BASE_300);
		if (focused) ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f);
	}

	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, 1400), margin_x(), S(720),
				status_is_error_ ? theme::ERROR : theme::PRIMARY);
	}
	r.text(fonts_.small, "The token is stored in the app's private data folder (not encrypted).", margin_x(), S(752),
			theme::BASE_CONTENT_MUTED);

	const std::vector<ui::Hint> hints = { { "\xC3\x97", "Open" }, { "\xE2\x86\xBA \xE2\x86\xBB", "Enable" },
		{ "\xE2\x96\xA1", "Show in rail" }, { "OPTIONS", "Test connection" }, { "\xE2\x96\xB3", "Remove" },
		{ "\xE2\x97\x8B", "Back" } };
	ui::hints(r, fonts_.small, hints, margin_x(), 1080 - S(46));
}
