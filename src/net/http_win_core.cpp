#include "http_win_core.h"

#include "http_range.h"
#include "urls.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <utility>

namespace http {
namespace win {
namespace {

// The Location or Content-Range from a raw header block. http_range.h owns
// the case-insensitive parsing; an ambiguous header reads as empty.
std::string header_value(const std::string &headers, const char *name) {
	return std::string(response_header(headers, name));
}

class StringSink : public Sink {
public:
	StringSink(std::string &out, size_t max) : out_(out), max_(max) {}

	bool begin(int, const std::string &) override { return true; }

	bool write(const char *data, size_t size) override {
		if (out_.size() + size > max_) {
			too_large_ = true;
			return false;
		}
		out_.append(data, size);
		return true;
	}

	bool too_large() const { return too_large_; }

private:
	std::string &out_;
	size_t max_;
	bool too_large_ = false;
};

class RangeSink : public Sink {
public:
	RangeSink(std::vector<uint8_t> &out, uint64_t start, uint64_t end, const std::atomic<bool> &cancel)
			: out_(out), start_(start), end_(end), cancel_(cancel) {}

	bool begin(int status, const std::string &) override {
		out_.clear();
		if (status < 200 || status >= 300) return false; // redirects and errors carry no bytes we keep
		if (status == 200 && start_ != 0) return false;  // the server ignored the range
		out_.reserve((size_t)(end_ - start_ + 1));
		return true;
	}

	bool write(const char *data, size_t size) override {
		if (cancel_) return false;
		const size_t want = (size_t)(end_ - start_ + 1);
		const size_t take = std::min(size, want - std::min(want, out_.size()));
		out_.insert(out_.end(), data, data + take);
		return out_.size() < want; // stop once the range is complete
	}

private:
	std::vector<uint8_t> &out_;
	uint64_t start_, end_;
	const std::atomic<bool> &cancel_;
};

class Range : public RangeConnection {
public:
	Range(Transport &transport, std::string url, std::vector<std::string> headers)
			: transport_(transport), url_(std::move(url)), headers_(std::move(headers)) {}

	int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total, const std::atomic<bool> &cancel,
			std::string &error) override {
		out.clear();
		if (end < start) {
			error = "Invalid byte range";
			return -1;
		}
		if (cancel) {
			error = "cancelled";
			return -1;
		}
		for (int hop = 0; hop < 8; hop++) {
			std::vector<std::string> headers = headers_;
			char range[64];
			std::snprintf(range, sizeof(range), "bytes=%llu-%llu", (unsigned long long)start, (unsigned long long)end);
			headers.push_back(std::string("Range: ") + range);
			Target target;
			target.url = url_;
			target.headers = headers;
			target.timeout_seconds = 10;
			target.decompress = false;
			RangeSink sink(out, start, end, cancel);
			Exchange exchange = transport_.send(target, sink, &cancel);
			if (cancel || exchange.failure == Failure::cancelled) {
				out.clear();
				error = "cancelled";
				return -1;
			}
			if (exchange.headers_too_large) {
				out.clear();
				error = "Response headers too large";
				return -1;
			}
			if (exchange.failure != Failure::none) {
				out.clear();
				error = error_text(exchange.failure, exchange.detail);
				return -1;
			}
			if (exchange.status >= 300 && exchange.status < 400) {
				const std::string location = header_value(exchange.headers, "location");
				if (location.empty()) {
					out.clear();
					return exchange.status; // a status without a target is not a redirect
				}
				const std::string next = urls::resolve_http_redirect(url_, location);
				if (next.empty() || next == url_) {
					out.clear();
					error = "Invalid stream redirect from provider";
					return -1;
				}
				// A provider token must not follow a redirect to another origin.
				headers_ = urls::redirect_headers(url_, next, headers_);
				url_ = next;
				out.clear();
				continue;
			}
			uint64_t resource_size = 0;
			if (exchange.status == 206) {
				resource_size = validated_range_total(exchange.headers, start, end);
				if (!resource_size) {
					out.clear();
					error = "Provider returned an invalid Content-Range";
					return -1;
				}
			} else if (exchange.status == 200 && start == 0 && total) {
				resource_size = content_length(exchange.headers);
			}
			if (total) *total = resource_size;
			if (exchange.status == 200 && start != 0) out.clear();
			if (exchange.status >= 400) out.clear();
			return exchange.status;
		}
		out.clear();
		error = "Too many redirects";
		return -1;
	}

	std::string url() const override { return url_; }

private:
	Transport &transport_;
	std::string url_;
	std::vector<std::string> headers_;
};

} // namespace

std::string error_text(Failure failure, const std::string &detail) {
	switch (failure) {
		case Failure::none: return std::string();
		case Failure::offline: return "No network connection, or the server cannot be reached.";
		case Failure::dns: return "Could not resolve the server name. Check the network connection.";
		case Failure::timeout: return "The connection timed out.";
		case Failure::certificate: return "The server's certificate is not valid or not trusted.";
		case Failure::tls: return "The secure connection failed.";
		case Failure::invalid_url: return "Invalid URL.";
		case Failure::unsupported_scheme: return "Only HTTP and HTTPS URLs are supported.";
		case Failure::cancelled: return "cancelled";
		case Failure::connection: return "The connection to the server failed.";
		case Failure::other: return detail.empty() ? "Network request failed." : detail;
	}
	return "Network request failed.";
}

Response perform(Transport &transport, const Request &request) {
	Response response;
	std::string url = request.url;
	std::vector<std::string> headers = request.headers;
	const bool get = request.method == "GET"; // API POSTs never follow redirects
	for (int hop = 0; hop < 8; hop++) {
		response.body.clear();
		StringSink sink(response.body, request.max_body);
		Target target;
		target.url = url;
		target.method = request.method;
		target.headers = headers;
		target.body = request.body;
		target.timeout_seconds = 30;
		Exchange exchange = transport.send(target, sink, nullptr);
		if (sink.too_large()) {
			response.body.clear();
			response.error = "Response too large";
			return response;
		}
		if (exchange.headers_too_large) {
			response.body.clear();
			response.error = "Response headers too large";
			return response;
		}
		if (exchange.failure != Failure::none) {
			response.body.clear();
			response.error = error_text(exchange.failure, exchange.detail);
			return response;
		}
		response.status = exchange.status;
		if (!get || exchange.status < 300 || exchange.status >= 400) return response;
		const std::string location = header_value(exchange.headers, "location");
		if (location.empty()) return response;
		const std::string next = urls::resolve_http_redirect(url, location);
		if (next.empty()) return response; // keep the 3xx answer, as curl does
		headers = urls::redirect_headers(url, next, headers);
		url = next;
	}
	return response;
}

std::unique_ptr<RangeConnection> open_range(Transport &transport, const std::string &url,
		const std::vector<std::string> &headers) {
	return std::unique_ptr<RangeConnection>(new Range(transport, url, headers));
}

} // namespace win
} // namespace http
