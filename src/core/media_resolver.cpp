#include "media_resolver.h"

#include "confirmed_matches.h"

#include "access_policy.h"
#include "unified.h"

#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "profile_controls.h"

#include <algorithm>
#include <cctype>

namespace media_resolver {
namespace {

std::string fold(const std::string &text) {
	std::string out;
	out.reserve(text.size());
	for (unsigned char c : text) out += (char)std::tolower(c);
	return out;
}

bool is_movie_type(const std::string &type) { return type == "movie" || type == "Movie"; }
bool is_series_type(const std::string &type) { return type == "series" || type == "Series"; }
bool is_episode_type(const std::string &type) { return type == "episode" || type == "Episode"; }

bool usable_imdb(const std::string &id) {
	return valid_imdb_id(id);
}

std::string item_kind(const jellyfin::Item &item) {
	if (item.is_episode()) return "episode";
	if (item.is_series()) return "series";
	return "movie";
}

// One target answer per connection; the series case needs a second request.
struct Pending {
	int left = 0;
	Outcome outcome;
	bool finished = false;
	bool filtered = false; // a match existed but this profile's rules hid it
};

void add_source(const providers::Connection &connection, const jellyfin::Item &item, const char *matched_by,
		Confidence confidence, int64_t resume_ticks, Outcome &outcome) {
	Source source;
	source.connection_id = connection.id;
	source.label = connection.label.empty() ? "Server" : connection.label;
	source.item_id = item.id;
	source.series_id = item.series_id;
	source.rating = item.official_rating;
	source.library_id = item.library_id;
	source.type = item_kind(item);
	source.matched_by = matched_by;
	source.season = item.season;
	source.episode = item.episode;
	source.resume_ticks = resume_ticks;
	source.confidence = confidence;
	outcome.sources.push_back(std::move(source));
}

// An identifier lookup is still the server's answer, not proof. When the
// request carried an IMDb id, only that id may match: a server that ignores the
// filter (or reports no ids) must not fall back to title/year and hand back a
// different show. A matching id on an item with another show's name is refused
// too: a server item can carry the wrong id (The Suite Life of Zack & Cody vs
// The Suite Life on Deck), and playing it would open the wrong show. Without
// an id, the strict title/year check is the fallback.
bool lookup_agrees(const Target &target, const jellyfin::Item &item, const std::string &imdb) {
        if (!imdb.empty()) {
                if (item.imdb_id != imdb) return false;
                return target.title.empty() || unified::titles_agree(target.title, item.name);
        }
        Target titled = target;
        if (is_episode_type(target.type)) titled.type = "series";
        return title_only_match(titled, item.name, item_kind(item), item.year);
}

const jellyfin::Item *pick_item(const std::vector<jellyfin::Item> &items, const Target &target,
                const std::string &imdb) {
	const bool want_series = is_series_type(target.type) || is_episode_type(target.type);
	for (const jellyfin::Item &item : items) {
		if (want_series != item.is_series()) continue;
		if (!want_series && item.is_episode()) continue;
		if (lookup_agrees(target, item, imdb)) return &item;
	}
	return nullptr;
}

} // namespace

bool valid_imdb_id(const std::string &id) {
        if (id.size() < 9 || id.size() > 12 || id[0] != 't' || id[1] != 't') return false;
        for (size_t i = 2; i < id.size(); i++) {
                if (!std::isdigit((unsigned char)id[i])) return false;
        }
        return true;
}

bool Outcome::any_identified() const {
	for (const Source &source : sources) {
		if (source.confidence == Confidence::IDENTIFIED) return true;
	}
	return false;
}

int year_from_text(const std::string &text) {
	for (size_t i = 0; i + 4 <= text.size(); i++) {
		bool digits = true;
		for (size_t j = 0; j < 4; j++) digits = digits && std::isdigit((unsigned char)text[i + j]);
		if (!digits) continue;
		const int year = std::stoi(text.substr(i, 4));
		// Plausible release years only; a resolution or runtime is not a year.
		if (year >= 1870 && year <= 2100) return year;
	}
	return 0;
}

bool title_only_match(const Target &target, const std::string &name, const std::string &type, int year) {
	if (target.title.empty() || name.empty()) return false;
	if (target.year <= 0 || year <= 0 || target.year != year) return false;
	const bool same_kind = (is_movie_type(target.type) && !is_series_type(type) && !is_episode_type(type)) ||
			(is_series_type(target.type) && is_series_type(type));
	return same_kind && unified::titles_agree(target.title, name);
}

// A candidate is the same title and kind with at least one unknown year. It is
// never merged or resumed automatically; the UI asks the owner, and a confirmed
// answer is stored by confirmed_matches so the next visit is IDENTIFIED.
bool candidate_match(const Target &target, const std::string &name, const std::string &type, int year) {
	if (target.title.empty() || name.empty()) return false;
	if (target.year > 0 && year > 0) return false; // both known: title_only_match decides
	const bool same_kind = (is_movie_type(target.type) && !is_series_type(type) && !is_episode_type(type)) ||
			(is_series_type(target.type) && is_series_type(type));
	return same_kind && unified::titles_agree(target.title, name);
}


void rank(Outcome &outcome) {
	std::stable_sort(outcome.sources.begin(), outcome.sources.end(), [](const Source &a, const Source &b) {
		if (a.confidence != b.confidence) return a.confidence == Confidence::IDENTIFIED;
		if ((a.resume_ticks > 0) != (b.resume_ticks > 0)) return a.resume_ticks > 0;
		if (a.resume_ticks != b.resume_ticks) return a.resume_ticks > b.resume_ticks;
		return a.label < b.label;
	});
}

std::string describe(const Outcome &outcome) {
	if (outcome.sources.empty()) return outcome.note.empty() ? "No other source" : outcome.note;
	size_t title_only = 0, candidates = 0;
	for (const Source &source : outcome.sources) {
		title_only += source.confidence == Confidence::TITLE_ONLY;
		candidates += source.confidence == Confidence::CANDIDATE;
	}
	std::string text = std::to_string(outcome.sources.size()) +
			(outcome.sources.size() == 1 ? " source" : " sources");
	if (title_only > 0) text += " · " + std::to_string(title_only) + " matched by title";
	if (candidates > 0) text += " · " + std::to_string(candidates) + " to confirm";
	return text;
}

void resolve(const Target &target, std::weak_ptr<int> alive, Done done) {
	const profile_controls::Settings &rules = profile_controls::current();
	std::vector<const providers::Connection *> eligible;
	for (const providers::Connection &connection : providers::store().all()) {
		if (!connection.enabled) continue;
		if (!rules.can_open_service(connection.id)) continue;
		if (!providers::supports(connection, providers::CAP_PLAY)) continue;
		eligible.push_back(&connection);
	}
	if (eligible.empty()) {
		Outcome none;
		none.note = "No service is permitted for this profile.";
		done(std::move(none));
		return;
	}
	// Library allowlists are enforced per item below (and again for a series'
	// episodes): an item whose provenance cannot be proven is refused there.
	// Refusing every server up front would disable Play Best for the whole
	// household as soon as one library is hidden, even for titles that are in
	// an allowed library.
	auto pending = std::make_shared<Pending>();
	pending->left = (int)eligible.size();
	const bool has_imdb = usable_imdb(target.imdb_id) || usable_imdb(target.meta_id);
	const std::string imdb = usable_imdb(target.imdb_id) ? target.imdb_id : target.meta_id;
	if (!has_imdb && (target.title.empty() || target.year <= 0)) {
		Outcome none;
		none.note = "This title has no id or year to match on.";
		done(std::move(none));
		return;
	}

	auto finish = [pending, alive, done]() {
		if (alive.expired() || pending->finished) return;
		if (--pending->left > 0) return;
		pending->finished = true;
		rank(pending->outcome);
		if (pending->outcome.sources.empty() && pending->outcome.note.empty()) {
			pending->outcome.note = pending->filtered
					? "A match exists, but this profile's rules hide it."
					: "None of your services has this title.";
		}
		done(std::move(pending->outcome));
	};

	auto accept = [pending, target, alive, finish](const providers::Connection &connection,
			const jellyfin::Item &item, const char *matched_by, Confidence confidence) {
		if (alive.expired()) return;
		const profile_controls::Settings &rules = profile_controls::current();
		if (!access_policy::rating_allowed(rules, item.official_rating) ||
				!access_policy::library_id_allowed(rules, connection.id, item.library_id)) {
			pending->filtered = true;
			finish();
			return;
		}
		// A saved position travels only to the same episode, never to a different
		// cut or a neighbouring episode.
		const bool exact_episode = is_episode_type(target.type) ||
				(is_series_type(target.type) && target.season >= 0 && target.episode > 0);
		if (exact_episode && (!item.is_episode() || item.season != target.season ||
				item.episode != target.episode)) {
			finish();
			return;
		}
		add_source(connection, item, matched_by, confidence,
				confidence == Confidence::IDENTIFIED ? target.resume_ticks : 0,
				pending->outcome);
		finish();
	};

	for (const providers::Connection *c : eligible) {
		const providers::Connection connection = *c;
		auto handled = [pending, target, alive, finish, connection, accept, imdb](bool ok,
				std::vector<jellyfin::Item> &items, const std::string &error) {
			if (alive.expired()) return;
			if (!ok) {
				if (pending->outcome.note.empty()) pending->outcome.note = error;
				finish();
				return;
			}
			const jellyfin::Item *item = pick_item(items, target, imdb);
			if (!item) {
				finish();
				return;
			}
			const bool exact = !imdb.empty() && item->imdb_id == imdb;
			const profile_controls::Settings &rules = profile_controls::current();
			if (!access_policy::library_id_allowed(rules, connection.id, item->library_id) ||
					(!item->official_rating.empty() &&
							!access_policy::rating_allowed(rules, item->official_rating))) {
				pending->filtered = true;
				finish();
				return;
			}
			if (item->is_series()) {
				if (target.season < 0) {
					finish(); // a series page has no episode to play
					return;
				}
				const int season = target.season, episode = target.episode;
				const std::string series_id = item->id;
				const std::string series_library = item->library_id;
				const std::string series_rating = item->official_rating;
				std::weak_ptr<int> guard = alive;
				jellyfin::fetch_episodes(connection, item->id,
						[guard, series_id, series_library, series_rating, season, episode, connection, accept, finish, exact](bool ok2,
								std::vector<jellyfin::Item> &episodes, const std::string &) {
							if (guard.expired()) return;
							if (ok2) {
								for (const jellyfin::Item &candidate : episodes) {
									if (candidate.is_episode() && candidate.series_id == series_id &&
										candidate.season == season && candidate.episode == episode) {
										jellyfin::Item chosen = candidate;
										// An episode's ParentId is its season, not its library:
										// carry the series' provenance so the allowlist and the
										// rating limit still apply to it.
										chosen.library_id = series_library;
										if (chosen.official_rating.empty()) chosen.official_rating = series_rating;
										accept(connection, chosen, exact ? "series" : "title",
                                                                                exact ? Confidence::IDENTIFIED : Confidence::TITLE_ONLY);
										return;
									}
								}
							}
							finish();
						});
				return;
			}
			accept(connection, *item, exact ? "imdb" : "title",
                                        exact ? Confidence::IDENTIFIED : Confidence::TITLE_ONLY);
		};
		// A mapping belongs to the profile that confirmed it. Legacy unowned
		// mappings remain on disk but require explicit reconfirmation.
		const std::string viewer = profile_controls::current().profile_id;
		const confirmed_matches::Match *confirmed = viewer.empty() ? nullptr :
				confirmed_matches::find(target.meta_id, connection.id, viewer);
		// A remembered copy whose title is another show is not this target: the
		// id it was saved under can belong to the other show. Fall through to the
		// normal lookups instead of trusting it.
		if (confirmed && !target.title.empty() && !confirmed->title.empty() &&
				!unified::titles_agree(target.title, confirmed->title))
			confirmed = nullptr;
		if (confirmed) {
			// The owner already chose this copy: ask for that exact item. The
			// remembered provenance wins over an episode's season-level ParentId.
			const confirmed_matches::Match mapping = *confirmed;
			jellyfin::fetch_item(connection, mapping.item_id,
					[pending, target, alive, finish, connection, accept, mapping](bool ok, jellyfin::Item &item,
							const std::string &error) {
						if (alive.expired()) return;
						if (!ok || item.id != mapping.item_id) {
							if (pending->outcome.note.empty()) pending->outcome.note = error;
							finish();
							return;
						}
						// The copy the server returned must carry this title's name; an
						// episode is judged by its series name.
						const std::string &found_name = item.is_episode() ? item.series_name : item.name;
						if (!target.title.empty() && !found_name.empty() &&
								!unified::titles_agree(target.title, found_name)) {
							finish();
							return;
						}
						if (!mapping.library_id.empty()) item.library_id = mapping.library_id;
						if (item.official_rating.empty() && !mapping.rating.empty()) item.official_rating = mapping.rating;
						const bool wants_episode = is_episode_type(target.type) ||
								(is_series_type(target.type) && target.season >= 0 && target.episode > 0);
						const bool different_episode = item.is_episode() &&
								(item.season != target.season || item.episode != target.episode);
						if (wants_episode && target.season >= 0 && (item.is_series() || different_episode)) {
							// The owner confirmed the series, not one episode. Resolve the
							// requested episode inside it instead of letting playback pick
							// the first episode of that series.
							const int season = target.season, episode = target.episode;
							const std::string library = item.library_id;
							const std::string rating = item.official_rating;
							std::weak_ptr<int> guard = alive;
							const std::string series_id = item.is_series() ? item.id : item.series_id;
							if (series_id.empty()) { finish(); return; }
							jellyfin::fetch_episodes(connection, series_id,
									[guard, series_id, season, episode, library, rating, connection, accept, finish](bool ok2,
										std::vector<jellyfin::Item> &episodes, const std::string &) {
										if (guard.expired()) return;
										if (ok2) {
											for (const jellyfin::Item &candidate : episodes) {
												if (candidate.is_episode() && candidate.series_id == series_id &&
										candidate.season == season && candidate.episode == episode) {
													jellyfin::Item chosen = candidate;
													chosen.library_id = library;
													if (chosen.official_rating.empty()) chosen.official_rating = rating;
													accept(connection, chosen, "confirmed", Confidence::IDENTIFIED);
													return;
												}
											}
										}
										finish();
									});
							return;
						}
						accept(connection, item, "confirmed", Confidence::IDENTIFIED);
					});
			continue;
		}
		if (has_imdb) {
			jellyfin::find_by_imdb(connection, imdb, handled);
		} else if (!target.title.empty()) {
			// Legacy custom ids: one bounded server-side search, then a strict
			// title/type/year check. Never a library walk.
			jellyfin::search(connection, target.title, 8,
					[pending, target, alive, finish, connection, accept](bool ok,
							std::vector<jellyfin::Item> &items, const std::string &error) {
						if (alive.expired()) return;
						if (!ok) {
							if (pending->outcome.note.empty()) pending->outcome.note = error;
							finish();
							return;
						}
						for (const jellyfin::Item &item : items) {
							if (is_episode_type(target.type) && item.is_series() && target.season >= 0) {
								Target series_target = target;
								series_target.type = "series";
								if (!title_only_match(series_target, item.name, "series", item.year)) continue;
								const int season = target.season, episode = target.episode;
								const std::string series_id = item.id;
								const std::string series_library = item.library_id;
								const std::string series_rating = item.official_rating;
								std::weak_ptr<int> guard = alive;
								jellyfin::fetch_episodes(connection, item.id,
										[guard, series_id, series_library, series_rating, season, episode, connection, accept, finish](bool ok2,
												std::vector<jellyfin::Item> &episodes, const std::string &) {
											if (guard.expired()) return;
											if (ok2) {
												for (const jellyfin::Item &candidate : episodes) {
													if (candidate.is_episode() && candidate.series_id == series_id &&
										candidate.season == season && candidate.episode == episode) {
														jellyfin::Item chosen = candidate;
														chosen.library_id = series_library;
														if (chosen.official_rating.empty()) chosen.official_rating = series_rating;
														accept(connection, chosen, "title", Confidence::TITLE_ONLY);
														return;
													}
												}
											}
											finish();
										});
								return;
							}
							if (title_only_match(target, item.name, item_kind(item), item.year)) {
								accept(connection, item, "title", Confidence::TITLE_ONLY);
								return;
							}
						}
						finish();
					});
		} else {
			finish();
		}
	}
}

} // namespace media_resolver
