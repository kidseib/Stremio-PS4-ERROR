#include "provider_play.h"

#include "../core/diagnostics.h"
#include "../core/failure.h"
#include "../core/profile_controls.h"
#include "../providers/provider.h"
#include "player_screen.h"

#include <vector>

namespace provider_play {

void open(Fonts &fonts, Navigator &nav, const Card &card, const CardSource &source,
		std::function<void(const std::string &error)> failed) {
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
	// The shared_ptr keeps the guard alive until the server answers.
	std::shared_ptr<int> alive = std::make_shared<int>(0);
	play(fonts, nav, *connection, item, alive, [] {}, failed);
}

void play(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
		std::weak_ptr<int> alive, std::function<void()> opened, std::function<void(const std::string &error)> failed) {
	// A blocked service must not play even if a card from an older shelf is
	// still on screen: access is re-checked at the entry point, not only when
	// the page was built.
	if (!connection.enabled || !profile_controls::current().can_open_service(connection.id)) {
		failed("This profile is not allowed to open that service.");
		return;
	}
	jellyfin::fetch_playback(connection, item.id,
			[&fonts, &nav, connection, item, alive, opened, failed](bool ok, std::vector<jellyfin::MediaSource> &sources,
					const std::string &error) {
				if (alive.expired()) return; // the screen that asked is gone
				if (!ok) {
					diagnostics::record_attempt(connection.label, (int)failure::classify(error),
							failure::http_status(error), 0);
					failed(error);
					return;
				}
				const jellyfin::MediaSource *best = nullptr;
				for (const jellyfin::MediaSource &s : sources) {
					if (!s.has_direct_url()) continue;
					// Direct play first, then a server remux (DirectStream). A
					// transcode URL is HLS, which this byte reader cannot open,
					// so it is never chosen silently.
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
				args.stream.request_headers = jellyfin::auth_headers(connection);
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

} // namespace provider_play
