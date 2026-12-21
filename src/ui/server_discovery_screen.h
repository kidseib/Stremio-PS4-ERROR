// "Find a server" for Jellyfin and Emby: lists servers that answer the local
// UDP discovery probe, with a manual-address row for networks where broadcast
// is blocked. One press selects a server; no IP address typing is required.
#pragma once

#include "../providers/connection_store.h"
#include "../providers/server_discovery.h"
#include "screen.h"

#include <functional>
#include <string>

class ServerDiscoveryScreen final : public Screen {
public:
        // `picked` is false when the user chose manual entry; `url` and `name`
        // are empty then.
        using Done = std::function<void(bool picked, const std::string &url, const std::string &name)>;

        ServerDiscoveryScreen(Fonts &fonts, Navigator &nav, providers::Kind kind, Done done);
        void update(double dt, uint32_t pressed) override;
        void draw(Renderer &r) override;

private:
        int row_count() const;
        void finish(bool picked, const std::string &url, const std::string &name);
#if !defined(PRISM_CONSOLE)
        // The PC pointer: every row and every hint chip is a click target.
        void mouse_hover(int target) override;
        bool mouse_click(int target) override;
        int hint_hover_ = -1;
        uint32_t queued_ = 0;
        static const int MOUSE_ROW = 14000; // + row index
#endif

        Fonts &fonts_;
        Navigator &nav_;
        providers::Kind kind_;
        Done done_;
        providers::ServerDiscovery discovery_;
        int index_ = 0;
        double wait_ = 0;
};
