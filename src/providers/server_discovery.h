// Local-network discovery for Jellyfin and Emby. Both answer the documented
// UDP probe on port 7359 with a JSON object carrying Address, Id and Name, so
// adding a server does not require typing an IP address by hand.
//
// The scan never blocks the frame: start() sends one probe, poll() is stepped
// from the UI's update loop and collects whatever arrived since the last
// frame. Nothing here waits for a socket, and the sockets close themselves
// after a few seconds so a missing server costs nothing.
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
