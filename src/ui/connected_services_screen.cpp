#include "connected_services_screen.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "../providers/provider_client.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/plex.h"
#include "components.h"
#include "home_screen.h"
#include "keyboard_screen.h"
#include "login_screen.h"
#include "provider_screen.h"
#include "youtube_screen.h"
#include "theme.h"

#include <algorithm>

namespace {
using theme::S;

float margin_x() { return tabs::content_left(); }
float item_w() { return S(1120); }
float item_h() { return S(66); }
float item_gap() { return S(10); }
float items_top() { return S(190); }
const float REMOVE_CONFIRM_SECONDS = 3.0f;
} // namespace

ConnectedServicesScreen::ConnectedServicesScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	rebuild();
	// The scan starts here, not at launch: opening this page is the only thing
	// that costs a probe, and anything found is listed as it arrives.
	start_discovery();
}

void ConnectedServicesScreen::rebuild() {
	std::vector<Row> rows;
	const std::string keep = index_ < (int)rows_.size() ? rows_[index_].key : "";

	// 1.9.0: Stremio is one service among the others. It is always listed (even
	// when it is the only connection) unless this profile chose to hide it; a
	// blocked profile still sees a row explaining why, not a silent absence.
	const profile_controls::Settings rules = profile_controls::current();
	if (access_policy::stremio_visible(rules) || !access_policy::stremio_allowed(rules)) {
		Row stremio_row;
		stremio_row.kind = Kind::STREMIO;
		stremio_row.key = "stremio";
		stremio_row.label = "Stremio";
		stremio_row.enabled = stremio().logged_in();
		if (!access_policy::stremio_allowed(rules)) {
			stremio_row.detail = "Blocked for this profile";
		} else if (stremio_row.enabled) {
			stremio_row.detail = "Signed in as " + stremio().user_email() +
					(stremio().profile_label().empty() ? "" : "  \xC2\xB7  " + stremio().profile_label()) +
					"  \xC2\xB7  Catalogs, library and progress";
		} else {
			stremio_row.detail = "Not connected  \xC2\xB7  Sign in with a QR code; the native servers keep working";
		}
		rows.push_back(std::move(stremio_row));
	}

	// YouTube is a source beside the servers: no account, search and play.
	{
		Row youtube_row;
		youtube_row.kind = Kind::YOUTUBE;
		youtube_row.key = "youtube";
		youtube_row.label = "YouTube";
		youtube_row.detail = "Search public videos and play them  \xC2\xB7  No account or key needed";
		rows.push_back(youtube_row);
	}

	const std::pair<Kind, providers::Kind> adds[] = {
		{ Kind::ADD, providers::Kind::JELLYFIN },
		{ Kind::ADD_EMBY, providers::Kind::EMBY },
		{ Kind::ADD_PLEX, providers::Kind::PLEX },
	};
	for (const auto &entry : adds) {
		Row add;
		add.kind = entry.first;
		add.server_kind = entry.second;
		add.key = entry.first == Kind::ADD ? "add" : (entry.first == Kind::ADD_EMBY ? "add_emby" : "add_plex");
		add.label = std::string("Add ") + providers::kind_name(entry.second) + " server";
		if (entry.second == providers::Kind::PLEX) {
			add.detail = "Your server address and your own Plex token; its rows then play like any server";
		} else if (entry.second == providers::Kind::EMBY) {
			add.detail = "Sign in to an Emby server you already own";
		} else {
			add.detail = "Sign in to a Jellyfin server you already own";
		}
		rows.push_back(add);
	}
	for (const providers::Connection &c : providers::store().all()) {
		Row row;
		row.kind = Kind::SERVER;
		row.key = "server:" + c.id;
		row.id = c.id;
		row.enabled = c.enabled;
		row.in_rail = c.in_rail;
		row.label = c.label;
		row.detail = std::string(providers::kind_name(c.kind)) + "  \xC2\xB7  " + c.base_url + "  \xC2\xB7  " +
				(c.enabled ? "Enabled" : "Disabled") + (c.in_rail ? "  \xC2\xB7  In rail" : "  \xC2\xB7  Hidden");
		rows.push_back(row);
	}
	int restored = -1;
	for (size_t i = 0; i < rows.size(); i++) {
		if (!keep.empty() && rows[i].key == keep) {
			restored = (int)i;
			break;
		}
	}
	if (restored >= 0) index_ = restored;
	rows_.swap(rows);
	index_ = std::clamp(index_, 0, (int)rows_.size() - 1);
}

const ConnectedServicesScreen::Row *ConnectedServicesScreen::selected_row() const {
	if (index_ < 0 || index_ >= (int)rows_.size()) return nullptr;
	return &rows_[index_];
}

void ConnectedServicesScreen::begin_add(providers::Kind kind, const std::string &address) {
	status_.clear();
	status_is_error_ = false;
	auto draft = std::make_shared<Draft>();
	draft->kind = kind;
	const std::string what = providers::kind_name(kind);
	const std::string example = kind == providers::Kind::EMBY ? "emby" : "jellyfin";
	// The address is normalized before any credential is typed, so a typo
	// fails fast and cannot reach a server the user did not mean.
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Add " + what + " server",
			"Server address, e.g. 192.168.1.5:8096 or https://media.example/" + example, address, false,
			[this, draft, kind](bool accepted, const std::string &text) {
				if (!accepted) return;
				std::string url, error;
				if (!providers::normalize_base_url(text, kind, url, error)) {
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
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, std::string(providers::kind_name(draft->kind)) + " user name",
			"The account on " + draft->url + " to sign in as", draft->user, false,
			[this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				if (text.empty()) {
					status_ = "Enter the " + std::string(providers::kind_name(draft->kind)) + " user name";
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
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, std::string(providers::kind_name(draft->kind)) + " password", prompt,
			std::string(), true,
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
	connection.kind = draft->kind;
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
					again->kind = connection.kind;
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

// Plex has no user and password at the server: the owner pairs a token once.
// The token is typed here, kept only in the connection, and one read-only
// request (/identity) proves it before anything is saved.
void ConnectedServicesScreen::begin_plex() {
	status_.clear();
	status_is_error_ = false;
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Add Plex server",
			"Server address, e.g. 192.168.1.5:32400 or http://plex.example:32400", std::string(), false,
			[this](bool accepted, const std::string &text) {
				if (!accepted) return;
				std::string url, error;
				if (!providers::normalize_base_url(text, providers::Kind::PLEX, url, error)) {
					status_ = error;
					status_is_error_ = true;
					return;
				}
				auto draft = std::make_shared<Draft>();
				draft->kind = providers::Kind::PLEX;
				draft->url = url;
				ask_plex_token(draft);
			}));
}

void ConnectedServicesScreen::ask_plex_token(std::shared_ptr<Draft> draft) {
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Plex token",
			"Your own Plex token: on plex.tv open Account, then Authorised devices, and copy the token for this server",
			std::string(), true, [this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				if (text.empty()) {
					status_ = "Enter your Plex token";
					status_is_error_ = true;
					ask_plex_token(draft);
					return;
				}
				draft->token = text;
				add_plex(draft);
			}));
}

void ConnectedServicesScreen::add_plex(std::shared_ptr<Draft> draft) {
	providers::Connection connection;
	connection.kind = providers::Kind::PLEX;
	connection.base_url = draft->url;
	connection.token = draft->token;
	connection.device_id = providers::new_device_id(connection.kind);
	connection.username = "Plex";
	connection.label = jellyfin::server_label(connection.base_url);
	status_ = "Checking " + draft->url + "\xE2\x80\xA6";
	status_is_error_ = false;
	std::weak_ptr<int> alive = alive_;
	plex::validate(connection, [this, alive, connection](bool ok, const std::string &detail) {
		if (alive.expired()) return;
		if (!ok) {
			status_ = detail.empty() ? "That server did not accept the token." : detail;
			status_is_error_ = true;
			auto again = std::make_shared<Draft>();
			again->kind = providers::Kind::PLEX;
			again->url = connection.base_url;
			ask_plex_token(again);
			return;
		}
		providers::Connection saved = connection;
		// validate() answers "Connected to <friendly name>." — keep the name.
		std::string name = detail;
		if (name.rfind("Connected to ", 0) == 0) name = name.substr(13);
		while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
		saved.label = name.empty() || name == "Plex" ? jellyfin::server_label(connection.base_url) : name;
		providers::store().add(saved);
		const bool ok_save = providers::save_store();
		status_ = ok_save ? "Connected to " + saved.label
						  : "Connected to " + saved.label + ", but the connection could not be saved";
		status_is_error_ = !ok_save;
		rebuild();
	});
}

// The scan is stepped from update(): one probe per service, then whatever has
// answered is read without waiting. Eight seconds is enough for a home
// network; after that the sockets close and the page is quiet again.
void ConnectedServicesScreen::start_discovery() {
	if (discovery_started_) return;
	discovery_started_ = true;
	discovery_[0].start(providers::Kind::JELLYFIN);
	discovery_[1].start(providers::Kind::EMBY);
}

void ConnectedServicesScreen::poll_discovery() {
	if (!discovery_started_) return;
	for (providers::ServerDiscovery &scan : discovery_) {
		if (!scan.running()) continue;
		scan.poll();
		if (scan.elapsed() > 8.0) {
			scan.stop();
			continue;
		}
		for (const providers::DiscoveredServer &found : scan.servers()) {
			bool known = false;
			for (const providers::Connection &c : providers::store().all()) {
				if (c.base_url == found.address) known = true;
			}
			for (const Row &row : rows_) {
				if (row.kind == Kind::FOUND && row.address == found.address) known = true;
			}
			if (known) continue; // already saved, or already listed
			Row row;
			row.kind = Kind::FOUND;
			row.key = "found:" + found.address;
			row.server_kind = scan.kind();
			row.address = found.address;
			row.label = found.name.empty() ? found.address : found.name;
			row.detail = std::string("Found on your network  \xC2\xB7  ") + providers::kind_name(scan.kind()) +
					"  \xC2\xB7  " + found.address + "  \xC2\xB7  " + ui::prompt_name(ui::Prompt::Accept) + " to add";
			rows_.push_back(row);
		}
	}
}

#if !defined(STREMIO_PS4)
void ConnectedServicesScreen::mouse_hover(int target) {
	if (target < 0 || target >= (int)rows_.size()) return;
	index_ = target;
	remove_armed_ = 0;
	sign_out_armed_ = 0;
}

bool ConnectedServicesScreen::mouse_click(int target) {
	if (target < 0 || target >= (int)rows_.size()) return false;
	mouse_hover(target);
	return true; // Select opens the service or Add
}

void ConnectedServicesScreen::mouse_wheel(float delta) {
	if (delta == 0 || rows_.empty()) return;
	index_ = std::clamp(index_ + (delta > 0 ? -1 : 1), 0, (int)rows_.size() - 1);
	remove_armed_ = 0;
	sign_out_armed_ = 0;
}
#endif

void ConnectedServicesScreen::activate() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind == Kind::ADD || row->kind == Kind::ADD_EMBY) {
		begin_add(row->server_kind);
		return;
	}
	if (row->kind == Kind::ADD_PLEX) {
		begin_plex();
		return;
	}
	if (row->kind == Kind::FOUND) {
		begin_add(row->server_kind, row->address);
		return;
	}
	if (row->kind == Kind::YOUTUBE) {
		nav_.push(std::make_unique<YouTubeScreen>(fonts_, nav_));
		return;
	}
	if (row->kind == Kind::STREMIO) {
		if (!access_policy::stremio_allowed(profile_controls::current())) {
			status_ = "Stremio is blocked for this profile. Change This profile to allow it.";
			status_is_error_ = true;
			return;
		}
		open_stremio();
		return;
	}
	// Open this server on its own page. Cross used to toggle "enabled", which
	// left no way to browse a connection from setup; Left/Right still toggles it.
	providers::Connection *c = providers::store().find(row->id);
	if (!c) return;
	nav_.push(std::make_unique<ProviderScreen>(fonts_, nav_, c->id, true));
}

// The dedicated Stremio hub keeps its own page, exactly like a server page.
// When signed out, the row is the way back into the QR sign-in without making
// Stremio look required for the rest of Prism.
void ConnectedServicesScreen::open_stremio() {
	if (stremio().logged_in()) {
		nav_.push(std::make_unique<HomeScreen>(fonts_, nav_, true));
		return;
	}
	nav_.push(std::make_unique<LoginScreen>(fonts_, nav_));
}

void ConnectedServicesScreen::toggle_enabled() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind == Kind::STREMIO) {
		status_ = stremio().logged_in()
				? "Stremio is signed in. " + ui::prompt_name(ui::Prompt::Options) + " signs it out."
				: "Stremio is not connected. " + ui::prompt_name(ui::Prompt::Accept) + " opens sign-in.";
		status_is_error_ = false;
		return;
	}
	if (row->kind != Kind::SERVER) return;
	providers::Connection *c = providers::store().find(row->id);
	if (!c) return;
	c->enabled = !c->enabled;
	const bool saved = providers::save_store();
	status_ = saved ? std::string(c->enabled ? "Enabled " : "Disabled ") + c->label
					: "Could not save the connection list";
	status_is_error_ = !saved;
	rebuild();
}

void ConnectedServicesScreen::toggle_rail() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind != Kind::SERVER) {
		status_ = "Only server pages have a rail shortcut.";
		status_is_error_ = false;
		return;
	}
	providers::Connection *c = providers::store().find(row->id);
	if (!c) return;
	c->in_rail = !c->in_rail;
	const bool saved = providers::save_store();
	status_ = saved ? std::string(c->in_rail ? "Showing " : "Hiding ") + c->label + (c->in_rail ? " in the rail" : " from the rail")
					: "Could not save the connection list";
	status_is_error_ = !saved;
	rebuild();
}

void ConnectedServicesScreen::remove_selected() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind != Kind::SERVER) {
		status_ = row->kind == Kind::STREMIO
				? "Sign out of Stremio with " + ui::prompt_name(ui::Prompt::Options) +
						"; its account is not removed here."
				: std::string("There is nothing to remove on this row.");
		status_is_error_ = false;
		return;
	}
	if (remove_armed_ <= 0) {
		remove_armed_ = REMOVE_CONFIRM_SECONDS;
		status_ = "Press " + ui::prompt_name(ui::Prompt::Triangle) + " again to remove " + row->label;
		status_is_error_ = false;
		return;
	}
	const std::string label = row->label;
	providers::store().remove(row->id);
	remove_armed_ = 0;
	const bool saved = providers::save_store();
	status_ = saved ? "Removed " + label : "Removed " + label + ", but the list could not be saved";
	status_is_error_ = !saved;
	index_ = std::max(0, index_ - 1);
	rebuild();
}

void ConnectedServicesScreen::update(double dt, uint32_t pressed) {
	poll_discovery();
	if (remove_armed_ > 0) remove_armed_ -= (float)dt;
	if (sign_out_armed_ > 0) sign_out_armed_ -= (float)dt;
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
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind == Kind::YOUTUBE) {
		status_ = "YouTube needs no session. Open it to search.";
		status_is_error_ = false;
		return;
	}
	if (row->kind != Kind::SERVER) {
		status_ = "Add a server first; " + ui::prompt_name(ui::Prompt::Options) + " then checks its session.";
		status_is_error_ = false;
		return;
	}
	if (row->kind == Kind::STREMIO) {
		sign_out_stremio();
		return;
	}
	const providers::Connection *found = providers::store().find(row->id);
	if (!found) return;
	const providers::Connection probe = *found; // the store may move under us later
	status_ = "Checking " + probe.label + "\xE2\x80\xA6";
	status_is_error_ = false;
	std::weak_ptr<int> alive = alive_;
	provider_client::test_connection(probe, [this, alive](bool ok, const std::string &detail) {
		if (alive.expired()) return;
		status_ = detail;
		status_is_error_ = !ok;
	});
}

// Stremio sign-out is a local session change only: Jellyfin connections,
// Prism collections and profile rules are untouched, and Home keeps working
// from the remaining services (main.cpp chooses the root screen).
void ConnectedServicesScreen::sign_out_stremio() {
	if (!stremio().logged_in()) {
		status_ = "Stremio is not connected. " + ui::prompt_name(ui::Prompt::Accept) + " opens sign-in.";
		status_is_error_ = false;
		return;
	}
	if (sign_out_armed_ <= 0) {
		sign_out_armed_ = REMOVE_CONFIRM_SECONDS;
		status_ = "Press " + ui::prompt_name(ui::Prompt::Options) +
				" again to sign out of Stremio. Saved Prism titles and servers stay.";
		status_is_error_ = false;
		return;
	}
	sign_out_armed_ = 0;
	stremio().logout();
	status_ = "Signed out of Stremio. The native services are still available.";
	status_is_error_ = false;
	rebuild();
}

void ConnectedServicesScreen::draw(Renderer &r) {
	r.vertical_fade(0, 0, 1920, 1080, theme::BASE_100, 0.0f, 0.45f);
	r.text(fonts_.page_header, "Connected services", margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.small, "Stremio, YouTube, and every Jellyfin, Emby or Plex server, side by side. Each is independent; any one of them is enough to use Prism.",
			margin_x(), S(150), theme::BASE_CONTENT_MUTED);
	const bool scanning = (discovery_started_ && discovery_[0].running()) || (discovery_started_ && discovery_[1].running());
	if (scanning && status_.empty()) {
		r.text(fonts_.small, "Scanning your network for Jellyfin and Emby servers\xE2\x80\xA6", margin_x(), S(720),
				theme::BASE_CONTENT_MUTED);
	}
	const int visible = std::max(1, (int)((S(700) - items_top()) / (item_h() + item_gap())));
	const int first = std::clamp(index_ - visible + 1, 0, std::max(0, (int)rows_.size() - visible));
	for (int i = first; i < (int)rows_.size() && i < first + visible; i++) {
		const Row &row = rows_[i];
		const float y = items_top() + (i - first) * (item_h() + item_gap());
		const bool focused = i == index_;
		const float R = theme::radius_field();
		if (focused) ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f, 1.01f);
		const bool add = row.kind == Kind::ADD || row.kind == Kind::ADD_EMBY || row.kind == Kind::ADD_PLEX;
		const bool found = row.kind == Kind::FOUND;
		const bool stremio_row = row.kind == Kind::STREMIO;
		r.rounded_rect(margin_x(), y, item_w(), item_h(), R,
				add ? mix(theme::BASE_200, theme::PRIMARY, 0.16f)
					: (found ? mix(theme::BASE_200, theme::ACCENT, 0.14f) : theme::BASE_200));
		r.text(fonts_.card_title, row.label, margin_x() + S(26), y + S(28), theme::BASE_CONTENT);
		const bool blocked = stremio_row && !access_policy::stremio_allowed(profile_controls::current());
		r.text(fonts_.small, fonts_.small.ellipsize(row.detail, item_w() - S(52)), margin_x() + S(26), y + S(52),
				blocked || !row.enabled ? theme::WARNING : theme::BASE_CONTENT_MUTED);
		if (!add && !found) ui::status(r, margin_x() + item_w() - S(30), y + item_h() / 2,
				row.enabled ? theme::ACCENT : theme::BASE_300);
		if (focused) ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(i, margin_x(), y, item_w(), item_h());
#endif
	}

	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, 1400), margin_x(), S(720),
				status_is_error_ ? theme::ERROR : theme::PRIMARY);
	}
	r.text(fonts_.small, "Server tokens are stored in the app's private data folder (not encrypted). Stremio keeps its own session; YouTube needs none.",
			margin_x(), S(752), theme::BASE_CONTENT_MUTED);

	const std::vector<ui::Hint> hints = { { ui::Prompt::Accept, "Open" }, { ui::Prompt::LeftRight, "Enable" },
		{ ui::Prompt::Square, "Show in rail" }, { ui::Prompt::Options, "Test / sign out" },
		{ ui::Prompt::Triangle, "Remove server" }, { ui::Prompt::Back, "Back" } };
	ui::hints(r, fonts_.small, hints, margin_x(), 1080 - S(46));
#if !defined(STREMIO_PS4)
	ui::mouse_back_edge(margin_x());
#endif
}
