#include "unified.h"

#include "../providers/provider.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace unified {
namespace {

std::string lower(const std::string &text) {
	std::string out = text;
	std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return out;
}

std::string trim(const std::string &text) {
	size_t a = 0, b = text.size();
	while (a < b && std::isspace((unsigned char)text[a])) a++;
	while (b > a && std::isspace((unsigned char)text[b - 1])) b--;
	return text.substr(a, b - a);
}

bool episode(const Item &item) { return item.type == "episode" || item.season >= 0 || item.episode > 0; }

std::string series_key(const Item &item) {
	if (!item.series_imdb_id.empty()) return "imdb:" + item.series_imdb_id;
	if (item.kind == Kind::STREMIO && item.imdb_id.rfind("tt", 0) == 0) return "imdb:" + item.imdb_id;
	return std::string(); // server-local series ids never match another source
}

} // namespace

bool included(const providers::Connection &connection, const profile_controls::Settings &settings) {
	// 1.8.5: Prism's Home and Library include every eligible service; inclusion
	// is not a second opt-in. The profile's access policy is still the gate:
	// a blocked service is never asked, and disabled services are ignored.
	if (!connection.enabled) return false;
	if (!settings.can_open_service(connection.id)) return false;
	return providers::supports(connection, providers::CAP_UNIFIED);
}

std::vector<const providers::Connection *> selected(const providers::Store &store,
		const profile_controls::Settings &settings) {
	std::vector<const providers::Connection *> out;
	for (const providers::Connection &connection : store.all()) {
		if (included(connection, settings)) out.push_back(&connection);
	}
	std::stable_sort(out.begin(), out.end(),
			[](const providers::Connection *a, const providers::Connection *b) { return a->order < b->order; });
	return out;
}

std::string identity_of(const Item &item) {
	if (episode(item)) {
		if (item.season < 0 || item.episode <= 0) return std::string(); // a special without numbering
		const std::string series = series_key(item);
		if (series.empty()) return std::string();
		return series + ":s" + std::to_string(item.season) + "e" + std::to_string(item.episode);
	}
	if (!item.imdb_id.empty()) return "imdb:" + item.imdb_id;
	if (!item.tmdb_id.empty()) return "tmdb:" + item.tmdb_id;
	return std::string();
}

bool same_title(const Item &a, const Item &b) {
	if (episode(a) != episode(b)) return false;
	if (!episode(a) && lower(a.type) != lower(b.type)) return false;
	if (episode(a)) {
		if (a.season != b.season || a.episode != b.episode) return false;
		const std::string sa = series_key(a), sb = series_key(b);
		if (sa.empty() || sb.empty()) return false; // an episode identity must name its series
		return sa == sb;
	}
	// Conflicting ids veto a match even when the names agree.
	if (!a.imdb_id.empty() && !b.imdb_id.empty() && a.imdb_id != b.imdb_id) return false;
	if (!a.tmdb_id.empty() && !b.tmdb_id.empty() && a.tmdb_id != b.tmdb_id) return false;
	if (!a.imdb_id.empty() && !b.imdb_id.empty()) return true;
	if (!a.tmdb_id.empty() && !b.tmdb_id.empty()) return true;
	// One side identified, the other not: not confident enough to merge.
	if (!a.imdb_id.empty() || !b.imdb_id.empty() || !a.tmdb_id.empty() || !b.tmdb_id.empty()) return false;
	const std::string ta = trim(lower(a.title)), tb = trim(lower(b.title));
	if (ta.empty() || ta != tb) return false;
	if (a.year <= 0 || b.year <= 0 || a.year != b.year) return false;
	return lower(a.type) == lower(b.type);
}

std::vector<Group> group(const std::vector<Item> &items, std::size_t limit) {
	std::vector<Group> groups;
	std::set<std::string> seen;
	for (const Item &item : items) {
		if (groups.size() >= limit) break;
		const std::string id = identity_of(item) + "|" + item.connection_id + "|" + item.item_id;
		if (!seen.insert(id).second) continue; // the same source answered twice
		bool merged = false;
		for (Group &candidate : groups) {
			if (!same_title(candidate.primary, item)) continue;
			candidate.sources.push_back(item);
			merged = true;
			break;
		}
		if (merged) continue;
		Group g;
		g.primary = item;
		g.sources.push_back(item);
		groups.push_back(std::move(g));
	}
	return groups;
}

std::string signature(const std::vector<const providers::Connection *> &connections, bool stremio) {
	std::string out = stremio ? "stremio;" : "";
	for (const providers::Connection *connection : connections) {
		if (!connection) continue;
		out += connection->id + ":" + connection->base_url + ":" + connection->user_id + ";";
	}
	return out;
}

} // namespace unified
