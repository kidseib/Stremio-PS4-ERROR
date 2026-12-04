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
constexpr size_t MaxEvents = 240;
const char *const names[] = { "board", "user-http", "addons-http", "profile-http", "stream-http",
	"stream-result", "range-probe", "range-failure", "playback-start", "playback-state", "playback-end" };
} // namespace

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
	for (const Entry &e : events) {
		out += std::to_string(e.time) + " " + names[static_cast<int>(e.event)] + " " +
				std::to_string(e.first) + " " + std::to_string(e.second) + " " + std::to_string(e.third) + "\n";
	}
	return out;
}

void clear() {
	threads::Lock lock(mutex);
	events.clear();
}
} // namespace diagnostics
