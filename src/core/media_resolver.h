// One provider-neutral media resolver (1.8.2).
//
// Home, Search, Library, Details and Play Best all ask the same question: "where
// can this title actually play?" This module answers it for every eligible
// connected provider, with the same identity rules everywhere:
//
//   * an IMDb/TMDb id on both sides + the same media type (and season/episode
//     for an episode) is a confident match;
//   * without an id, only an exact case-folded title, the same type and a known,
//     equal year counts, and it is marked TITLE_ONLY so the UI must confirm it;
//   * a provider that answers with a different id, type, season or episode is
//     never merged or substituted.
//
// It asks at most six permitted, enabled connections, one id lookup or one
// server-side title search each (never a library walk), and ignores answers
// after its caller is gone.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace media_resolver {

enum class Confidence {
	IDENTIFIED, // matched by a shared provider id, a confirmed mapping, or series id
	TITLE_ONLY, // exact title + type + equal known year: ask before playing
	CANDIDATE,  // exact title + type but a year is unknown: ask, then remember
};

struct Target {
	std::string meta_id; // Stremio meta id (any shape, including custom add-on ids)
	std::string imdb_id; // "tt…" when known
	std::string tmdb_id;
	std::string title;
	std::string type; // "movie", "series", "episode"
	int year = 0;
	int season = -1, episode = -1;
	int64_t resume_ticks = 0; // Stremio's saved position, transferred on match
};

struct Source {
	std::string connection_id, label, item_id, type, matched_by; // "imdb", "tmdb", "title"
	std::string series_id; // the series an episode belongs to, for autoplay
	// The certification this source was admitted with. The UI re-checks it at
	// play time, so a server-only title without a Stremio meta is still gated on
	// the rating the server actually reported.
	std::string rating;
	// The library this source was admitted from (for an episode, its series').
	// The play path re-checks it, so a rule changed while a screen is open still
	// applies to a source that was listed under the old rules.
	std::string library_id;
	int season = -1, episode = -1;
	int64_t resume_ticks = 0;
	Confidence confidence = Confidence::IDENTIFIED;
};

struct Outcome {
	std::vector<Source> sources;
	std::string note; // why nothing matched, when nothing did
	bool any_identified() const;
	bool empty() const { return sources.empty(); }
};

using Done = std::function<void(Outcome)>;

// True only for a strict metadata fallback: same folded title, same kind of
// title, and both years known and equal. Deliberately refuses remakes and
// unknown years instead of guessing.
bool title_only_match(const Target &target, const std::string &name, const std::string &type, int year);

// "tt" followed by 7-10 digits and nothing else. Episode meta ids such as
// "tt1234567:1:2" are not IMDb ids and must never be sent to an id lookup.
bool valid_imdb_id(const std::string &id);

// The first four-digit year in text such as "2024  ·  2h 14m": 0 when absent.
int year_from_text(const std::string &text);

// Asks the eligible providers. A previously confirmed mapping (see
// confirmed_matches) is fetched by its own id and counts as IDENTIFIED; the
// rest fall back to an id lookup, or one bounded title search. `alive` cancels
// silently when the caller goes away; `done` runs once, on the thread that
// polled the last answer.
void resolve(const Target &target, std::weak_ptr<int> alive, Done done);

// Deterministic, provider-neutral order: identified before title-only, then a
// saved position (resume is a real user preference), then label. Stremio is not
// ranked specially here; its own streams are ranked by smart:: beside this list.
void rank(Outcome &outcome);

// Play Best's provider-neutral choice between an identified server copy and the
// best add-on stream. A saved position always wins; an add-on's own top pick
// wins next; otherwise a known, on-server copy is preferred over an equally
// compatible swarm stream. Stremio is not preferred merely for being Stremio.
bool prefer_native_playback(bool native_identified, int64_t native_resume_ticks, bool has_stream,
                bool stream_recommended);

std::string describe(const Outcome &outcome); // "2 servers · 1 matched by title"

} // namespace media_resolver
