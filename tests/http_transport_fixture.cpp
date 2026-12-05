#include "../src/net/http.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
// Remains active in Release builds.
#define REQUIRE(expr) do { \
	if (!(expr)) { std::fprintf(stderr, "Failed: %s\n", #expr); std::exit(1); } \
} while (false)

namespace platform {
void log(const char *, ...) {}
}
int main(int argc, char **argv) {
	REQUIRE(argc == 2 && http::backend_init());
	const std::string base = argv[1];
	std::atomic<bool> cancel{false};
	std::vector<uint8_t> data;
	uint64_t total = 0;
	std::string error;
	auto valid = http::open_range(base + "/redirect", {});
	REQUIRE(valid->fetch(2, 4, data, &total, cancel, error) == 206);
	REQUIRE(total == 6 && std::string(data.begin(), data.end()) == "cde");
	auto mismatch = http::open_range(base + "/wrong-offset", {});
	REQUIRE(mismatch->fetch(2, 4, data, &total, cancel, error) == -1);
	REQUIRE(error == "Provider returned an invalid Content-Range" && data.empty());
	auto ignored = http::open_range(base + "/full", {});
	REQUIRE(ignored->fetch(2, 4, data, &total, cancel, error) == 200 && data.empty());
	REQUIRE(ignored->fetch(0, 2, data, &total, cancel, error) == 200 && total == 6);
	REQUIRE(std::string(data.begin(), data.end()) == "abc");
	auto denied = http::open_range(base + "/denied", {});
	REQUIRE(denied->fetch(2, 4, data, &total, cancel, error) == 403 && data.empty());
	// A connection cut mid-body is a failure; a later request on a fresh
	// connection still works, which is what a source retry depends on.
	error.clear();
	auto cut = http::open_range(base + "/cut", {});
	REQUIRE(cut->fetch(0, 99, data, &total, cancel, error) == -1 && !error.empty());
	auto resumed = http::open_range(base + "/ok", {});
	REQUIRE(resumed->fetch(2, 4, data, &total, cancel, error) == 206);
	REQUIRE(std::string(data.begin(), data.end()) == "cde");
	http::Request request;
	request.method = "POST";
	request.url = base + "/post";
	request.body = "fixture-auth";
	const auto response = http::perform(request);
	REQUIRE(response.status == 307);
}
