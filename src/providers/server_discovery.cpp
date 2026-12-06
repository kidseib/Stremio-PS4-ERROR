#include "server_discovery.h"

#include "../core/json.h"
#include "../platform/platform.h"
#include "../torrent/net.h"
#include "jellyfin.h"

#include <cstdint>
#include <cstring>

namespace providers {
namespace {

const uint16_t DISCOVERY_PORT = 7359;
const char *JELLYFIN_PROBE = "who is JellyfinServer?";
const char *EMBY_PROBE = "who is EmbyServer?";

} // namespace

bool parse_discovery_response(const std::string &body, DiscoveredServer &out) {
        Json j = Json::parse(body);
        if (j.is_null() || !j.is_object()) return false;
        std::string address = j["Address"].as_string();
        if (address.empty()) return false;
        std::string normalized, error;
        if (!normalize_base_url(address, normalized, error)) {
                // Some servers publish a bare host:port. Try HTTP before dropping it.
                if (address.find("://") == std::string::npos && normalize_base_url("http://" + address, normalized, error)) {
                        // accepted
                } else {
                        return false;
                }
        }
        out.address = normalized;
        out.id = j["Id"].as_string();
        out.name = j["Name"].as_string();
        if (out.name.empty()) out.name = jellyfin::server_label(normalized);
        return true;
}

ServerDiscovery::~ServerDiscovery() { stop(); }

void ServerDiscovery::start(Kind kind) {
        stop();
        kind_ = kind;
        servers_.clear();
        started_ = platform::now();
        last_send_ = started_;
        fd_ = torrent::net::udp_socket(0);
        if (fd_ < 0) return;
        if (!torrent::net::enable_broadcast(fd_)) {
                stop();
                return;
        }
        const char *probe = kind == Kind::EMBY ? EMBY_PROBE : JELLYFIN_PROBE;
        const torrent::net::Endpoint broadcast{ 0xFFFFFFFFu, DISCOVERY_PORT };
        torrent::net::send_to(fd_, probe, std::strlen(probe), broadcast);
}

void ServerDiscovery::poll() {
        if (fd_ < 0) return;
        // UDP can drop a probe; repeat it once a second while the screen waits.
        const double now = platform::now();
        if (now - last_send_ >= 1.0) {
                last_send_ = now;
                const char *probe = kind_ == Kind::EMBY ? EMBY_PROBE : JELLYFIN_PROBE;
                const torrent::net::Endpoint broadcast{ 0xFFFFFFFFu, DISCOVERY_PORT };
                torrent::net::send_to(fd_, probe, std::strlen(probe), broadcast);
        }
        for (;;) {
                char buffer[4096];
                torrent::net::Endpoint from;
                const long n = torrent::net::recv_from(fd_, buffer, sizeof(buffer) - 1, from);
                if (n <= 0) {
                        if (n < 0 && torrent::net::would_block()) return;
                        if (n == 0) continue;
                        stop();
                        return;
                }
                buffer[n] = '\0';
                DiscoveredServer server;
                if (!parse_discovery_response(buffer, server)) continue;
                bool duplicate = false;
                for (const DiscoveredServer &known : servers_) {
                        if (known.address == server.address) {
                                duplicate = true;
                                break;
                        }
                }
                if (!duplicate) servers_.push_back(std::move(server));
        }
}

void ServerDiscovery::stop() {
        if (fd_ >= 0) torrent::net::close_socket(fd_);
        fd_ = -1;
}

double ServerDiscovery::elapsed() const {
        return started_ > 0 ? platform::now() - started_ : 0.0;
}

} // namespace providers
