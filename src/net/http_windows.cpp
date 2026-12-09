// Windows HTTP backend: WinHTTP. Windows supplies the transport (HTTP/1.1),
// the system proxy settings and Schannel TLS with the Windows certificate
// store. The redirect, header and size policy is in http_win_core.cpp, which
// the tests also compile on the host.
#include "http.h"
#include "http_range.h"
#include "http_win_core.h"

#include "../platform/platform.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>

namespace http {
namespace {

std::wstring widen(const std::string &text) {
	if (text.empty()) return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
	if (n <= 0) return std::wstring();
	std::wstring out((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
	return out;
}

std::string narrow(const std::wstring &text) {
	if (text.empty()) return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
	if (n <= 0) return std::string();
	std::string out((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n, nullptr, nullptr);
	return out;
}

// The WinHTTP message for a code, e.g. "The operation timed out". Used only
// for errors that have no friendly text of their own.
std::string win_error_text(DWORD code) {
	wchar_t *buffer = nullptr;
	const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
	std::string text;
	if (n && buffer) {
		std::wstring wide(buffer, n);
		while (!wide.empty() && (wide.back() == L'\r' || wide.back() == L'\n' || wide.back() == L' ')) wide.pop_back();
		text = narrow(wide);
	}
	if (buffer) LocalFree(buffer);
	if (text.empty()) {
		char fallback[40];
		std::snprintf(fallback, sizeof(fallback), "network error 0x%08lX", (unsigned long)code);
		text = fallback;
	}
	return text;
}

win::Failure classify(DWORD code) {
	switch (code) {
		case ERROR_WINHTTP_NAME_NOT_RESOLVED: return win::Failure::dns;
		case ERROR_WINHTTP_CANNOT_CONNECT: return win::Failure::offline;
		case ERROR_WINHTTP_CONNECTION_ERROR: return win::Failure::connection;
		case ERROR_WINHTTP_TIMEOUT: return win::Failure::timeout;
		case ERROR_WINHTTP_SECURE_FAILURE:
		case ERROR_WINHTTP_SECURE_INVALID_CA:
		case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
		case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
		case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
		case ERROR_WINHTTP_SECURE_INVALID_CERT:
		case ERROR_WINHTTP_SECURE_CERT_REVOKED:
		case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE: return win::Failure::certificate;
		case ERROR_WINHTTP_SECURE_CHANNEL_ERROR: return win::Failure::tls;
		case ERROR_WINHTTP_OPERATION_CANCELLED: return win::Failure::cancelled;
		case ERROR_WINHTTP_UNRECOGNIZED_SCHEME: return win::Failure::unsupported_scheme;
		case ERROR_WINHTTP_INVALID_URL: return win::Failure::invalid_url;
		default: return win::Failure::other;
	}
}

void failed(win::Exchange &exchange, DWORD code) {
	exchange.failure = classify(code);
	if (exchange.failure == win::Failure::other) exchange.detail = win_error_text(code);
}

HINTERNET g_session = nullptr;
bool g_decompression = false;
std::once_flag g_session_once;
std::string g_session_error;

void open_session() {
	const std::wstring agent = widen("StremioPS4/" APP_VERSION);
	g_session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
			WINHTTP_NO_PROXY_BYPASS, 0);
	if (!g_session && GetLastError() == ERROR_INVALID_PARAMETER) {
		// Before Windows 8.1 only the static (netsh) proxy setting is known.
		g_session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
				WINHTTP_NO_PROXY_BYPASS, 0);
	}
	if (!g_session) {
		g_session_error = win_error_text(GetLastError());
		return;
	}
	// gzip/deflate: WinHTTP then sends Accept-Encoding and decodes the body.
	// On a system without the option the request stays uncompressed.
	DWORD flags = WINHTTP_DECOMPRESSION_FLAG_ALL;
	g_decompression = WinHttpSetOption(g_session, WINHTTP_OPTION_DECOMPRESSION, &flags, sizeof(flags)) != FALSE;
}

bool session_ready() {
	std::call_once(g_session_once, open_session);
	return g_session != nullptr;
}

class Handle {
public:
	explicit Handle(HINTERNET handle = nullptr) : handle_(handle) {}
	~Handle() {
		if (handle_) WinHttpCloseHandle(handle_);
	}
	Handle(const Handle &) = delete;
	Handle &operator=(const Handle &) = delete;
	HINTERNET get() const { return handle_; }
	explicit operator bool() const { return handle_ != nullptr; }

private:
	HINTERNET handle_;
};

struct ParsedUrl {
	std::wstring host;
	std::wstring path;
	INTERNET_PORT port = 0;
	bool secure = false;
};

bool parse_url(const std::string &text, ParsedUrl &out, win::Failure &failure) {
	const std::wstring wide = widen(text);
	if (wide.empty()) {
		failure = win::Failure::invalid_url;
		return false;
	}
	URL_COMPONENTS parts;
	std::memset(&parts, 0, sizeof(parts));
	parts.dwStructSize = sizeof(parts);
	parts.dwSchemeLength = (DWORD)-1;
	parts.dwHostNameLength = (DWORD)-1;
	parts.dwUrlPathLength = (DWORD)-1;
	parts.dwExtraInfoLength = (DWORD)-1;
	if (!WinHttpCrackUrl(wide.c_str(), (DWORD)wide.size(), 0, &parts)) {
		failure = win::Failure::invalid_url;
		return false;
	}
	std::wstring scheme(parts.lpszScheme, parts.dwSchemeLength);
	for (wchar_t &c : scheme) c = (wchar_t)std::towlower((wint_t)c);
	if (scheme == L"https") {
		out.secure = true;
	} else if (scheme != L"http") {
		failure = win::Failure::unsupported_scheme;
		return false;
	}
	out.host.assign(parts.lpszHostName, parts.dwHostNameLength);
	out.path.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
	if (parts.lpszExtraInfo && parts.dwExtraInfoLength) out.path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
	if (out.path.empty() || out.path.front() != L'/') out.path.insert(out.path.begin(), L'/');
	out.port = parts.nPort;
	return true;
}

bool has_header(const std::vector<std::string> &headers, const char *name) {
	const size_t want = std::strlen(name);
	for (const std::string &header : headers) {
		const size_t colon = header.find(':');
		if (colon == std::string::npos) continue;
		std::string field = header.substr(0, colon);
		while (!field.empty() && field.back() == ' ') field.pop_back();
		if (field.size() != want) continue;
		bool same = true;
		for (size_t i = 0; i < want; i++)
			same = same && std::tolower((unsigned char)field[i]) == std::tolower((unsigned char)name[i]);
		if (same) return true;
	}
	return false;
}

std::vector<std::string> request_header_lines(const win::Target &target) {
	std::vector<std::string> lines = target.headers;
	if (!has_header(target.headers, "accept")) lines.push_back("Accept: */*");
	if ((!g_decompression || !target.decompress) && !has_header(target.headers, "accept-encoding"))
		lines.push_back("Accept-Encoding: identity");
	return lines;
}

bool add_header(HINTERNET request, const std::string &line) {
	std::wstring wide = widen(line);
	wide += L"\r\n";
	// REPLACE accepts one header per call, so each header is added on its own.
	return WinHttpAddRequestHeaders(request, wide.c_str(), (DWORD)-1,
				   WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE) != FALSE;
}

class WinHttpTransport : public win::Transport {
public:
	win::Exchange send(const win::Target &target, win::Sink &sink, const std::atomic<bool> *cancel) override {
		win::Exchange exchange;
		if (!session_ready()) {
			exchange.failure = win::Failure::offline;
			exchange.detail = g_session_error;
			return exchange;
		}
		if (cancel && *cancel) {
			exchange.failure = win::Failure::cancelled;
			return exchange;
		}
		ParsedUrl url;
		if (!parse_url(target.url, url, exchange.failure)) return exchange;

		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(std::max(1, target.timeout_seconds));
		Handle connection(WinHttpConnect(g_session, url.host.c_str(), url.port, 0));
		if (!connection) {
			failed(exchange, GetLastError());
			return exchange;
		}
		const std::wstring method = widen(target.method.empty() ? "GET" : target.method);
		Handle request(WinHttpOpenRequest(connection.get(), method.c_str(), url.path.c_str(), nullptr,
				WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, url.secure ? WINHTTP_FLAG_SECURE : 0));
		if (!request) {
			failed(exchange, GetLastError());
			return exchange;
		}
		// Redirects are resolved by http_win_core.cpp: it must see the 3xx and
		// the Location, and drop credential headers when the origin changes.
		// WinHTTP follows redirects by default, so a failure here must fail
		// closed rather than send a token to the next host.
		DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
		if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects))) {
			DWORD features = WINHTTP_DISABLE_REDIRECTS;
			if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &features, sizeof(features))) {
				exchange.failure = win::Failure::other;
				exchange.detail = "The system could not disable HTTP redirects.";
				return exchange;
			}
		}
		// Ranges must get the server's bytes, not a decoded body whose
		// offsets no longer match the file.
		if (g_decompression) {
			DWORD decompression = target.decompress ? WINHTTP_DECOMPRESSION_FLAG_ALL : 0;
			WinHttpSetOption(request.get(), WINHTTP_OPTION_DECOMPRESSION, &decompression, sizeof(decompression));
		}
		const int timeout_ms = std::max(1, target.timeout_seconds) * 1000;
		WinHttpSetTimeouts(request.get(), 10000, 10000, 10000, timeout_ms);
		for (const std::string &header : request_header_lines(target)) {
			if (header.find_first_of("\r\n") != std::string::npos || header.find(':') == std::string::npos ||
					header.find(':') == 0) {
				exchange.failure = win::Failure::other;
				exchange.detail = "Invalid request header.";
				return exchange;
			}
			if (!add_header(request.get(), header)) {
				const DWORD code = GetLastError();
				if (code == ERROR_INVALID_PARAMETER) {
					exchange.failure = win::Failure::other;
					exchange.detail = "Invalid request header.";
				} else {
					failed(exchange, code);
				}
				return exchange;
			}
		}
		if (target.body.size() > (size_t)0xFFFFFFFFu) {
			exchange.failure = win::Failure::other;
			exchange.detail = "Request body is too large.";
			return exchange;
		}
		const DWORD body_size = (DWORD)target.body.size();
		void *body = body_size ? const_cast<char *>(target.body.data()) : WINHTTP_NO_REQUEST_DATA;
		if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, body, body_size, body_size, 0)) {
			failed(exchange, GetLastError());
			return exchange;
		}
		if (!WinHttpReceiveResponse(request.get(), nullptr)) {
			failed(exchange, GetLastError());
			return exchange;
		}
		if (std::chrono::steady_clock::now() > deadline) {
			exchange.failure = win::Failure::timeout;
			return exchange;
		}

		DWORD status = 0;
		DWORD status_size = sizeof(status);
		if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
					WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX)) {
			failed(exchange, GetLastError());
			return exchange;
		}
		exchange.status = (int)status;

		DWORD header_bytes = 0;
		if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, nullptr,
					&header_bytes, WINHTTP_NO_HEADER_INDEX) &&
				GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
			failed(exchange, GetLastError());
			return exchange;
		}
		if (header_bytes / sizeof(wchar_t) > win::MAX_HEADERS) {
			exchange.headers_too_large = true;
			return exchange;
		}
		if (header_bytes > 0) {
			std::wstring raw(header_bytes / sizeof(wchar_t), L'\0');
			if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
						raw.data(), &header_bytes, WINHTTP_NO_HEADER_INDEX)) {
				failed(exchange, GetLastError());
				return exchange;
			}
			raw.resize(header_bytes / sizeof(wchar_t));
			while (!raw.empty() && raw.back() == L'\0') raw.pop_back();
			exchange.headers = narrow(raw);
		}

		if (!sink.begin(exchange.status, exchange.headers)) return exchange;

		std::vector<char> buffer(16 * 1024);
		uint64_t received = 0;
		bool stopped = false;
		for (;;) {
			if (cancel && *cancel) {
				exchange.failure = win::Failure::cancelled;
				break;
			}
			DWORD got = 0;
			if (!WinHttpReadData(request.get(), buffer.data(), (DWORD)buffer.size(), &got)) {
				failed(exchange, GetLastError());
				break;
			}
			if (got == 0) break;
			received += got;
			if (!sink.write(buffer.data(), got)) {
				stopped = true;
				break;
			}
			if (std::chrono::steady_clock::now() > deadline) {
				exchange.failure = win::Failure::timeout;
				break;
			}
		}
		// A 0-byte read is only a normal end when the promised body arrived.
		// WinHTTP does not compare Content-Length for us, so a server that
		// sends 10 bytes and closes must fail like the curl/PS4 backends.
		if (!stopped && exchange.failure == win::Failure::none) {
			const uint64_t expected = content_length(exchange.headers);
			const bool encoded = !response_header(exchange.headers, "content-encoding").empty() ||
					!response_header(exchange.headers, "transfer-encoding").empty();
			const bool no_body = exchange.status == 204 || exchange.status == 304 || target.method == "HEAD";
			if (!encoded && !no_body && expected > received) {
				exchange.failure = win::Failure::connection;
				exchange.detail = "The connection closed before the full response body arrived.";
			}
		}
		return exchange;
	}
};

WinHttpTransport &transport() {
	static WinHttpTransport instance;
	return instance;
}

} // namespace

bool backend_init() {
	const bool ready = session_ready();
	if (!ready) platform::log("http: WinHTTP session failed: %s", g_session_error.c_str());
	return ready;
}

Response perform(const Request &request) {
	if (!session_ready()) {
		Response response;
		response.error = win::error_text(win::Failure::offline);
		return response;
	}
	return win::perform(transport(), request);
}

std::unique_ptr<RangeConnection> open_range(const std::string &url, const std::vector<std::string> &headers) {
	return win::open_range(transport(), url, headers);
}

} // namespace http
