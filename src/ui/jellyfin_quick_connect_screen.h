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
