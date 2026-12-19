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
// searches the local network and prefers Quick Connect (a short code approved
// in Jellyfin), with manual address and password entry as fallbacks.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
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

private:
	struct Draft {
		providers::Kind service = providers::Kind::JELLYFIN;
		std::string url, user, password, label;
	};
	enum class Kind { ADD, STREMIO, YOUTUBE, SERVER };
	struct Row {
		Kind kind = Kind::SERVER;
		bool enabled = true;
		bool in_rail = true;
		providers::Kind service = providers::Kind::JELLYFIN;
		std::string id, label, detail, key;
	};
	void rebuild();
	void activate();
	void begin_add(providers::Kind service);
	void begin_manual_add(providers::Kind service);
	void connect_plex();
	void connect_jellyfin(std::shared_ptr<Draft> draft);
	void save_auth(const providers::Connection &connection, const jellyfin::Auth &auth);
	void ask_user(std::shared_ptr<Draft> draft);
	void ask_password(std::shared_ptr<Draft> draft, const std::string &reason);
	void sign_in(std::shared_ptr<Draft> draft);
	void remove_selected();
	void toggle_enabled();
	void toggle_rail();
	void rename_selected();
	void test_selected();
	void sign_out_stremio();
	void open_stremio();
	void open_youtube();
	const Row *selected_row() const;
	int visible_capacity() const;
	void keep_visible();

	Fonts &fonts_;
	Navigator &nav_;
	std::vector<Row> rows_;
	int index_ = 0;
	int scroll_ = 0;
	std::string status_;
	bool status_is_error_ = false;
	float remove_armed_ = 0, sign_out_armed_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
#if !defined(PRISM_CONSOLE)
public:
	// The PC pointer: every service row and every hint chip is a click target.
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
private:
	int hint_hover_ = -1;
	uint32_t queued_ = 0;
	static const int MOUSE_ROW = 15000; // + row index
#endif
};
