#include "connected_services_screen.h"

#include "../providers/plex.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "components.h"
#include "home_screen.h"
#include "keyboard_screen.h"
#include "jellyfin_quick_connect_screen.h"
#include "plex_link_screen.h"
#include "server_discovery_screen.h"
#include "login_screen.h"
#include "provider_screen.h"
#include "search_screen.h"
#include "youtube_account_screen.h"
#include "theme.h"

#include <algorithm>

namespace {
using theme::S;

float margin_x() { return tabs::content_left(); }
float item_w() { return S(1120); }
float item_h() { return S(92); }
float item_gap() { return S(8); }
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

	// YouTube is built in (the PlayTube-derived InnerTube adapter), so it has no
	// server address or account to add. The row explains where it lives and
	// opens Search already filtered to YouTube.
	Row youtube_row;
	youtube_row.kind = Kind::YOUTUBE;
	youtube_row.key = "youtube";
	youtube_row.label = "YouTube";
	const bool youtube_rated = access_policy::rating_allowed(rules, "");
	youtube_row.enabled = rules.youtube_enabled && youtube_rated;
	youtube_row.detail = !rules.youtube_enabled
		? "Off for this profile  \xC2\xB7  Left/Right turns it on"
		: !youtube_rated ? "Blocked for this profile because YouTube videos have no age rating"
		: "Built in  \xC2\xB7  Guest search or optional account linking";
	rows.push_back(std::move(youtube_row));

	for (const providers::Kind service : { providers::Kind::JELLYFIN, providers::Kind::EMBY, providers::Kind::PLEX }) {
		Row add;
		add.kind = Kind::ADD;
		add.service = service;
		add.key = service == providers::Kind::EMBY ? "add-emby"
			: service == providers::Kind::PLEX ? "add-plex" : "add-jellyfin";
		add.label = "Add " + std::string(providers::kind_name(service)) + " server";
		add.detail = service == providers::Kind::PLEX
			? "Sign in with a short Plex code, or use a server token"
			: service == providers::Kind::JELLYFIN
			? "Find it on your network, then approve a short code; no password typing"
			: "Find it on your network, then sign in with your Emby account";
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
	if (rows_.empty()) {
		index_ = 0;
		scroll_ = 0;
	} else {
		index_ = std::clamp(index_, 0, (int)rows_.size() - 1);
		scroll_ = std::clamp(scroll_, 0, (int)rows_.size() - 1);
		keep_visible();
	}
}

int ConnectedServicesScreen::visible_capacity() const {
	const float pitch = item_h() + item_gap();
	return std::max(1, (int)((S(820) - items_top()) / pitch) + 1);
}

void ConnectedServicesScreen::keep_visible() {
	const int cap = visible_capacity();
	if (index_ < scroll_) scroll_ = index_;
	if (index_ >= scroll_ + cap) scroll_ = index_ - cap + 1;
	scroll_ = std::clamp(scroll_, 0, std::max(0, (int)rows_.size() - cap));
}

const ConnectedServicesScreen::Row *ConnectedServicesScreen::selected_row() const {
	if (index_ < 0 || index_ >= (int)rows_.size()) return nullptr;
	return &rows_[index_];
}

void ConnectedServicesScreen::begin_add(providers::Kind service) {
	status_.clear();
	status_is_error_ = false;
	if (service == providers::Kind::PLEX) {
		connect_plex();
		return;
	}
	// Jellyfin and Emby both answer the local discovery probe, so the common
	// case needs no address typed on a controller. Manual entry stays one row
	// away for remote servers and networks where broadcast is blocked.
	nav_.push(std::make_unique<ServerDiscoveryScreen>(fonts_, nav_, service,
			[this, service](bool picked, const std::string &url, const std::string &name) {
				if (!picked) {
					begin_manual_add(service);
					return;
				}
				auto draft = std::make_shared<Draft>();
				draft->service = service;
				draft->url = url;
				draft->label = name;
				if (url.rfind("http://", 0) == 0) {
					status_ = "That server is not encrypted: sign-in works, but the password crosses the network in the clear.";
					status_is_error_ = false;
				}
				if (service == providers::Kind::JELLYFIN) connect_jellyfin(draft);
				else ask_user(draft);
			}));
}

void ConnectedServicesScreen::begin_manual_add(providers::Kind service) {
	auto draft = std::make_shared<Draft>();
	draft->service = service;
	const std::string name = providers::kind_name(service);
	// The address is normalized before any credential is typed, so a typo
	// fails fast and cannot reach a server the user did not mean.
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Add " + name + " server",
			"Server address, e.g. 192.168.1.5:8096 or https://media.example/" + name, std::string(), false,
			[this, draft](bool accepted, const std::string &text) {
				if (!accepted) return;
				std::string url, error;
				if (!providers::normalize_base_url(text, draft->service, url, error)) {
					status_ = error;
					status_is_error_ = true;
					return;
				}
				draft->url = url;
				if (url.rfind("http://", 0) == 0) {
					status_ = "That server is not encrypted: sign-in works, but the password crosses the network in the clear.";
					status_is_error_ = false;
				}
				if (draft->service == providers::Kind::JELLYFIN) connect_jellyfin(draft);
				else ask_user(draft);
			}));
}

void ConnectedServicesScreen::connect_jellyfin(std::shared_ptr<Draft> draft) {
	providers::Connection connection;
	connection.kind = providers::Kind::JELLYFIN;
	connection.base_url = draft->url;
	connection.label = draft->label;
	connection.device_id = providers::new_device_id(connection.kind);
	std::weak_ptr<int> alive = alive_;
	nav_.push(std::make_unique<JellyfinQuickConnectScreen>(fonts_, nav_, connection,
			[this, alive, draft, connection](bool ok, const jellyfin::Auth &auth, const std::string &error,
							bool use_password) {
				if (alive.expired()) return;
				if (ok) {
					save_auth(connection, auth);
					return;
				}
				if (use_password) {
					ask_user(draft);
					return;
				}
				if (!error.empty()) {
					status_ = error;
					status_is_error_ = true;
				}
			}));
}

void ConnectedServicesScreen::save_auth(const providers::Connection &connection, const jellyfin::Auth &auth) {
	providers::Connection saved = connection;
	saved.label = !auth.server_name.empty() ? auth.server_name
			: !connection.label.empty() ? connection.label
			: jellyfin::server_label(connection.base_url);
	saved.username = auth.user_name;
	saved.user_id = auth.user_id;
	saved.token = auth.token;
	providers::store().add(saved);
	const bool ok_save = providers::save_store();
	status_ = ok_save ? "Connected to " + saved.label + " as " + saved.username
					  : "Connected to " + saved.label + ", but the connection could not be saved";
	status_is_error_ = !ok_save;
	rebuild();
}

void ConnectedServicesScreen::connect_plex() {
	std::weak_ptr<int> alive = alive_;
	nav_.push(std::make_unique<PlexLinkScreen>(fonts_, nav_,
			[this, alive](bool ok, providers::Connection connection, const std::string &detail) {
				if (alive.expired()) return;
				if (!ok) {
					if (!detail.empty()) {
						status_ = detail;
						status_is_error_ = true;
					}
					return;
				}
				if (connection.label.empty()) connection.label = jellyfin::server_label(connection.base_url);
				providers::store().add(connection);
				const bool saved = providers::save_store();
				status_ = saved ? detail + "  Added to Prism."
								: detail + "  The connection could not be saved.";
				status_is_error_ = !saved;
				rebuild();
			}));
}

void ConnectedServicesScreen::ask_user(std::shared_ptr<Draft> draft) {
	const std::string name = providers::kind_name(draft->service);
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, name + " user name",
			"The account on " + draft->url + " to sign in as", draft->user, false,
			[this, draft, name](bool accepted, const std::string &text) {
				if (!accepted) return;
				if (text.empty()) {
					status_ = "Enter the " + name + " user name";
					status_is_error_ = true;
					return;
				}
				draft->user = text;
				ask_password(draft, std::string());
			}));
}

void ConnectedServicesScreen::ask_password(std::shared_ptr<Draft> draft, const std::string &reason) {
	const std::string name = providers::kind_name(draft->service);
	const std::string prompt = reason.empty() ? "Password for " + draft->user
							 : reason + "  Press Done to try again.";
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, name + " password", prompt,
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
	connection.kind = draft->service;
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
                                        again->service = connection.kind;
					again->url = connection.base_url;
					again->user = connection.username;
					ask_password(again, error);
					return;
				}
				save_auth(connection, auth);
			});
}

void ConnectedServicesScreen::activate() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind == Kind::ADD) {
		begin_add(row->service);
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
	if (row->kind == Kind::YOUTUBE) {
		const profile_controls::Settings &rules = profile_controls::current();
		if (!rules.youtube_enabled) {
			status_ = "YouTube is off for this profile. Press Left or Right to turn it on.";
			status_is_error_ = true;
			return;
		}
		if (!access_policy::rating_allowed(rules, "")) {
			status_ = "YouTube is blocked for this profile because its videos have no age rating.";
			status_is_error_ = true;
			return;
		}
		open_youtube();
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

void ConnectedServicesScreen::open_youtube() {
	nav_.push(std::make_unique<YouTubeAccountScreen>(fonts_, nav_));
}

void ConnectedServicesScreen::toggle_enabled() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind == Kind::STREMIO) {
#if defined(STREMIO_PS4)
		status_ = stremio().logged_in() ? "Stremio is signed in. " + std::string(ui::prompt_name(ui::Prompt::Options)) + " signs it out."
									 : "Stremio is not connected. " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " opens sign-in.";
#else
		status_ = stremio().logged_in() ? std::string("Stremio is signed in. ") +
						ui::prompt_name(ui::Prompt::Options) + " signs it out."
									 : std::string("Stremio is not connected. ") +
						ui::prompt_name(ui::Prompt::Accept) + " opens sign-in.";
#endif
		status_is_error_ = false;
		return;
	}
	if (row->kind == Kind::YOUTUBE) {
		profile_controls::Settings rules = profile_controls::current();
		rules.youtube_enabled = !rules.youtube_enabled;
		const bool saved = profile_controls::save(rules);
		status_ = saved ? std::string("YouTube ") + (rules.youtube_enabled ? "turned on" : "turned off") +
								" for this profile."
						: "Could not save this profile's YouTube setting";
		status_is_error_ = !saved;
		rebuild();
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

void ConnectedServicesScreen::rename_selected() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind != Kind::SERVER) {
		status_ = "Only a saved server can be renamed.";
		status_is_error_ = false;
		return;
	}
	providers::Connection *connection = providers::store().find(row->id);
	if (!connection) return;
	const std::string id = row->id;
	const std::string current = connection->label;
	std::weak_ptr<int> alive = alive_;
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Rename service",
			"A short name for this server, e.g. jelly1 or Family Plex", current, false,
			[this, alive, id](bool accepted, const std::string &text) {
				if (!accepted || alive.expired()) return;
				if (!providers::store().rename(id, text)) {
					status_ = "Enter a name, or cancel to keep the current one.";
					status_is_error_ = true;
					return;
				}
				const bool saved = providers::save_store();
				status_ = saved ? "Renamed to " + providers::store().find(id)->label
								: "Renamed, but the connection list could not be saved";
				status_is_error_ = !saved;
				rebuild();
			}));
}

void ConnectedServicesScreen::remove_selected() {
	const Row *row = selected_row();
	if (!row) return;
	if (row->kind != Kind::SERVER) {
		status_ = row->kind == Kind::STREMIO ? "Sign out of Stremio with " + std::string(ui::prompt_name(ui::Prompt::Options)) + "; its account is not removed here."
											 : "There is nothing to remove on this row.";
		status_is_error_ = false;
		return;
	}
	if (remove_armed_ <= 0) {
		remove_armed_ = REMOVE_CONFIRM_SECONDS;
		status_ = "Press " + std::string(ui::prompt_name(ui::Prompt::Triangle)) + " again to remove " + row->label;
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
#if !defined(STREMIO_PS4)
	// A click on a hint chip becomes the key it stands for.
	if (queued_) {
		pressed |= queued_;
		queued_ = 0;
	}
#endif
	if (remove_armed_ > 0) remove_armed_ -= (float)dt;
	if (sign_out_armed_ > 0) sign_out_armed_ -= (float)dt;
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
	if (pressed & platform::BUTTON_DOWN) index_ = std::min((int)rows_.size() - 1, index_ + 1);
	keep_visible();
	if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT)) toggle_enabled();
	if (pressed & platform::BUTTON_ACCEPT) activate();
	if (pressed & platform::BUTTON_SQUARE) toggle_rail();
	if (pressed & platform::BUTTON_R1) rename_selected();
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
	if (row->kind == Kind::ADD) {
		status_ = "Add a server first; " + std::string(ui::prompt_name(ui::Prompt::Options)) + " then checks its session.";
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
	jellyfin::test_connection(probe, [this, alive](bool ok, const std::string &detail) {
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
#if defined(STREMIO_PS4)
		status_ = "Stremio is not connected. " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " opens sign-in.";
#else
		status_ = "Stremio is not connected. " + ui::prompt_name(ui::Prompt::Accept) + " opens sign-in.";
#endif
		status_is_error_ = false;
		return;
	}
	if (sign_out_armed_ <= 0) {
		sign_out_armed_ = REMOVE_CONFIRM_SECONDS;
		status_ = "Press OPTIONS again to sign out of Stremio. Saved Prism titles and servers stay.";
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
	r.vertical_fade(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100, 0.0f, 0.45f);
	r.text(fonts_.page_header, "Connected services", margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.small, "Stremio, YouTube, Jellyfin, Emby and Plex, side by side. Each is independent; any one of them is enough to use Prism.",
			margin_x(), S(150), theme::BASE_CONTENT_MUTED);

	const int cap = visible_capacity();
	const int first = std::clamp(scroll_, 0, std::max(0, (int)rows_.size() - 1));
	const int last = std::min((int)rows_.size(), first + cap);
	for (int i = first; i < last; i++) {
		const Row &row = rows_[i];
		const float y = items_top() + (i - first) * (item_h() + item_gap());
		const bool focused = i == index_;
		const float R = theme::radius_field();
		if (focused) ui::begin_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f, 1.01f);
		const bool add = row.kind == Kind::ADD;
		const bool stremio_row = row.kind == Kind::STREMIO;
		r.rounded_rect(margin_x(), y, item_w(), item_h(), R,
				add ? mix(theme::BASE_200, theme::PRIMARY, 0.16f) : theme::BASE_200);
		r.text(fonts_.card_title, row.label, margin_x() + S(26), y + S(38), theme::BASE_CONTENT);
		const bool blocked = stremio_row && !access_policy::stremio_allowed(profile_controls::current());
		r.text(fonts_.small, fonts_.small.ellipsize(row.detail, item_w() - S(52)), margin_x() + S(26), y + S(68),
				blocked || !row.enabled ? theme::WARNING : theme::BASE_CONTENT_MUTED);
		if (!add) ui::status(r, margin_x() + item_w() - S(30), y + item_h() / 2,
				row.enabled ? theme::ACCENT : theme::BASE_300);
		if (focused) ui::end_focus(r, margin_x(), y, item_w(), item_h(), R, 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(MOUSE_ROW + i, margin_x(), y, item_w(), item_h());
#endif
	}
	if (first > 0) {
		r.text(fonts_.small, "\xE2\x96\xB2  more above", margin_x() + item_w() - S(150), items_top() - S(30),
					theme::BASE_CONTENT_MUTED);
	}
	if (last < (int)rows_.size()) {
		r.text(fonts_.small, "\xE2\x96\xBC  more below", margin_x() + item_w() - S(150),
					items_top() + (last - first) * (item_h() + item_gap()) + S(6), theme::BASE_CONTENT_MUTED);
	}

	const float hint_baseline = theme::canvas_h() - S(46);
	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, 1400), margin_x(), hint_baseline - S(64),
				status_is_error_ ? theme::ERROR : theme::PRIMARY);
	}
	r.text(fonts_.small, "Server tokens are stored in the app's private data folder (not encrypted). Stremio keeps its own session.",
			margin_x(), hint_baseline - S(30), theme::BASE_CONTENT_MUTED);

	const Row *focused = selected_row();
	std::vector<ui::Hint> hints;
	if (focused && focused->kind == Kind::ADD) {
		hints = { { "\xC3\x97", "Find server" }, { "\xE2\x97\x8B", "Back" } };
	} else if (focused && focused->kind == Kind::STREMIO) {
		hints = { { "\xC3\x97", "Open" }, { "OPTIONS", "Sign out" }, { "\xE2\x97\x8B", "Back" } };
	} else if (focused && focused->kind == Kind::YOUTUBE) {
		hints = { { "\xC3\x97", "Open" }, { "\xE2\x86\xBA \xE2\x86\xBB", "On / Off" },
			{ "\xE2\x97\x8B", "Back" } };
	} else if (focused) {
		hints = { { "\xC3\x97", "Open" }, { "\xE2\x96\xA1", "Rail" }, { "R1", "Rename" },
			{ "OPTIONS", "Test" }, { "\xE2\x96\xB3", "Remove" }, { "\xE2\x97\x8B", "Back" } };
	} else {
		hints = { { "\xE2\x97\x8B", "Back" } };
	}
#if defined(STREMIO_PS4)
	ui::hints(r, fonts_.small, hints, margin_x(), hint_baseline);
#else
	ui::pc_hints(r, fonts_.small, hints, margin_x(), hint_baseline, ui::MOUSE_HINTS, hint_hover_);
#endif
}

#if !defined(STREMIO_PS4)
void ConnectedServicesScreen::mouse_hover(int target) {
	hint_hover_ = target >= ui::MOUSE_HINTS ? target - ui::MOUSE_HINTS : -1;
	if (target >= MOUSE_ROW && target < MOUSE_ROW + 256) {
		const int row = target - MOUSE_ROW;
		if (row >= 0 && row < (int)rows_.size()) {
			index_ = row;
			keep_visible();
		}
	}
}

bool ConnectedServicesScreen::mouse_click(int target) {
	if (target >= MOUSE_ROW && target < MOUSE_ROW + 256) {
		const int row = target - MOUSE_ROW;
		if (row < 0 || row >= (int)rows_.size()) return false;
		index_ = row;
		return true; // the Accept path opens it
	}
	const uint32_t button = ui::pc_hint_button_at(target - ui::MOUSE_HINTS);
	if (!button) return false;
	queued_ = button;
	return false;
}

void ConnectedServicesScreen::mouse_wheel(float delta) {
	if (delta == 0 || rows_.empty()) return;
	index_ = std::clamp(index_ + (delta > 0 ? -1 : 1), 0, (int)rows_.size() - 1);
	keep_visible();
}
#endif
