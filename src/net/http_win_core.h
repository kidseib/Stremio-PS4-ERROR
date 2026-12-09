// Platform-neutral policy for the Windows WinHTTP backend: redirects, header
// filtering, body/header limits and error text. http_windows.cpp supplies the
// WinHTTP transport; tests supply a fake transport or a local-socket one.
// This is the Windows counterpart of the redirect loop in http_curl.cpp.
#pragma once

#include "http.h"

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace http {
namespace win {

// Same cap as the curl backend's header buffer.
inline constexpr size_t MAX_HEADERS = 256 * 1024;

enum class Failure {
	none,
	offline,             // no network, or the server cannot be reached
	dns,                 // the host name did not resolve
	timeout,             // connecting or reading took too long
	certificate,         // TLS certificate invalid, expired or untrusted
	tls,                 // secure channel / handshake failure
	invalid_url,
	unsupported_scheme,  // not http:// or https://
	cancelled,
	connection,          // an established connection failed or was cut
	other,
};

// Text for Response::error, so the UI shows the same kind of failure as it
// does for the other backends. `detail` is used for Failure::other only.
std::string error_text(Failure failure, const std::string &detail = std::string());

// Receives one response body. begin() runs once, after the response headers.
// write() returns false to stop reading on purpose (range complete, body too
// large, credentials not to be resent, ...).
class Sink {
public:
	virtual ~Sink() = default;
	virtual bool begin(int status, const std::string &headers) = 0;
	virtual bool write(const char *data, size_t size) = 0;
};

struct Target {
	std::string url;
	std::string method = "GET";
	std::vector<std::string> headers;
	std::string body;
	int timeout_seconds = 30;  // whole exchange, also used as the read timeout
	bool decompress = true;    // false for byte ranges: offsets must stay exact
};

struct Exchange {
	int status = 0;
	std::string headers; // raw response header block, "\r\n" separated
	Failure failure = Failure::none;
	std::string detail;          // backend text, used for Failure::other
	bool headers_too_large = false;
};

// One request, never follows redirects. The policy loop lives in perform().
class Transport {
public:
	virtual ~Transport() = default;
	virtual Exchange send(const Target &target, Sink &sink, const std::atomic<bool> *cancel) = 0;
};

// GET/POST with the same redirect and size rules as http_curl.cpp: redirects
// are followed for GET only, credential headers are dropped when the origin
// changes, and a body over max_body is an error.
Response perform(Transport &transport, const Request &request);

// Streaming byte ranges for the video reader, with the same Content-Range
// checks as the curl and PS4 backends. The transport must outlive the result.
std::unique_ptr<RangeConnection> open_range(Transport &transport, const std::string &url,
		const std::vector<std::string> &headers);

} // namespace win
} // namespace http
