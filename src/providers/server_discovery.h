// Local-network discovery for Jellyfin and Emby. Both answer the documented
// UDP probe on port 7359 with a JSON object carrying Address, Id and Name, so
// adding a server does not require typing an IP address on a controller.
#pragma once

#include "connection_store.h"

#include <string>
#include <vector>

namespace providers {

struct DiscoveredServer {
        std::string name, address, id;
};

// Pure parser for one discovery datagram. `address` is normalized when it is a
// usable HTTP(S) URL; malformed replies are ignored rather than shown.
bool parse_discovery_response(const std::string &body, DiscoveredServer &out);

// Non-blocking discovery, stepped from the UI's update loop. Sockets stay open
// for a few seconds; start() sends one probe per supported service.
class ServerDiscovery {
public:
        ServerDiscovery() = default;
        ~ServerDiscovery();
        ServerDiscovery(const ServerDiscovery &) = delete;
        ServerDiscovery &operator=(const ServerDiscovery &) = delete;

        void start(Kind kind);
        void poll();
        void stop();

        bool running() const { return fd_ >= 0; }
        double elapsed() const;
        const std::vector<DiscoveredServer> &servers() const { return servers_; }
        Kind kind() const { return kind_; }

private:
        int fd_ = -1;
        Kind kind_ = Kind::JELLYFIN;
        double started_ = 0;
        double last_send_ = 0;
        std::vector<DiscoveredServer> servers_;
};

} // namespace providers
