#include "diagnostics.h"

#include "failure.h"
#include "../platform/platform.h"
#include "../platform/threads.h"

#include <deque>

namespace diagnostics {
namespace {
struct Entry {
	int64_t time;
	Event event;
	int first, second, third;
};
threads::Mutex mutex;
std::deque<Entry> events;
// Recent failed attempts, sanitized. Text is limited to a source label; the
// numbers carry the stage, HTTP status and transport code.
struct Attempt {
	int64_t time;
	std::string source;
	int stage, http_status, transport;
};
std::deque<Attempt> attempts;
constexpr size_t MaxAttempts = 40;
constexpr size_t MaxEvents = 240;
const char *const names[] = { "board", "user-http", "addons-http", "profile-http", "stream-http",
	"stream-result", "range-probe", "range-failure", "playback-start", "playback-state", "playback-end",
	"image-cache", "video-upload", "video-format", "video-no-frame", "frame-timing" };
} // namespace

namespace {
std::string sanitize_source(const std::string &label) {
	std::string out;
	for (unsigned char c : label) {
		if (out.size() >= 24) break;
		const bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
				c == ' ' || c == '.' || c == '-' || c == '_';
		out += safe ? (char)c : '?';
	}
	if (out.empty()) out = "unknown";
	return out;
}
} // namespace

void record_attempt(const std::string &source_label, int stage, int http_status, int transport_code) {
	threads::Lock lock(mutex);
	if (attempts.size() == MaxAttempts) attempts.pop_front();
	attempts.push_back({ platform::unix_time(), sanitize_source(source_label), stage, http_status, transport_code });
}

void record(Event event, int first, int second, int third) {
	threads::Lock lock(mutex);
	if (events.size() == MaxEvents) events.pop_front();
	events.push_back({ platform::unix_time(), event, first, second, third });
}

std::string snapshot() {
	threads::Lock lock(mutex);
	std::string out;
	// Stage counts, never message text: a diagnostics export can be pasted into
	// an issue without carrying URLs or tokens.
	if (const std::string stages = failure::summary(); !stages.empty()) out += "failures " + stages + "\n";
	for (const Attempt &a : attempts) {
		out += std::to_string(a.time) + " attempt source=\"" + a.source + "\" stage=" + std::to_string(a.stage) +
				" http=" + std::to_string(a.http_status) + " transport=" + std::to_string(a.transport) + "\n";
	}
	for (const Entry &e : events) {
		out += std::to_string(e.time) + " " + names[static_cast<int>(e.event)] + " " +
				std::to_string(e.first) + " " + std::to_string(e.second) + " " + std::to_string(e.third) + "\n";
	}
	return out;
}

void clear() {
	threads::Lock lock(mutex);
	events.clear();
	attempts.clear();
}
} // namespace diagnostics
