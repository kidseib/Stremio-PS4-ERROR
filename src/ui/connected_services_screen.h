// Settings > Connected services: the independent provider connections.
//
// Each saved server is one row. Cross/left/right enables or disables it,
// Square shows or hides its rail shortcut, Options tests the saved session
// against the server, Triangle removes it (twice, to confirm) — removing one
// connection never touches another, and nothing here changes the Stremio
// account. "Add Jellyfin server" runs the native sign-in: address, user name,
// password, then the server's own authentication.
#pragma once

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
		std::string url, user, password;
	};
	struct Row {
		bool add = false;
		bool enabled = true;
		bool in_rail = true;
		std::string id, label, detail;
	};
	void rebuild();
	void activate();
	void begin_add();
	void ask_user(std::shared_ptr<Draft> draft);
	void ask_password(std::shared_ptr<Draft> draft, const std::string &reason);
	void sign_in(std::shared_ptr<Draft> draft);
	void remove_selected();
	void toggle_enabled();
	void toggle_rail();
	void test_selected();

	Fonts &fonts_;
	Navigator &nav_;
	std::vector<Row> rows_;
	int index_ = 0;
	std::string status_;
	bool status_is_error_ = false;
	float remove_armed_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};
