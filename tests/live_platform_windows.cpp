// The few platform functions the live Jellyfin test needs on Windows, without
// SDL, the window or the test fakes (the live test links the real WinHTTP
// backend, so it cannot also link tests/fakes.cpp).
#include "../src/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <windows.h>

namespace platform {

// A scratch folder beside the executable: the test must not touch the owner's
// data folder (%LOCALAPPDATA%\Prism).
std::string data_dir() { return "live-test-data\\"; }

bool read_file(const std::string &path, std::string &out) {
	std::ifstream in(path, std::ios::binary);
	if (!in) return false;
	std::ostringstream buffer;
	buffer << in.rdbuf();
	out = buffer.str();
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	CreateDirectoryA("live-test-data", nullptr);
	std::ofstream out(path, std::ios::binary);
	if (!out) return false;
	out.write(data.data(), (std::streamsize)data.size());
	return (bool)out;
}

bool remove_file(const std::string &path) { return DeleteFileA(path.c_str()) != 0; }

bool replace_file(const std::string &source, const std::string &destination) {
	// MoveFileEx replaces an existing file, which rename() refuses on Windows.
	return MoveFileExA(source.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

double now() {
	static const LARGE_INTEGER frequency[] = { [] {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		return f;
	}() };
	static const LARGE_INTEGER start[] = { [] {
		LARGE_INTEGER s;
		QueryPerformanceCounter(&s);
		return s;
	}() };
	LARGE_INTEGER counter;
	QueryPerformanceCounter(&counter);
	return (double)(counter.QuadPart - start->QuadPart) / (double)frequency->QuadPart;
}

int64_t unix_time() { return (int64_t)time(nullptr); }

void log(const char *fmt, ...) {
	if (!getenv("TEST_VERBOSE")) return;
	va_list args;
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
}

} // namespace platform
