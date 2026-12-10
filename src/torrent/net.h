// Sockets for the torrent engine: BSD sockets from libkernel on PS4, POSIX on
// Linux, Winsock on Windows (net_windows.cpp). What the console needs
// (measured by the hardware probe):
//   - fcntl(O_NONBLOCK) does nothing (the static libc's fcntl is a Linux
//     wrapper); setsockopt(SO_NBIO) is the way to get non-blocking sockets.
//   - getaddrinfo fails; DNS goes through sceNetResolver.
//   - errno lives behind libkernel's __error().
//   - 256 descriptors per process.
// Windows keeps the socket in an int like the rest of the engine; see
// net_windows.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600 // WSAPoll (Windows Vista and later)
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <poll.h>
#endif

namespace torrent {
namespace net {

// The poll descriptor on this platform: struct pollfd on POSIX, WSAPOLLFD on
// Windows. The flag names (POLLIN, POLLOUT, POLLERR, POLLHUP) are the same.
#if defined(_WIN32)
using PollFd = WSAPOLLFD;
#else
using PollFd = pollfd;
#endif

// poll() and WSAPoll, with the same result: 0 on timeout, -1 on error, the
// ready count otherwise. A zero count sleeps for the timeout, so the engine's
// loop keeps its pace when there is nothing to wait on.
inline int poll_sockets(PollFd *fds, size_t count, int timeout_ms) {
#if defined(_WIN32)
	if (count == 0) {
		Sleep((DWORD)timeout_ms);
		return 0;
	}
	return WSAPoll(fds, (ULONG)count, timeout_ms);
#else
	return poll(fds, (nfds_t)count, timeout_ms);
#endif
}

// One descriptor for poll_sockets(). The engine keeps a socket in an int on
// every platform; Windows stores it in a SOCKET field, so the conversion lives
// here instead of at every call site.
inline PollFd poll_fd(int fd, short events) {
	PollFd p;
	p.fd = (decltype(p.fd))fd; // int on POSIX, SOCKET on Windows
	p.events = events;
	p.revents = 0;
	return p;
}

struct Endpoint {
	uint32_t ip = 0;   // network byte order
	uint16_t port = 0; // host byte order
	bool operator<(const Endpoint &o) const { return ip != o.ip ? ip < o.ip : port < o.port; }
	bool operator==(const Endpoint &o) const { return ip == o.ip && port == o.port; }
	std::string str() const;
	bool routable() const; // not 0.0.0.0, multicast or broadcast; port != 0
};

// From 6 bytes: 4 address + 2 port, both big-endian (compact peer format).
Endpoint compact(const char *p);

// Non-blocking TCP / UDP sockets, -1 on failure.
int tcp_socket();
int udp_socket(uint16_t bind_port); // 0 = any port
// Allows send_to() to reach 255.255.255.255. Call once after udp_socket().
bool enable_broadcast(int fd);

// Starts a TCP connect. True if it is under way (or done).
bool connect_start(int fd, const Endpoint &to);
// After poll() reported the socket writable: did the connect succeed?
bool connect_ok(int fd);

// Return the byte count, 0 when the peer closed (recv), or -1. would_block()
// tells a full/empty buffer apart from an error.
long send_some(int fd, const void *data, size_t len);
long recv_some(int fd, void *data, size_t len);
long send_to(int fd, const void *data, size_t len, const Endpoint &to);
long recv_from(int fd, void *data, size_t len, Endpoint &from);
bool would_block();
int last_error();
void close_socket(int fd);

// Blocking DNS lookup (A record). Dotted quads are parsed directly.
bool resolve(const std::string &host, uint32_t &ip);

} // namespace net
} // namespace torrent
