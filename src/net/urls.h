// URL helpers: redirect policy and log sanitising for the HTTP backends, plus
// the percent-encoders shared by Stremio catalog URLs, magnet tracker fields
// and Jellyfin query values. Platform-independent (unit tested).
#pragma once

#include <string>
#include <vector>

namespace urls {

// "scheme://host[:port]", lowercased, without any "user:pass@".
std::string origin(const std::string &url);

// Authorization, Cookie and Proxy-Authorization ("Name: value"). Like browsers
// and curl, the app drops these when a redirect leaves the original origin.
bool is_credential_header(const std::string &header);

// `headers` for a request to `to` that was redirected from `from`: all of them
// on the same origin, else all but the credential headers.
std::vector<std::string> redirect_headers(const std::string &from, const std::string &to,
		const std::vector<std::string> &headers);

// Resolve an HTTP Location against the request URL. Returns empty for invalid
// URLs, credential-bearing locations, or non-HTTP schemes.
std::string resolve_http_redirect(const std::string &base, const std::string &location);

// The URL as it may appear in the log: origin and last path segment only.
// Debrid links and add-on URLs carry account keys in the path or the query.
std::string for_log(const std::string &url);

// Percent-encode a URI component like JavaScript's encodeURIComponent:
// letters, digits and - _ . ! ~ * ' ( ) stay, everything else becomes %XX.
// This is stremio-core's URI_COMPONENT_ENCODE_SET (see models::uri_encode).
std::string encode_component(const std::string &text);

// Percent-encode every byte except the RFC 3986 unreserved characters
// (letters, digits and - _ . ~). Used for the query values Prism builds
// itself: magnet tracker fields and Jellyfin search terms.
std::string encode_unreserved(const std::string &text);

} // namespace urls
