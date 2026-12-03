// The few platform functions the live Jellyfin test needs, without SDL or the
// test fakes (the live test links the real HTTP backend, so it cannot also
// link tests/fakes.cpp).
#include "../src/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace platform {

std::string data_dir() { return "/tmp/prism-live-test/"; }

bool read_file(const std::string &path, std::string &out) {
	std::ifstream in(path, std::ios::binary);
	if (!in) return false;
	std::ostringstream buffer;
	buffer << in.rdbuf();
	out = buffer.str();
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	std::ofstream out(path, std::ios::binary);
	if (!out) return false;
	out.write(data.data(), (std::streamsize)data.size());
	return (bool)out;
}

bool remove_file(const std::string &path) { return ::remove(path.c_str()) == 0; }

bool replace_file(const std::string &source, const std::string &destination) {
	return ::rename(source.c_str(), destination.c_str()) == 0;
}

double now() {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

int64_t unix_time() { return (int64_t)::time(nullptr); }

void log(const char *fmt, ...) {
	if (!getenv("TEST_VERBOSE")) return;
	va_list args;
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
}

} // namespace platform
