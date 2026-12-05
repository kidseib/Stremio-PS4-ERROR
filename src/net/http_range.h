// Helpers shared by the PS4 and desktop byte-range backends.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string_view>

namespace http {

inline std::string_view response_header(std::string_view headers, std::string_view name) {
	std::string_view value;
	bool found = false;
	while (!headers.empty()) {
		const size_t newline = headers.find('\n');
		auto line = headers.substr(0, newline);
		headers.remove_prefix(newline == std::string_view::npos ? headers.size() : newline + 1);
		if (line.size() <= name.size() || line[name.size()] != ':') continue;
		const auto field = line.substr(0, name.size());
		if (!std::equal(field.begin(), field.end(), name.begin(), [](char a, char b) {
				return std::tolower(static_cast<unsigned char>(a)) == b;
			})) continue;
		if (found) return {}; // ambiguous headers cannot describe one byte range
		found = true;
		line.remove_prefix(name.size() + 1);
		const size_t first = line.find_first_not_of(" \t\r");
		if (first == std::string_view::npos) continue;
		value = line.substr(first, line.find_last_not_of(" \t\r") + 1 - first);
	}
	return value;
}

inline bool read_decimal(std::string_view &text, uint64_t &value) {
	value = 0;
	size_t consumed = 0;
	for (char c : text) {
		if (c < '0' || c > '9') break;
		const unsigned digit = c - '0';
		if (value > (UINT64_MAX - digit) / 10) return false;
		value = value * 10 + digit;
		consumed++;
	}
	text.remove_prefix(consumed);
	return consumed != 0;
}

inline uint64_t content_length(std::string_view headers) {
	auto value = response_header(headers, "content-length");
	uint64_t size = 0;
	return read_decimal(value, size) && value.empty() ? size : 0;
}

// Returns the file size for a single, exact range of a known-size resource.
// The last request may extend past EOF; the returned end must be clipped to it.
inline uint64_t validated_range_total(std::string_view headers, uint64_t start, uint64_t end) {
	auto value = response_header(headers, "content-range");
	constexpr std::string_view prefix = "bytes ";
	if (value.substr(0, prefix.size()) != prefix || end < start) return 0;
	value.remove_prefix(prefix.size());
	uint64_t first, last, total;
	if (!read_decimal(value, first) || value.empty() || value.front() != '-') return 0;
	value.remove_prefix(1);
	if (!read_decimal(value, last) || value.empty() || value.front() != '/') return 0;
	value.remove_prefix(1);
	if (!read_decimal(value, total) || !value.empty() || !total || first != start || first > last) return 0;
	return last == std::min(end, total - 1) ? total : 0;
}

} // namespace http
