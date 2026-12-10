// Settings > Connected services: every service Prism can use, in one place.
//
// Stremio is a service row beside each independent Jellyfin server, even when
// it is the only connection, so the account is never a hidden prerequisite of
// the native pages. Its row opens the dedicated Stremio hub when signed in and
// the QR sign-in when not; Options signs out (twice, to confirm).
//
// Each saved server is one row. Cross/left/right enables or disables it,
// Square shows or hides its rail shortcut, Options tests the saved session
// against the server, Triangle removes it (twice, to confirm) — removing or
// signing out of one service never touches another. "Add Jellyfin server"
// runs the native sign-in: address, user name, password, then the server's own
// authentication.
#pragma once

#include "../providers/server_discovery.h"
#include "screen.h"
#include "tab_bar.h"

#include <memory>
#include <string>
#include <vector>

class ConnectedServicesScreen : public Screen {
public:
	ConnectedServicesScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	struct Draft {
		providers::Kind kind = providers::Kind::JELLYFIN;
		std::string url, user, password, token;
	};
	enum class Kind { ADD, ADD_EMBY, ADD_PLEX, STREMIO, YOUTUBE, SERVER, FOUND };
	struct Row {
		Kind kind = Kind::SERVER;
		bool enabled = true;
		bool in_rail = true;
		std::string id, label, detail, key;
		providers::Kind server_kind = providers::Kind::JELLYFIN; // for ADD_* and FOUND
		std::string address; // for a discovered server
	};
	void rebuild();
	void activate();
	void begin_add(providers::Kind kind, const std::string &address = std::string());
	// Plex signs in with a token from the owner's own Plex account, not with a
	// server password: address, then token, then one read-only check.
	void begin_plex();
	void ask_plex_token(std::shared_ptr<Draft> draft);
	void add_plex(std::shared_ptr<Draft> draft);
	// Local-network scan for Jellyfin and Emby servers, stepped from update().
	// It starts when this page opens, never at launch, so startup is untouched.
	void start_discovery();
	void poll_discovery();
	void ask_user(std::shared_ptr<Draft> draft);
	void ask_password(std::shared_ptr<Draft> draft, const std::string &reason);
	void sign_in(std::shared_ptr<Draft> draft);
	void remove_selected();
	void toggle_enabled();
	void toggle_rail();
	void test_selected();
	void sign_out_stremio();
	void open_stremio();
	const Row *selected_row() const;

	Fonts &fonts_;
	Navigator &nav_;
	std::vector<Row> rows_;
	int index_ = 0;
	std::string status_;
	bool status_is_error_ = false;
	float remove_armed_ = 0, sign_out_armed_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	providers::ServerDiscovery discovery_[2]; // 0: Jellyfin, 1: Emby
	bool discovery_started_ = false;
};
