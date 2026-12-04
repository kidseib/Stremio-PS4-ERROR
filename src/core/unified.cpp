#include "unified.h"

#include "../providers/provider.h"

#include <algorithm>
#include <set>

namespace unified {

bool included(const providers::Connection &connection, const profile_controls::Settings &settings) {
	if (!settings.unified_home) return false;
	if (!connection.enabled || !settings.unified_service(connection.id)) return false;
	if (!settings.can_open_service(connection.id)) return false;
	return providers::supports(connection, providers::CAP_UNIFIED);
}

std::vector<const providers::Connection *> selected(const providers::Store &store,
		const profile_controls::Settings &settings) {
	std::vector<const providers::Connection *> out;
	if (!settings.unified_home) return out;
	for (const providers::Connection &connection : store.all()) {
		if (included(connection, settings)) out.push_back(&connection);
	}
	std::stable_sort(out.begin(), out.end(),
			[](const providers::Connection *a, const providers::Connection *b) { return a->order < b->order; });
	return out;
}

std::vector<Entry> merge(const std::vector<std::vector<Entry>> &sources, std::size_t limit) {
	std::vector<Entry> out;
	std::set<std::string> seen;
	std::size_t longest = 0;
	for (const auto &source : sources) longest = std::max(longest, source.size());
	for (std::size_t i = 0; i < longest && out.size() < limit; i++) {
		for (const auto &source : sources) {
			if (i >= source.size()) continue;
			const Entry &entry = source[i];
			if (entry.connection_id.empty() || entry.item_id.empty()) continue;
			const std::string key = entry.connection_id + "\n" + entry.item_id;
			if (!seen.insert(key).second) continue;
			out.push_back(entry);
			if (out.size() >= limit) break;
		}
	}
	return out;
}

std::string signature(const std::vector<const providers::Connection *> &connections) {
	std::string out;
	for (const providers::Connection *connection : connections) {
		if (!connection) continue;
		out += connection->id + ":" + connection->base_url + ":" + connection->user_id + ";";
	}
	return out;
}

} // namespace unified
