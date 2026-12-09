// Test-only HTTP/1.1 client for the Windows HTTP policy on a Linux host. It
// is deliberately small: local URLs, Content-Length bodies, no TLS. The real
// Windows transport is http_windows.cpp (WinHTTP).
#include "http_win_socket.h"

#include "../src/net/http_range.h"

#include <netdb.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using http::win::Exchange;
using http::win::Failure;
using http::win::Target;

struct Url {
	std::string host;
	std::string port;
	std::string path;
	std::string authority;
};

bool parse_url(const std::string &url, Url &out) {
	const std::string prefix = "http://";
	if (url.compare(0, prefix.size(), prefix) != 0) return false;
	const std::string rest = url.substr(prefix.size());
	const size_t slash = rest.find('/');
	if (slash == std::string::npos) return false;
	out.authority = rest.substr(0, slash);
	out.path = rest.substr(slash);
	const size_t colon = out.authority.rfind(':');
	if (colon == std::string::npos) {
		out.host = out.authority;
		out.port = "80";
	} else {
		out.host = out.authority.substr(0, colon);
		out.port = out.authority.substr(colon + 1);
	}
	return !out.host.empty() && !out.path.empty();
}

bool send_all(int fd, const std::string &data) {
	size_t sent = 0;
	while (sent < data.size()) {
		const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
		if (n <= 0) return false;
		sent += (size_t)n;
	}
	return true;
}

// > 0 bytes, 0 closed, -1 error; `timed_out` separates a timeout.
ssize_t read_some(int fd, char *buffer, size_t size, bool &timed_out) {
	timed_out = false;
	for (;;) {
		const ssize_t n = ::recv(fd, buffer, size, 0);
		if (n >= 0) return n;
		if (errno == EINTR) continue;
		timed_out = errno == EAGAIN || errno == EWOULDBLOCK;
		return -1;
	}
}

class SocketTransport : public http::win::Transport {
public:
	Exchange send(const Target &target, http::win::Sink &sink, const std::atomic<bool> *cancel) override {
		Exchange exchange;
		Url url;
		if (!parse_url(target.url, url)) {
			exchange.failure = Failure::invalid_url;
			return exchange;
		}
		addrinfo hints;
		std::memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_UNSPEC;
		hints.ai_socktype = SOCK_STREAM;
		addrinfo *addresses = nullptr;
		if (getaddrinfo(url.host.c_str(), url.port.c_str(), &hints, &addresses) != 0) {
			exchange.failure = Failure::dns;
			return exchange;
		}
		int fd = -1;
		for (addrinfo *a = addresses; a; a = a->ai_next) {
			fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
			if (fd < 0) continue;
			if (::connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
			::close(fd);
			fd = -1;
		}
		freeaddrinfo(addresses);
		if (fd < 0) {
			exchange.failure = Failure::offline;
			return exchange;
		}
		timeval timeout;
		timeout.tv_sec = std::max(1, target.timeout_seconds);
		timeout.tv_usec = 0;
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

		const std::string method = target.method.empty() ? "GET" : target.method;
		std::string request = method + " " + url.path + " HTTP/1.1\r\n";
		request += "Host: " + url.authority + "\r\n";
		request += "Connection: close\r\n";
		request += "User-Agent: StremioPS4/" APP_VERSION "\r\n";
		bool accept = false;
		for (const std::string &header : target.headers) {
			if (header.find_first_of("\r\n") != std::string::npos) continue;
			const size_t colon = header.find(':');
			if (colon == std::string::npos) continue;
			std::string field = header.substr(0, colon);
			while (!field.empty() && field.back() == ' ') field.pop_back();
			if (field.size() == 6 && strcasecmp(field.c_str(), "accept") == 0) accept = true;
			request += header + "\r\n";
		}
		if (!accept) request += "Accept: */*\r\n";
		if (method != "GET") request += "Content-Length: " + std::to_string(target.body.size()) + "\r\n";
		request += "\r\n";
		if (method != "GET") request += target.body;
		if (!send_all(fd, request)) {
			::close(fd);
			exchange.failure = Failure::connection;
			return exchange;
		}

		std::string buffer;
		char chunk[4096];
		size_t body_start = 0;
		for (;;) {
			if (cancel && *cancel) {
				::close(fd);
				exchange.failure = Failure::cancelled;
				return exchange;
			}
			bool timed_out = false;
			const ssize_t n = read_some(fd, chunk, sizeof(chunk), timed_out);
			if (n < 0) {
				::close(fd);
				exchange.failure = timed_out ? Failure::timeout : Failure::connection;
				return exchange;
			}
			if (n == 0) {
				::close(fd);
				exchange.failure = Failure::connection;
				exchange.detail = "The server closed the connection before the response headers.";
				return exchange;
			}
			buffer.append(chunk, (size_t)n);
			const size_t end = buffer.find("\r\n\r\n");
			if (end != std::string::npos) {
				exchange.headers = buffer.substr(0, end + 2);
				body_start = end + 4;
				break;
			}
			if (buffer.size() > http::win::MAX_HEADERS) {
				::close(fd);
				exchange.headers_too_large = true;
				return exchange;
			}
		}
		const size_t space = exchange.headers.find(' ');
		if (space == std::string::npos) {
			::close(fd);
			exchange.failure = Failure::other;
			exchange.detail = "Invalid HTTP status line.";
			return exchange;
		}
		exchange.status = std::atoi(exchange.headers.c_str() + space + 1);
		if (!sink.begin(exchange.status, exchange.headers)) {
			::close(fd);
			return exchange;
		}

		const std::string length_text(http::response_header(exchange.headers, "content-length"));
		long long length = -1;
		if (!length_text.empty()) {
			char *end = nullptr;
			length = std::strtoll(length_text.c_str(), &end, 10);
			if (!end || *end != '\0' || length < 0) length = -1;
		}
		size_t received = buffer.size() - body_start;
		size_t write_now = received;
		if (length >= 0) write_now = std::min(write_now, (size_t)length);
		if (write_now > 0 && !sink.write(buffer.data() + body_start, write_now)) {
			::close(fd);
			return exchange;
		}
		if (length >= 0 && received >= (size_t)length) {
			::close(fd);
			return exchange;
		}
		while (length < 0 || received < (size_t)length) {
			if (cancel && *cancel) {
				::close(fd);
				exchange.failure = Failure::cancelled;
				return exchange;
			}
			bool timed_out = false;
			const ssize_t n = read_some(fd, chunk, sizeof(chunk), timed_out);
			if (n < 0) {
				::close(fd);
				exchange.failure = timed_out ? Failure::timeout : Failure::connection;
				return exchange;
			}
			if (n == 0) {
				::close(fd);
				if (length >= 0 && received < (size_t)length) {
					exchange.failure = Failure::connection;
					exchange.detail = "The connection closed before the response was complete.";
				}
				return exchange;
			}
			size_t take = (size_t)n;
			if (length >= 0) take = std::min(take, (size_t)length - received);
			received += take;
			if (take > 0 && !sink.write(chunk, take)) {
				::close(fd);
				return exchange;
			}
		}
		::close(fd);
		return exchange;
	}
};

} // namespace

std::unique_ptr<http::win::Transport> prism_test_socket_transport() {
	return std::unique_ptr<http::win::Transport>(new SocketTransport());
}
