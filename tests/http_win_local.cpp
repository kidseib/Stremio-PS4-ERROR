// Headless HTTP self-test for the Windows backend. It runs against a local
// Python server (tests/http_win_fixture.py), so it needs no account and no
// internet. On Windows it uses the real WinHTTP backend; on a Linux host it
// uses tests/http_win_socket.cpp to exercise the same policy.
#include "../src/net/http.h"
#include "../src/net/http_win_core.h"
#include "../src/platform/platform.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifndef _WIN32
#include "http_win_socket.h"
#endif

#define REQUIRE(expr)                                                                        \
	do {                                                                                     \
		if (!(expr)) {                                                                       \
			std::fprintf(stderr, "Failed: %s (%s:%d)\n", #expr, __FILE__, __LINE__);          \
			std::exit(1);                                                                    \
		}                                                                                    \
	} while (false)

namespace platform {
void log(const char *, ...) {}
}

namespace {

#ifndef _WIN32
std::unique_ptr<http::win::Transport> g_transport;
#endif

http::Response call(const http::Request &request) {
#ifdef _WIN32
	return http::perform(request);
#else
	return http::win::perform(*g_transport, request);
#endif
}

std::unique_ptr<http::RangeConnection> open_range(const std::string &url, const std::vector<std::string> &headers) {
#ifdef _WIN32
	return http::open_range(url, headers);
#else
	return http::win::open_range(*g_transport, url, headers);
#endif
}

std::string argument(int argc, char **argv, const char *name) {
	for (int i = 1; i + 1 < argc; i++)
		if (std::string(argv[i]) == name) return argv[i + 1];
	return std::string();
}

bool contains(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

std::string text_of(const std::vector<uint8_t> &data) {
	return std::string(data.begin(), data.end());
}

} // namespace

int main(int argc, char **argv) {
	const std::string base = argument(argc, argv, "--base");
	const std::string cross = argument(argc, argv, "--cross");
	const std::string closed = argument(argc, argv, "--closed");
	const std::string tls = argument(argc, argv, "--tls");
	const std::string public_url = argument(argc, argv, "--public");
	REQUIRE(!base.empty());
	REQUIRE(!cross.empty());
	REQUIRE(!closed.empty());
#ifdef _WIN32
	REQUIRE(http::backend_init());
#else
	g_transport = prism_test_socket_transport();
#endif

	// GET, status and body.
	http::Request request;
	request.url = base + "/ok";
	http::Response response = call(request);
	REQUIRE(response.error.empty());
	REQUIRE(response.status == 200);
	REQUIRE(response.body == "ok");

	// Custom headers and the app user agent.
	request = http::Request();
	request.url = base + "/headers";
	request.headers = { "X-Test: yes", "Authorization: Bearer abc" };
	response = call(request);
	REQUIRE(response.status == 200);
	REQUIRE(contains(response.body, "x-test: yes"));
	REQUIRE(contains(response.body, "authorization: Bearer abc"));
	REQUIRE(contains(response.body, "user-agent: StremioPS4/"));

	// POST body.
	request = http::Request();
	request.method = "POST";
	request.url = base + "/echo";
	request.body = "payload";
	request.headers = { "Content-Type: text/plain" };
	response = call(request);
	REQUIRE(response.status == 200);
	REQUIRE(response.body == "payload");

	// A same-origin redirect keeps the credentials.
	request = http::Request();
	request.url = base + "/redirect-same";
	request.headers = { "Authorization: Bearer abc", "X-Test: yes" };
	response = call(request);
	REQUIRE(response.status == 200);
	REQUIRE(contains(response.body, "authorization: Bearer abc"));
	REQUIRE(contains(response.body, "x-test: yes"));

	// A cross-origin redirect drops only the credential headers.
	request = http::Request();
	request.url = base + "/redirect-cross";
	request.headers = { "Authorization: Bearer abc", "X-Test: yes" };
	response = call(request);
	REQUIRE(response.status == 200);
	REQUIRE(!contains(response.body, "authorization:"));
	REQUIRE(contains(response.body, "x-test: yes"));

	// An HTTP error is a normal status, not a transport error.
	request = http::Request();
	request.url = base + "/missing";
	response = call(request);
	REQUIRE(response.error.empty());
	REQUIRE(response.status == 404);
	REQUIRE(response.body == "missing");

	// The response body cap is the same as the other backends.
	request = http::Request();
	request.url = base + "/large";
	request.max_body = 16;
	response = call(request);
	REQUIRE(response.error == "Response too large");
	REQUIRE(response.body.empty());

	// A cut connection is a transport error, not a short success.
	request = http::Request();
	request.url = base + "/cut";
	response = call(request);
	REQUIRE(response.status == 0);
	REQUIRE(!response.error.empty());

	// A refused connection is a friendly failure.
	request = http::Request();
	request.url = closed;
	response = call(request);
	REQUIRE(response.status == 0);
	REQUIRE(!response.error.empty());
	REQUIRE(response.body.empty());

	// Byte ranges, the same checks as the curl and PS4 backends.
	std::atomic<bool> cancel{ false };
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	auto range = open_range(base + "/range", {});
	REQUIRE(range);
	REQUIRE(range->fetch(2, 4, data, &total, cancel, error) == 206);
	REQUIRE(total == 6);
	REQUIRE(text_of(data) == "cde");
	REQUIRE(error.empty());

	auto wrong = open_range(base + "/wrong-offset", {});
	REQUIRE(wrong);
	REQUIRE(wrong->fetch(2, 4, data, &total, cancel, error) == -1);
	REQUIRE(error == "Provider returned an invalid Content-Range");
	REQUIRE(data.empty());

	auto ignored = open_range(base + "/full", {});
	REQUIRE(ignored);
	REQUIRE(ignored->fetch(2, 4, data, &total, cancel, error) == 200);
	REQUIRE(data.empty());
	REQUIRE(ignored->fetch(0, 2, data, &total, cancel, error) == 200);
	REQUIRE(total == 6);
	REQUIRE(text_of(data) == "abc");

	auto denied = open_range(base + "/denied", {});
	REQUIRE(denied);
	REQUIRE(denied->fetch(2, 4, data, &total, cancel, error) == 403);
	REQUIRE(data.empty());

	auto redirected = open_range(base + "/range-redirect", {});
	REQUIRE(redirected);
	REQUIRE(redirected->fetch(2, 4, data, &total, cancel, error) == 206);
	REQUIRE(total == 6);
	REQUIRE(text_of(data) == "cde");

	auto cancelled = open_range(base + "/range", {});
	REQUIRE(cancelled);
	cancel = true;
	REQUIRE(cancelled->fetch(0, 1, data, &total, cancel, error) == -1);
	REQUIRE(error == "cancelled");
	cancel = false;

	// WinHTTP must reject a certificate that the Windows store does not trust.
#ifdef _WIN32
	if (!tls.empty()) {
		request = http::Request();
		request.url = tls + "/ok";
		response = call(request);
		REQUIRE(response.status == 0);
		REQUIRE(contains(response.error, "certificate"));
	}
	// A successful trusted HTTPS handshake cannot be served locally without
	// changing the Windows certificate store, so this optional check uses one
	// fixed public URL (PRISM_HTTP_TEST_PUBLIC=1).
	if (!public_url.empty()) {
		request = http::Request();
		request.url = public_url;
		response = call(request);
		REQUIRE(response.error.empty());
		REQUIRE(response.status == 200);
		REQUIRE(!response.body.empty());
		std::printf("Public HTTPS GET passed\n");
	}
#else
	(void)tls;
	(void)public_url;
#endif

	std::printf("Windows HTTP self-test passed\n");
	return 0;
}
