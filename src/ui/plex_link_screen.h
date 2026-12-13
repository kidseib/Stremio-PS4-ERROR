// Plex account linking: approve a short code on plex.tv/link, let Plex list
// the servers on the account, then connect to the chosen one. A server token
// remains available for accounts or servers that cannot use the PIN flow.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/plex.h"
#include "screen.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class PlexLinkScreen final : public Screen {
public:
        using Done = std::function<void(bool ok, providers::Connection connection, const std::string &detail)>;

        PlexLinkScreen(Fonts &fonts, Navigator &nav, Done done);
        void update(double dt, uint32_t pressed) override;
        void draw(Renderer &r) override;

private:
        enum class Phase { CHOICE, CODE, SERVERS, CONNECTING, ERROR };

        void start_account();
        void poll();
        void load_servers();
        void connect_server(int index);
        void start_token_address();
        void start_token_entry();
        void connect_token(const std::string &url, const std::string &token);
        void fail(const std::string &message);
        void draw_button(Renderer &r, int index, const char *title, const char *subtitle, float &y);
        // The plex.tv/link address with this code, encoded for the on-screen QR.
        void build_qr();
        std::string qr_text_;
        std::vector<uint8_t> qr_modules_;
        int qr_size_ = 0;
#if !defined(PRISM_CONSOLE)
        // The PC pointer: the hint chips below the page are clickable, so the
        // same actions need no key at all.
        void mouse_hover(int target) override;
        bool mouse_click(int target) override;
        void mouse_right_click(int target, float x, float y) override;
        // The address line and the code take a click: it opens plex.tv/link
        // with the code filled in, and puts the code on the clipboard.
        static const int MOUSE_URL = 12100;
        static const int MOUSE_CODE = 12101;
        // The two sign-in rows and the server rows are written here because the
        // console has no pointer: on the PC a click must do what Cross does.
        static const int MOUSE_BUTTON_BASE = 12110; // + the row (0 or 1)
        static const int MOUSE_SERVER_BASE = 12120; // + the server row
        int hint_hover_ = -1;
        int card_hover_ = -1;
        // What each drawn chip does, in drawing order; a click queues the key,
        // so update() runs the console logic unchanged.
        std::vector<uint32_t> hint_keys_;
        uint32_t queued_ = 0;
#endif

        Fonts &fonts_;
        Navigator &nav_;
        Done done_;
        const std::string device_id_;
        std::shared_ptr<int> alive_ = std::make_shared<int>(0);

        Phase phase_ = Phase::CHOICE;
        int choice_ = 0;
        int selected_ = 0;
        int pin_id_ = 0;
        std::string code_;
        std::string account_token_;
        std::string token_url_;
        std::string status_;
        bool status_error_ = false;
        bool polling_ = false;
        double poll_timer_ = 0;
        std::vector<plex::AccountServer> servers_;
};
