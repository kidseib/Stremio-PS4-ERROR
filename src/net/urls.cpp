#include "urls.h"

#include <cctype>
#include <cstring>

namespace urls {
namespace {

// ASCII letters and digits only. isalnum() depends on the process locale, and
// a URL escape must not change with it.
bool ascii_alnum(unsigned char c) {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

// Shared by encode_component and encode_unreserved: `keep` lists the
// characters that are copied through instead of percent-encoded.
std::string percent_encode(const std::string &text, const char *keep) {
	static const char *hex = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : text) {
		if (ascii_alnum(c) || (c != 0 && strchr(keep, c))) {
			out += (char)c;
		} else {
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		}
	}
	return out;
}

std::string lower(std::string s) {
	for (char &c : s) c = (char)tolower((unsigned char)c);
	return s;
}

// Where the authority ("user@host:port") starts and ends.
void authority(const std::string &url, size_t &from, size_t &to) {
	const size_t scheme = url.find("://");
	from = scheme == std::string::npos ? 0 : scheme + 3;
	to = url.find_first_of("/?#", from);
	if (to == std::string::npos) to = url.size();
}

} // namespace

std::string origin(const std::string &url) {
	size_t from, to;
	authority(url, from, to);
	std::string host = url.substr(from, to - from);
	const size_t at = host.rfind('@');
	if (at != std::string::npos) host.erase(0, at + 1);
	return lower(url.substr(0, from) + host);
}

bool is_credential_header(const std::string &header) {
	const size_t colon = header.find(':');
	if (colon == std::string::npos) return false;
	std::string name = lower(header.substr(0, colon));
	while (!name.empty() && name.back() == ' ') name.pop_back();
	// Provider tokens are credentials too: a redirect to another origin must not
	// carry the Jellyfin session with it.
	return name == "authorization" || name == "cookie" || name == "proxy-authorization" ||
			name == "x-emby-token" || name == "x-mediabrowser-token" || name == "x-plex-token";
}

std::vector<std::string> redirect_headers(const std::string &from, const std::string &to,
		const std::vector<std::string> &headers) {
	if (origin(from) == origin(to)) return headers;
	std::vector<std::string> kept;
	for (const std::string &h : headers) {
		if (!is_credential_header(h)) kept.push_back(h);
	}
	return kept;
}

std::string resolve_http_redirect(const std::string &base, const std::string &location) {
	if (location.empty() || location.find_first_of("\r\n\t \\") != std::string::npos) return "";
	std::string ref = location.substr(0, location.find('#'));
	if (ref.empty()) return "";
	const std::string base_origin = origin(base);
	const size_t base_scheme_end = base.find(':');
	if (base_scheme_end == std::string::npos) return "";
	if (ref.compare(0, 2, "//") == 0) ref = base.substr(0, base_scheme_end + 1) + ref;

	const size_t colon = ref.find(':');
	if (colon < ref.find_first_of("/?")) {
		if (ref.compare(0, 7, "http://") != 0 && ref.compare(0, 8, "https://") != 0) return "";
		size_t from, to;
		authority(ref, from, to);
		if (from == to || ref.substr(from, to - from).find('@') != std::string::npos) return "";
		return ref;
	}
	size_t from, to;
	authority(base, from, to);
	const std::string path = base.substr(to, base.find_first_of("?#", to) - to);
	if (ref.front() == '?') return base_origin + (path.empty() ? "/" : path) + ref;
	if (ref.front() != '/') ref = path.substr(0, path.rfind('/') + 1) + ref;

	const size_t query = ref.find('?');
	const std::string new_path = ref.substr(0, query);
	std::vector<std::string> segments;
	size_t start = new_path.front() == '/' ? 1 : 0;
	while (start <= new_path.size()) {
		const size_t slash = new_path.find('/', start);
		auto segment = new_path.substr(start, slash - start);
		if (segment == "..") {
			if (!segments.empty()) segments.pop_back();
		} else if (segment != ".") {
			segments.push_back(std::move(segment));
		}
		if (slash == std::string::npos) break;
		start = slash + 1;
	}
	std::string normalized = base_origin;
	if (segments.empty()) normalized += "/";
	for (const auto &segment : segments) normalized += "/" + segment;
	if (new_path.size() >= 2 && (new_path.compare(new_path.size() - 2, 2, "/.") == 0 ||
			(new_path.size() >= 3 && new_path.compare(new_path.size() - 3, 3, "/..") == 0)) &&
			normalized.back() != '/') normalized += '/';
	return normalized + (query == std::string::npos ? "" : ref.substr(query));
}

std::string for_log(const std::string &url) {
	size_t from, to;
	authority(url, from, to);
	size_t end = url.find_first_of("?#", to);
	if (end == std::string::npos) end = url.size();
	const std::string path = url.substr(to, end - to);
	std::string out = origin(url);
	const size_t last = path.rfind('/');
	if (last == std::string::npos || last + 1 == path.size()) return out + (path.size() > 1 ? "/…/" : path);
	return out + (last == 0 ? "/" : "/…/") + path.substr(last + 1);
}

std::string encode_component(const std::string &text) { return percent_encode(text, "-_.!~*'()"); }

std::string encode_unreserved(const std::string &text) { return percent_encode(text, "-_.~"); }

} // namespace urls
