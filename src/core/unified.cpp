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

// Folds ASCII case, turns punctuation into separators and drops one leading
// article. Non-ASCII bytes are kept as they are: no locale-dependent folding
// can silently equate two different titles.
std::string normalized_title(const std::string &title) {
	std::string out;
	out.reserve(title.size());
	bool separator = true;
	for (unsigned char c : title) {
		if (c >= 0x80) {
			out.push_back((char)c);
			separator = false;
		} else if (std::isalnum(c)) {
			out.push_back((char)std::tolower(c));
			separator = false;
		} else if (!separator) {
			out.push_back(' ');
			separator = true;
		}
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	for (const char *article : { "the ", "a ", "an " }) {
		const std::string prefix(article);
		if (out.size() > prefix.size() && out.compare(0, prefix.size(), prefix) == 0) {
			out.erase(0, prefix.size());
			break;
		}
	}
	return out;
}

bool episode(const Item &item) { return item.type == "episode" || item.season >= 0 || item.episode > 0; }

std::string series_key(const Item &item) {
	if (!item.series_imdb_id.empty()) return "imdb:" + item.series_imdb_id;
	if (!item.series_tmdb_id.empty()) return "tmdb:" + item.series_tmdb_id;
	if (!item.series_tvdb_id.empty()) return "tvdb:" + item.series_tvdb_id;
	if (item.kind == Kind::STREMIO) {
		// A Stremio library entry for a series is keyed by the series meta id.
		if (item.imdb_id.rfind("tt", 0) == 0) return "imdb:" + item.imdb_id;
		if (!item.tmdb_id.empty()) return "tmdb:" + item.tmdb_id;
		if (!item.tvdb_id.empty()) return "tvdb:" + item.tvdb_id;
	}
	return std::string(); // server-local series ids never match another source
}

// -1: no shared namespace, 0: both known but different, 1: both known and equal.
int id_relation(const std::string &a, const std::string &b) {
	if (a.empty() || b.empty()) return -1;
	return a == b ? 1 : 0;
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

namespace {
// A trailing bracket note, "(US)", "(2005)", "[UK]": where it starts and its
// own key. npos and an empty note when the title has none.
size_t bracket_note_start(const std::string &title, std::string &note) {
	note.clear();
	const size_t end = title.find_last_not_of(" \t");
	if (end == std::string::npos) return std::string::npos;
	const char close = title[end];
	if (close != ')' && close != ']') return std::string::npos;
	const size_t start = title.rfind(close == ')' ? '(' : '[', end - 1);
	if (start == std::string::npos) return std::string::npos;
	note = normalized_title(title.substr(start + 1, end - start - 1));
	return start;
}

// The key without the word "and": "zack and cody" and "zack & cody" are the
// same title on two sources that punctuate it differently.
std::string without_and(const std::string &key) {
	std::string out;
	size_t start = 0;
	while (start <= key.size()) {
		const size_t space = key.find(' ', start);
		const std::string token = key.substr(start, space == std::string::npos ? std::string::npos : space - start);
		if (token != "and") {
			if (!out.empty()) out += ' ';
			out += token;
		}
		if (space == std::string::npos) break;
		start = space + 1;
	}
	return out;
}
} // namespace

std::string title_key(const std::string &title) {
	std::string note;
	const size_t start = bracket_note_start(title, note);
	std::string key = normalized_title(start == std::string::npos ? title : title.substr(0, start));
	// "Marvel's Daredevil" is "Daredevil" on sources that drop the brand.
	for (const char *brand : { "marvel s ", "marvels " }) {
		const std::string prefix(brand);
		if (key.size() > prefix.size() && key.compare(0, prefix.size(), prefix) == 0) {
			key.erase(0, prefix.size());
			break;
		}
	}
	return key;
}

bool titles_agree(const std::string &a, const std::string &b) {
	const std::string ta = title_key(a), tb = title_key(b);
	if (ta.empty() || tb.empty()) return false;
	// "The Office (US)" and "The Office (UK)" are two shows, not one. A note on
	// only one side ("The Office" against "The Office (US)") is a naming habit.
	std::string na, nb;
	bracket_note_start(a, na);
	bracket_note_start(b, nb);
	if (!na.empty() && !nb.empty() && na != nb) return false;
	return ta == tb || without_and(ta) == without_and(tb);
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
	if (!item.tvdb_id.empty()) return "tvdb:" + item.tvdb_id;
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
	// A conflicting id in any shared namespace vetoes a match, even when the
	// names agree: two different films can share a title and a year.
	const int imdb = id_relation(a.imdb_id, b.imdb_id);
	const int tmdb = id_relation(a.tmdb_id, b.tmdb_id);
	const int tvdb = id_relation(a.tvdb_id, b.tvdb_id);
	if (imdb == 0 || tmdb == 0 || tvdb == 0) return false;
	if (imdb == 1 || tmdb == 1 || tvdb == 1) {
		// A shared id is not enough when the names are two different shows. A
		// server item can carry another show's id (a metadata mix-up, seen on
		// real servers), and merging them let a card play the other show's copy.
		if (!a.title.empty() && !b.title.empty() && !titles_agree(a.title, b.title)) return false;
		return true;
	}
	// No shared id namespace (or one side has no ids at all): a normalized
	// title with the same year and type is the only remaining evidence.
	// A missing year never matches, because "Dune" alone is ambiguous.
	if (a.year <= 0 || b.year <= 0 || a.year != b.year) return false;
	const std::string ta = title_key(a.title), tb = title_key(b.title);
	return !ta.empty() && ta == tb;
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
                        // The primary may be an id-less Stremio entry. Comparing only it would
                        // let two server copies with conflicting ids join the same group on
                        // title and year; every source must agree before merging.
                        bool conflicts = false;
                        for (const Item &existing : candidate.sources) {
                                if (!same_title(existing, item)) {
                                        conflicts = true;
                                        break;
                                }
                        }
                        if (conflicts) continue;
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
