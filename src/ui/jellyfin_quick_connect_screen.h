// Jellyfin Quick Connect: a short code replaces typing a password with a
// controller. The server's own dashboard approves the request; Prism then
// exchanges the secret for a normal session token.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "screen.h"

#include <functional>
#include <memory>
#include <string>

class JellyfinQuickConnectScreen final : public Screen {
public:
        // `use_password` is true when the user chose the password fallback (or
        // the server does not support Quick Connect).
        using Done = std::function<void(bool ok, const jellyfin::Auth &auth, const std::string &error,
                        bool use_password)>;

        JellyfinQuickConnectScreen(Fonts &fonts, Navigator &nav, providers::Connection connection, Done done);
        void update(double dt, uint32_t pressed) override;
        void draw(Renderer &r) override;

private:
        enum class Phase { STARTING, CODE, CONNECTING, ERROR };

        void start();
        void poll();
        void authenticate();
        void fallback();
        void fail(const std::string &message);
#if !defined(PRISM_CONSOLE)
        // The PC pointer: the hint chips below the page are clickable, so the
        // same actions need no key at all.
        void mouse_hover(int target) override;
        bool mouse_click(int target) override;
        int hint_hover_ = -1;
        // What each drawn chip does, in drawing order; a click queues the key,
        // so update() runs the console logic unchanged.
        std::vector<uint32_t> hint_keys_;
        uint32_t queued_ = 0;
#endif

        Fonts &fonts_;
        Navigator &nav_;
        Done done_;
        providers::Connection connection_;
        std::shared_ptr<int> alive_ = std::make_shared<int>(0);

        Phase phase_ = Phase::STARTING;
        jellyfin::QuickConnect state_;
        std::string status_;
        bool status_error_ = false;
        bool polling_ = false;
        double poll_timer_ = 0;
};
