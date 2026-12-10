#include "provider_play.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"

#include "../core/diagnostics.h"
#include "../core/failure.h"
#include "../core/profile_controls.h"
#include "../providers/provider_client.h"
#include "../providers/provider.h"
#include "player_screen.h"

#include <vector>

namespace provider_play {

namespace {

// An empty weak_ptr has no control block; an expired one still does. Distinguishes
// "no caller guard" from "the caller went away".
bool has_target(const std::weak_ptr<int> &guard) {
	return guard.owner_before(std::weak_ptr<int>{}) || std::weak_ptr<int>{}.owner_before(guard);
}

void negotiate(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
		std::shared_ptr<int> lifetime, std::weak_ptr<int> guard,
		std::function<void()> opened, std::function<void(const std::string &error)> failed) {
	// The request itself holds `lifetime` until it answers, so an entry point that
	// creates its own guard cannot expire it prematurely; `guard` (when given) is
	// the calling screen, and cancels the work if it was popped.
	if (!connection.enabled || !profile_controls::current().can_open_service(connection.id)) {
		failed("This profile is not allowed to open that service.");
		return;
	}
	if (!access_policy::rating_allowed(profile_controls::current(), item.official_rating)) {
		failed("Blocked by this profile's age rating limit.");
		return;
	}
	// A library rule may have changed while the source list was open; the
	// resolver checked it when the list was built, not now. Only a source that
	// knows its library can be checked here: cards from Home/Library predate that
	// provenance and are filtered when their rows are built instead.
	if (!item.library_id.empty() &&
			!access_policy::library_id_allowed(profile_controls::current(), connection.id, item.library_id)) {
		failed("This library is hidden for this profile.");
		return;
	}
	provider_client::fetch_playback(connection, item.id,
			[lifetime, guard, &fonts, &nav, connection, item, opened, failed](bool ok,
					std::vector<jellyfin::MediaSource> &sources, const std::string &error) {
				if (has_target(guard) && guard.expired()) return; // the screen that asked is gone
				if (!ok) {
					diagnostics::record_attempt(connection.label, (int)failure::classify(error),
							failure::http_status(error), 0);
					failed(error);
					return;
				}
				// Permissions are re-checked after the answer, not only at the entry.
				const providers::Connection *current = providers::store().find(connection.id);
				if (!current || !current->enabled || !profile_controls::current().can_open_service(connection.id)) {
					failed("This profile is no longer allowed to open that service.");
					return;
				}
				const jellyfin::MediaSource *best = nullptr;
				for (const jellyfin::MediaSource &s : sources) {
					if (!s.has_direct_url()) continue;
					if (s.play_method == "DirectPlay" || !best) best = &s;
					if (s.play_method == "DirectPlay") break;
				}
				if (!best) {
					bool transcode_only = false;
					for (const jellyfin::MediaSource &s : sources) transcode_only = transcode_only || s.transcode_only();
					failed(transcode_only
							? "The server would have to transcode this title (HLS), which this player cannot open yet. Pick a version the server can send directly."
							: "This server offered no directly playable source");
					return;
				}
				PlayerScreen::Args args;
				args.stream.source = StreamItem::URL;
				args.stream.url = best->direct_url;
				args.stream.request_headers = provider_client::auth_headers(connection);
				args.stream.name = item.name;
				args.title = item.name;
				args.subtitle = item.episode_label();
				args.type = item.is_series() ? "series" : "movie";
				args.provider_id = connection.id;
				args.provider_item_id = item.id;
				args.media_source_id = best->id;
				args.media_play_method = best->play_method;
				args.resume_seconds = (double)item.position_ticks / 10000000.0;
				nav.push(std::unique_ptr<Screen>(new PlayerScreen(fonts, nav, args)));
				opened();
			});
}

} // namespace

void open(Fonts &fonts, Navigator &nav, const Card &card, const CardSource &source,
		std::function<void(const std::string &error)> failed, std::weak_ptr<int> guard) {
	if (source.provider_id.empty()) {
		if (source.meta_id.empty()) {
			failed("This Stremio entry has no id to open.");
			return;
		}
		Card target = card;
		target.meta_id = source.meta_id;
		target.type = source.type.empty() ? card.type : source.type;
		open_details(target, fonts, nav);
		return;
	}
	const providers::Connection *connection = providers::store().find(source.provider_id);
	if (!connection) {
		failed("That service is no longer connected.");
		return;
	}
	jellyfin::Item item;
	item.id = source.item_id;
	item.name = card.title;
	item.type = source.type == "episode" ? "Episode" : source.type == "series" ? "Series" : "Movie";
	item.position_ticks = source.resume_ticks;
	// The rating and library of the copy being played, not of whichever copy
	// happened to be summarised on the card.
	item.official_rating = access_policy::effective_certification(card.meta_id, source.rating.empty() ? card.age_rating : source.rating);
	item.library_id = source.library_id.empty() ? card.library_id : source.library_id;
	auto lifetime = std::make_shared<int>(0); // owned by the request until it answers
	negotiate(fonts, nav, *connection, item, lifetime, guard, [] {}, failed);
}

void play(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
		std::weak_ptr<int> alive, std::function<void()> opened, std::function<void(const std::string &error)> failed) {
	// A caller that owns its guard (a screen member) keeps the old semantics.
	negotiate(fonts, nav, connection, item, nullptr, alive, std::move(opened), std::move(failed));
}

} // namespace provider_play
