// Windows networking seam. libcurl and the torrent port are later work; every
// request completes with a clear error so the UI can show it.

#include "http.h"

#include "../platform/platform.h"

namespace http {

bool backend_init() {
	return true; // no network stack is opened yet
}

Response perform(const Request &) {
	Response response;
	response.error = "Networking is not ready on Windows yet.";
	return response;
}

std::unique_ptr<RangeConnection> open_range(const std::string &, const std::vector<std::string> &) {
	platform::log("Networking is not ready on Windows yet (range request).");
	return nullptr;
}

} // namespace http
