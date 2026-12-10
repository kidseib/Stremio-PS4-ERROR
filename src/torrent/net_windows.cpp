// Windows network layer for the torrent engine: Winsock 2, beside net.cpp
// (PS4 and POSIX desktop). Same interface, same non-blocking poll loop.
//
// The engine keeps a socket in an int, as it does on the other platforms.
// Winsock SOCKET values are handle-sized, but Windows uses 32-bit handles on
// 64-bit systems, so the round trip through unsigned int is lossless here.
// Errors are Winsock codes (WSAEWOULDBLOCK and so on); the engine only logs
// last_error(), and would_block() maps the codes back to the POSIX meaning.
#include "net.h"

#include <cstdio>
#include <cstring>
#include <mutex>

namespace torrent {
namespace net {

namespace {

bool winsock_ready() {
	static std::once_flag once;
	static bool ready = false;
	std::call_once(once, [] {
		WSADATA data;
		ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
	});
	return ready;
}

SOCKET handle(int fd) {
	// Windows exposes 32-bit handles to 64-bit code as sign-extended values,
	// so the int round trip must sign-extend too.
	return (SOCKET)(intptr_t)fd;
}

int token(SOCKET s) {
	return (int)(intptr_t)s;
}

sockaddr_in to_sockaddr(const Endpoint &e) {
	sockaddr_in a;
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(e.port);
	a.sin_addr.s_addr = e.ip;
	return a;
}

bool make_nonblocking(SOCKET s) {
	u_long mode = 1;
	return ioctlsocket(s, FIONBIO, &mode) == 0;
}

int prepare(SOCKET s) {
	if (s == INVALID_SOCKET) return -1;
	if (!make_nonblocking(s)) {
		closesocket(s);
		return -1;
	}
	return token(s);
}

} // namespace

std::string Endpoint::str() const {
	const uint8_t *b = (const uint8_t *)&ip;
	char s[32];
	snprintf(s, sizeof(s), "%u.%u.%u.%u:%u", b[0], b[1], b[2], b[3], port);
	return s;
}

bool Endpoint::routable() const {
	const uint8_t first = ((const uint8_t *)&ip)[0];
	return ip != 0 && port != 0 && first < 224 && ip != 0xFFFFFFFFu;
}

Endpoint compact(const char *p) {
	Endpoint e;
	memcpy(&e.ip, p, 4);
	e.port = (uint16_t)((uint8_t)p[4] << 8 | (uint8_t)p[5]);
	return e;
}

int last_error() {
	return (int)WSAGetLastError();
}

bool would_block() {
	const int e = last_error();
	return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY;
}

int tcp_socket() {
	if (!winsock_ready()) return -1;
	const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	const int fd = prepare(s);
	if (fd < 0) return -1;
	const int one = 1;
	setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
	const int rcvbuf = 256 * 1024;
	setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char *)&rcvbuf, sizeof(rcvbuf));
	return fd;
}

int udp_socket(uint16_t bind_port) {
	if (!winsock_ready()) return -1;
	const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	const int fd = prepare(s);
	if (fd < 0) return -1;
	if (bind_port) {
		const sockaddr_in a = to_sockaddr(Endpoint{ 0, bind_port });
		if (bind(s, (const sockaddr *)&a, sizeof(a)) != 0) {
			const sockaddr_in any = to_sockaddr(Endpoint{ 0, 0 }); // port taken: any port will do
			bind(s, (const sockaddr *)&any, sizeof(any));
		}
	}
	return fd;
}

bool enable_broadcast(int fd) {
	const char one = 1;
	return setsockopt((SOCKET)fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one)) == 0;
}

bool connect_start(int fd, const Endpoint &to) {
	if (!winsock_ready() || fd < 0) return false;
	const sockaddr_in a = to_sockaddr(to);
	if (connect(handle(fd), (const sockaddr *)&a, sizeof(a)) == 0) return true;
	const int e = WSAGetLastError();
	return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY;
}

bool connect_ok(int fd) {
	int err = 0;
	int len = sizeof(err);
	return getsockopt(handle(fd), SOL_SOCKET, SO_ERROR, (char *)&err, &len) == 0 && err == 0;
}

long send_some(int fd, const void *data, size_t len) {
	if (len > 0x7FFFFFFFu) return -1;
	return (long)send(handle(fd), (const char *)data, (int)len, 0);
}

long recv_some(int fd, void *data, size_t len) {
	if (len > 0x7FFFFFFFu) return -1;
	return (long)recv(handle(fd), (char *)data, (int)len, 0);
}

long send_to(int fd, const void *data, size_t len, const Endpoint &to) {
	if (len > 0x7FFFFFFFu) return -1;
	const sockaddr_in a = to_sockaddr(to);
	return (long)sendto(handle(fd), (const char *)data, (int)len, 0, (const sockaddr *)&a, sizeof(a));
}

long recv_from(int fd, void *data, size_t len, Endpoint &from) {
	if (len > 0x7FFFFFFFu) return -1;
	sockaddr_in a;
	int al = sizeof(a);
	const long n = (long)recvfrom(handle(fd), (char *)data, (int)len, 0, (sockaddr *)&a, &al);
	if (n >= 0) {
		from.ip = a.sin_addr.s_addr;
		from.port = ntohs(a.sin_port);
	}
	return n;
}

void close_socket(int fd) {
	if (fd >= 0) closesocket(handle(fd));
}

bool resolve(const std::string &host, uint32_t &ip) {
	if (!winsock_ready()) return false;
	unsigned a, b, c, d;
	char extra;
	if (sscanf(host.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 && a < 256 && b < 256 && c < 256 && d < 256) {
		const uint8_t bytes[4] = { (uint8_t)a, (uint8_t)b, (uint8_t)c, (uint8_t)d };
		memcpy(&ip, bytes, 4);
		return true;
	}
	addrinfo hints, *res = nullptr;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
	ip = ((const sockaddr_in *)res->ai_addr)->sin_addr.s_addr;
	freeaddrinfo(res);
	return true;
}

} // namespace net
} // namespace torrent
