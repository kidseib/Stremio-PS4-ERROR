// Desktop HTTP backend: libcurl.
#include "http.h"
#include "http_range.h"

#include "../platform/platform.h"
#include "urls.h"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace http {

namespace {
struct Body {
	std::string *out;
	size_t max;
	bool too_large;
};

// The redirect target from the response headers. Some libcurl builds return
// NULL from CURLINFO_REDIRECT_URL unless following is enabled, so the header
// itself is the reliable source.
std::string header_value(const std::string &headers, const char *name) {
	const std::string want = std::string(name) + ":";
	size_t pos = 0;
	while (pos < headers.size()) {
		const size_t end = headers.find("\r\n", pos);
		const std::string line = headers.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
		if (line.size() > want.size()) {
			bool match = true;
			for (size_t i = 0; i < want.size(); i++)
				match = match && std::tolower((unsigned char)line[i]) == std::tolower((unsigned char)want[i]);
			if (match) {
				const size_t first = line.find_first_not_of(" \t", want.size());
				return first == std::string::npos ? std::string() : line.substr(first);
			}
		}
		if (end == std::string::npos) break;
		pos = end + 2;
	}
	return std::string();
}

const size_t MAX_HEADERS = 256 * 1024;

size_t write_header(char *data, size_t size, size_t n, void *user) {
	std::string *out = static_cast<std::string *>(user);
	if (out->size() + size * n > MAX_HEADERS) return 0; // aborts the transfer
	out->append(data, size * n);
	return size * n;
}

size_t write_body(char *data, size_t size, size_t n, void *user) {
	Body &b = *static_cast<Body *>(user);
	if (b.out->size() + size * n > b.max) {
		b.too_large = true;
		return 0; // aborts the transfer
	}
	b.out->append(data, size * n);
	return size * n;
}
} // namespace

bool backend_init() {
	return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

Response perform(const Request &request) {
	Response res;
	const bool get = request.method == "GET";
	std::string url = request.url;
	std::vector<std::string> headers = request.headers;

	// Redirects are followed by hand for GETs. A provider token lives in a
	// custom header, and libcurl would keep sending it to the redirect target;
	// urls::redirect_headers drops it when the origin changes.
	for (int hop = 0; hop < 8; hop++) {
		CURL *curl = curl_easy_init();
		if (!curl) {
			res.error = "curl init failed";
			return res;
		}
		curl_slist *list = nullptr;
		for (const std::string &h : headers) list = curl_slist_append(list, h.c_str());
		res.body.clear();
		curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
		curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
		curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(curl, CURLOPT_USERAGENT, "StremioPS4/" APP_VERSION);
		curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_body);
		Body body{ &res.body, request.max_body, false };
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
		std::string head;
		curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, write_header);
		curl_easy_setopt(curl, CURLOPT_HEADERDATA, &head);
		curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)request.max_body);
		if (!get) {
			curl_easy_setopt(curl, CURLOPT_POST, 1L);
			curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.c_str());
			curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)request.body.size());
		}
		const CURLcode rc = curl_easy_perform(curl);
		long status = 0;
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		std::string next;
		if (get && status >= 300 && status < 400) {
			const std::string location = header_value(head, "location");
			if (!location.empty()) next = urls::resolve_http_redirect(url, location);
		}
		if (body.too_large || rc == CURLE_FILESIZE_EXCEEDED) {
			res.error = "Response too large";
			res.body.clear();
		} else if (rc != CURLE_OK) {
			res.error = curl_easy_strerror(rc);
		} else {
			res.status = (int)status;
		}
		curl_slist_free_all(list);
		curl_easy_cleanup(curl);
		if (next.empty()) break;
		headers = urls::redirect_headers(url, next, headers);
		url = next;
	}
	return res;
}

namespace {

class CurlRange : public RangeConnection {
public:
	CurlRange(const std::string &url, const std::vector<std::string> &headers) : url_(url) {
		curl_ = curl_easy_init();
		set_headers(headers);
	}
	~CurlRange() override {
		curl_slist_free_all(headers_);
		if (curl_) curl_easy_cleanup(curl_);
	}

	int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &out, uint64_t *total, const std::atomic<bool> &cancel,
			std::string &error) override {
		out.clear();
		if (!curl_) {
			error = "curl init failed";
			return -1;
		}
		Transfer t{ &out, &cancel, end - start + 1, start, 0, {} };
		char range[64];
		snprintf(range, sizeof(range), "%llu-%llu", (unsigned long long)start, (unsigned long long)end);
		curl_easy_reset(curl_); // keeps the connection
		curl_easy_setopt(curl_, CURLOPT_URL, url_.c_str());
		curl_easy_setopt(curl_, CURLOPT_RANGE, range);
		// Redirects are resolved here, not by curl: the next hop must not inherit
		// a provider token when it leaves this origin.
		curl_easy_setopt(curl_, CURLOPT_FOLLOWLOCATION, 0L);
		curl_easy_setopt(curl_, CURLOPT_CONNECTTIMEOUT, 5L);
		curl_easy_setopt(curl_, CURLOPT_LOW_SPEED_LIMIT, 1L);
		curl_easy_setopt(curl_, CURLOPT_LOW_SPEED_TIME, 10L);
		curl_easy_setopt(curl_, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(curl_, CURLOPT_USERAGENT, "StremioPS4/" APP_VERSION);
		curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, headers_); // curl drops Authorization/Cookie across hosts
		curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, on_body);
		curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &t);
		curl_easy_setopt(curl_, CURLOPT_HEADERFUNCTION, on_header);
		curl_easy_setopt(curl_, CURLOPT_HEADERDATA, &t);
		curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);
		curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, on_progress);
		curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &t);
		const CURLcode rc = curl_easy_perform(curl_);
		long status = 0;
		curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &status);
		const std::string location = header_value(t.headers, "location");
		if (status >= 300 && status < 400 && !location.empty() && redirects_ < 8) {
			const std::string next = urls::resolve_http_redirect(url_, location);
			if (!next.empty() && next != url_) {
				set_headers(urls::redirect_headers(url_, next, header_list_));
				url_ = next;
				redirects_++;
				out.clear();
				return fetch(start, end, out, total, cancel, error);
			}
		}
		// A write "error" is us stopping once we have the range.
		const bool ignored_range = status == 200 && start != 0;
		const bool intentionally_stopped = rc == CURLE_WRITE_ERROR &&
				(out.size() >= t.want || ignored_range || status >= 400);
		if (rc != CURLE_OK && !intentionally_stopped) {
			error = curl_easy_strerror(rc);
			if (cancel) error = "cancelled";
			return -1;
		}
		uint64_t resource_size = 0;
		if (status == 206) {
			resource_size = validated_range_total(t.headers, start, end);
			if (!resource_size) {
				out.clear();
				error = "Provider returned an invalid Content-Range";
				return -1;
			}
		} else if (status == 200 && !ignored_range && total) {
			resource_size = content_length(t.headers);
		}
		if (total) *total = resource_size;
		// Request the redirect target directly from now on (debrid links go
		// through the add-on's resolver first). Credential headers were already
		// re-evaluated by the loop above when the origin changed.
		char *effective = nullptr;
		if (curl_easy_getinfo(curl_, CURLINFO_EFFECTIVE_URL, &effective) == CURLE_OK && effective && url_ != effective) {
			url_ = effective;
		}
		return (int)status;
	}

	std::string url() const override { return url_; }

private:
	void set_headers(const std::vector<std::string> &headers) {
		header_list_ = headers;
		curl_slist_free_all(headers_);
		headers_ = nullptr;
		for (const std::string &h : headers) headers_ = curl_slist_append(headers_, h.c_str());
	}

	struct Transfer {
		std::vector<uint8_t> *out;
		const std::atomic<bool> *cancel;
		uint64_t want, start;
		long status;
		std::string headers;
	};

	static size_t on_body(char *data, size_t size, size_t n, void *user) {
		Transfer &t = *static_cast<Transfer *>(user);
		if (*t.cancel || (t.status == 200 && t.start != 0) || t.status >= 400) return 0;
		const size_t len = size * n;
		const size_t take = (size_t)std::min<uint64_t>(len, t.want - std::min<uint64_t>(t.want, t.out->size()));
		t.out->insert(t.out->end(), data, data + take);
		return t.out->size() >= t.want ? 0 : len; // stop once the range is complete
	}

	static size_t on_header(char *data, size_t size, size_t n, void *user) {
		Transfer &t = *static_cast<Transfer *>(user);
		std::string line(data, size * n);
		if (line.rfind("HTTP/", 0) == 0) {
			t.headers.clear(); // only the final response describes the bytes
			const size_t space = line.find(' ');
			t.status = space == std::string::npos ? 0 : std::strtol(line.c_str() + space + 1, nullptr, 10);
		}
		if (t.headers.size() < MAX_HEADERS) t.headers += line.substr(0, MAX_HEADERS - t.headers.size());
		return size * n;
	}

	static int on_progress(void *user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
		return *static_cast<Transfer *>(user)->cancel ? 1 : 0;
	}

	std::string url_;
	int redirects_ = 0;
	CURL *curl_ = nullptr;
	std::vector<std::string> header_list_;
	curl_slist *headers_ = nullptr;
};

} // namespace

std::unique_ptr<RangeConnection> open_range(const std::string &url, const std::vector<std::string> &headers) {
	return std::unique_ptr<RangeConnection>(new CurlRange(url, headers));
}

} // namespace http
