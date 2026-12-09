// The Windows HTTP policy without WinHTTP: redirects, credential stripping,
// body/header limits, range checks and error text.
#include "../src/net/http_win_core.h"

#include "test.h"

#include <atomic>
#include <string>
#include <vector>

namespace {

struct Step {
	int status = 200;
	std::string headers;
	std::string body;
	http::win::Failure failure = http::win::Failure::none;
	bool headers_too_large = false;
	std::string detail;
};

class FakeTransport : public http::win::Transport {
public:
	std::vector<Step> steps;
	std::vector<http::win::Target> targets;
	size_t next = 0;

	http::win::Exchange send(const http::win::Target &target, http::win::Sink &sink, const std::atomic<bool> *) override {
		targets.push_back(target);
		http::win::Exchange exchange;
		if (next >= steps.size()) {
			exchange.failure = http::win::Failure::other;
			exchange.detail = "no scripted response";
			return exchange;
		}
		const Step step = steps[next++];
		exchange.status = step.status;
		exchange.headers = step.headers;
		exchange.failure = step.failure;
		exchange.headers_too_large = step.headers_too_large;
		exchange.detail = step.detail;
		if (step.failure != http::win::Failure::none) return exchange;
		if (!sink.begin(step.status, step.headers)) return exchange;
		if (!step.body.empty()) sink.write(step.body.data(), step.body.size());
		return exchange;
	}
};

http::Response get(FakeTransport &transport, const std::string &url) {
	http::Request request;
	request.url = url;
	return http::win::perform(transport, request);
}

} // namespace

TEST(http_win_error_text) {
	using http::win::Failure;
	CHECK_EQ(http::win::error_text(Failure::none), std::string());
	CHECK_EQ(http::win::error_text(Failure::offline),
			std::string("No network connection, or the server cannot be reached."));
	CHECK_EQ(http::win::error_text(Failure::dns),
			std::string("Could not resolve the server name. Check the network connection."));
	CHECK_EQ(http::win::error_text(Failure::timeout), std::string("The connection timed out."));
	CHECK_EQ(http::win::error_text(Failure::certificate),
			std::string("The server's certificate is not valid or not trusted."));
	CHECK_EQ(http::win::error_text(Failure::tls), std::string("The secure connection failed."));
	CHECK_EQ(http::win::error_text(Failure::invalid_url), std::string("Invalid URL."));
	CHECK_EQ(http::win::error_text(Failure::unsupported_scheme),
			std::string("Only HTTP and HTTPS URLs are supported."));
	CHECK_EQ(http::win::error_text(Failure::cancelled), std::string("cancelled"));
	CHECK_EQ(http::win::error_text(Failure::connection), std::string("The connection to the server failed."));
	CHECK_EQ(http::win::error_text(Failure::other), std::string("Network request failed."));
	CHECK_EQ(http::win::error_text(Failure::other, "WinHTTP said no"), std::string("WinHTTP said no"));
}

TEST(http_win_perform_get) {
	FakeTransport transport;
	transport.steps = { { 200, "Content-Type: text/plain\r\n", "hello" } };
	const http::Response response = get(transport, "http://example.test/api");
	CHECK_EQ(response.status, 200);
	CHECK_EQ(response.body, std::string("hello"));
	CHECK(response.error.empty());
	CHECK_EQ(transport.targets.size(), (size_t)1);
	CHECK_EQ(transport.targets[0].method, std::string("GET"));
	CHECK_EQ(transport.targets[0].timeout_seconds, 30);
	CHECK(transport.targets[0].decompress);
}

TEST(http_win_perform_redirect_same_origin_keeps_credentials) {
	FakeTransport transport;
	transport.steps = { { 302, "Location: /next\r\n", "moved" }, { 200, "", "done" } };
	http::Request request;
	request.url = "http://example.test/start";
	request.headers = { "Authorization: Bearer token", "X-Test: yes" };
	const http::Response response = http::win::perform(transport, request);
	CHECK_EQ(response.status, 200);
	CHECK_EQ(response.body, std::string("done"));
	CHECK_EQ(transport.targets.size(), (size_t)2);
	CHECK_EQ(transport.targets[1].url, std::string("http://example.test/next"));
	CHECK_EQ(transport.targets[1].headers.size(), (size_t)2);
	CHECK_EQ(transport.targets[1].headers[0], std::string("Authorization: Bearer token"));
}

TEST(http_win_perform_redirect_cross_origin_drops_credentials) {
	FakeTransport transport;
	transport.steps = { { 302, "Location: http://other.test/there\r\n", "" }, { 200, "", "ok" } };
	http::Request request;
	request.url = "http://example.test/start";
	request.headers = { "Authorization: Bearer token", "X-Test: yes" };
	const http::Response response = http::win::perform(transport, request);
	CHECK_EQ(response.status, 200);
	CHECK_EQ(transport.targets.size(), (size_t)2);
	CHECK_EQ(transport.targets[1].url, std::string("http://other.test/there"));
	CHECK_EQ(transport.targets[1].headers.size(), (size_t)1);
	CHECK_EQ(transport.targets[1].headers[0], std::string("X-Test: yes"));
}

TEST(http_win_perform_post_redirect_is_returned) {
	FakeTransport transport;
	transport.steps = { { 307, "Location: /receiver\r\n", "" } };
	http::Request request;
	request.method = "POST";
	request.url = "http://example.test/post";
	request.body = "payload";
	request.headers = { "Content-Type: text/plain" };
	const http::Response response = http::win::perform(transport, request);
	CHECK_EQ(response.status, 307);
	CHECK_EQ(transport.targets.size(), (size_t)1);
	CHECK_EQ(transport.targets[0].method, std::string("POST"));
	CHECK_EQ(transport.targets[0].body, std::string("payload"));
}

TEST(http_win_perform_stops_after_eight_redirects) {
	FakeTransport transport;
	for (int i = 0; i < 8; i++)
		transport.steps.push_back({ 302, "Location: /r" + std::to_string(i + 1) + "\r\n", "" });
	const http::Response response = get(transport, "http://example.test/start");
	CHECK_EQ(response.status, 302);
	CHECK_EQ(transport.targets.size(), (size_t)8);
	CHECK(response.error.empty());
}

TEST(http_win_perform_body_limit) {
	FakeTransport transport;
	transport.steps = { { 200, "", "0123456789" } };
	http::Request request;
	request.url = "http://example.test/large";
	request.max_body = 4;
	const http::Response response = http::win::perform(transport, request);
	CHECK_EQ(response.error, std::string("Response too large"));
	CHECK(response.body.empty());
	CHECK_EQ(response.status, 0);
}

TEST(http_win_perform_header_limit) {
	FakeTransport transport;
	transport.steps = { { 200, "", "", http::win::Failure::none, true } };
	const http::Response response = get(transport, "http://example.test/big-header");
	CHECK_EQ(response.error, std::string("Response headers too large"));
	CHECK(response.body.empty());
}

TEST(http_win_perform_transport_errors) {
	FakeTransport transport;
	http::Request request;
	request.url = "http://example.test/";
	transport.steps = { { 0, "", "", http::win::Failure::timeout } };
	http::Response response = http::win::perform(transport, request);
	CHECK_EQ(response.error, std::string("The connection timed out."));
	CHECK_EQ(response.status, 0);
	transport.next = 0;
	transport.steps = { { 0, "", "", http::win::Failure::other, false, "no script" } };
	response = http::win::perform(transport, request);
	CHECK_EQ(response.error, std::string("no script"));
}

TEST(http_win_range_206) {
	FakeTransport transport;
	transport.steps = { { 206, "Content-Range: bytes 2-4/6\r\n", "cde" } };
	auto range = http::win::open_range(transport, "http://example.test/file", { "Authorization: Bearer token" });
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	std::atomic<bool> cancel{ false };
	CHECK_EQ(range->fetch(2, 4, data, &total, cancel, error), 206);
	CHECK_EQ(total, (uint64_t)6);
	CHECK_EQ(std::string(data.begin(), data.end()), std::string("cde"));
	CHECK(error.empty());
	CHECK_EQ(transport.targets[0].headers.size(), (size_t)2);
	CHECK_EQ(transport.targets[0].headers[1], std::string("Range: bytes=2-4"));
	CHECK(!transport.targets[0].decompress);
}

TEST(http_win_range_invalid_content_range) {
	FakeTransport transport;
	transport.steps = { { 206, "Content-Range: bytes 0-2/6\r\n", "abc" } };
	auto range = http::win::open_range(transport, "http://example.test/file", {});
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	std::atomic<bool> cancel{ false };
	CHECK_EQ(range->fetch(2, 4, data, &total, cancel, error), -1);
	CHECK_EQ(error, std::string("Provider returned an invalid Content-Range"));
	CHECK(data.empty());
}

TEST(http_win_range_ignored) {
	FakeTransport transport;
	transport.steps = { { 200, "Content-Length: 6\r\n", "abcdef" }, { 200, "Content-Length: 6\r\n", "abcdef" } };
	auto range = http::win::open_range(transport, "http://example.test/file", {});
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	std::atomic<bool> cancel{ false };
	CHECK_EQ(range->fetch(2, 4, data, &total, cancel, error), 200);
	CHECK(data.empty());
	CHECK_EQ(total, (uint64_t)0);
	CHECK_EQ(range->fetch(0, 2, data, &total, cancel, error), 200);
	CHECK_EQ(total, (uint64_t)6);
	CHECK_EQ(std::string(data.begin(), data.end()), std::string("abc"));
}

TEST(http_win_range_redirect) {
	FakeTransport transport;
	transport.steps = { { 302, "Location: /final\r\n", "" }, { 206, "Content-Range: bytes 2-4/6\r\n", "cde" } };
	auto range = http::win::open_range(transport, "http://example.test/file", {});
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	std::atomic<bool> cancel{ false };
	CHECK_EQ(range->fetch(2, 4, data, &total, cancel, error), 206);
	CHECK_EQ(range->url(), std::string("http://example.test/final"));
	CHECK_EQ(transport.targets.size(), (size_t)2);
	CHECK_EQ(transport.targets[1].url, std::string("http://example.test/final"));
	CHECK_EQ(transport.targets[1].headers.size(), (size_t)1);
}

TEST(http_win_range_cancel) {
	FakeTransport transport;
	auto range = http::win::open_range(transport, "http://example.test/file", {});
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	std::atomic<bool> cancel{ true };
	CHECK_EQ(range->fetch(0, 1, data, &total, cancel, error), -1);
	CHECK_EQ(error, std::string("cancelled"));
	CHECK_EQ(transport.targets.size(), (size_t)0);
}
