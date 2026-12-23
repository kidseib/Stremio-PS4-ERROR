#include "provider_play.h"

#include "../core/access_policy.h"
#include "../core/profile_controls.h"

#include "../core/diagnostics.h"
#include "../core/failure.h"
#include "../core/stream_selection.h"
#include "../platform/platform.h"
#include "../providers/provider.h"
#include "../providers/youtube.h"
#include "details_screen.h"
#include "player_screen.h"
#include "../video/video_player.h"

#include <vector>

namespace provider_play {

namespace {

// An empty weak_ptr has no control block; an expired one still does. Distinguishes
// "no caller guard" from "the caller went away".
bool has_target(const std::weak_ptr<int> &guard) {
        return guard.owner_before(std::weak_ptr<int>{}) || std::weak_ptr<int>{}.owner_before(guard);
}

void negotiate_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection, jellyfin::Item item,
                std::shared_ptr<int> lifetime, std::weak_ptr<int> guard,
                std::function<void()> opened, std::function<void(const std::string &error)> failed,
                const std::string &series_meta_id, std::function<void()> exhausted, bool replace_player = false);

// A show card names the series, not an episode. Asking PlaybackInfo for the
// series is what made a merged show open the wrong item or a black screen; the
// server can only stream an episode, so pick the one this card is about.
void resolve_series(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &series,
                std::shared_ptr<int> lifetime, std::weak_ptr<int> guard,
                std::function<void()> opened, std::function<void(const std::string &error)> failed,
                const std::string &series_meta_id, std::function<void()> exhausted) {
        const int season = series.season;
        const int episode = series.episode;
        jellyfin::fetch_episodes(connection, series.id,
                        [&fonts, &nav, connection, series, season, episode, lifetime, guard, opened, failed, series_meta_id, exhausted](
                                        bool ok, std::vector<jellyfin::Item> &episodes, const std::string &error) {
                                if (has_target(guard) && guard.expired()) return;
                                if (!ok) {
                                        failed(error.empty() ? "The server did not list this show's episodes." : error);
                                        return;
                                }
                                // Only episodes the server itself assigns to this series count:
                                // a foreign item in the list must never play another show.
                                const std::vector<jellyfin::Item> own = jellyfin::owned_episodes(episodes, series.id);
                                const jellyfin::Item *chosen = jellyfin::choose_episode(own, season, episode);
                                if (!chosen) {
                                        failed(own.empty() && !episodes.empty()
                                                        ? "The server listed episodes for another show, not this one."
                                                        : "This show has no episodes the server can play.");
                                        return;
                                }
                                jellyfin::Item copy = *chosen;
                                // The series' provenance and rating answer for an episode whose
                                // ParentId is its season, not its library.
                                copy.library_id = series.library_id;
                                if (copy.official_rating.empty()) copy.official_rating = series.official_rating;
                                if (copy.series_id.empty()) copy.series_id = series.id;
                                if (copy.series_name.empty()) copy.series_name = series.name;
                                negotiate_item(fonts, nav, connection, copy, lifetime, guard, opened, failed, series_meta_id, exhausted);
                        });
}

void negotiate_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection, jellyfin::Item item,
                std::shared_ptr<int> lifetime, std::weak_ptr<int> guard,
                std::function<void()> opened, std::function<void(const std::string &error)> failed,
                const std::string &series_meta_id, std::function<void()> exhausted, bool replace_player) {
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
        if (item.is_series()) {
                resolve_series(fonts, nav, connection, item, lifetime, guard, opened, failed, series_meta_id, exhausted);
                return;
        }
        const int preferred_height = smart::load_settings().preferred_height;
        jellyfin::fetch_playback(connection, item.id,
                        [lifetime, guard, &fonts, &nav, connection, item, opened, failed, series_meta_id, exhausted, preferred_height, replace_player](bool ok,
                                        std::vector<jellyfin::MediaSource> &sources, const std::string &error) {
                                if (has_target(guard) && guard.expired()) return; // the screen that asked is gone
                                if (!ok) {
                                        diagnostics::record_attempt(connection.kind == providers::Kind::JELLYFIN ? diagnostics::SourceKind::JELLYFIN :
                                                connection.kind == providers::Kind::EMBY ? diagnostics::SourceKind::EMBY :
                                                connection.kind == providers::Kind::PLEX ? diagnostics::SourceKind::PLEX : diagnostics::SourceKind::OTHER, (int)failure::classify(error),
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
                                const bool hardware = VideoPlayer::hardware_selected();
                                const jellyfin::PlaybackChoice choice = jellyfin::choose_source(sources, hardware, preferred_height);
                                const jellyfin::MediaSource *best = choice.source;
                                if (!best) {
                                        const jellyfin::MediaSource *audio_blocked = nullptr;
                                        bool transcode_available = false, av1_only = false, oversized = false;
                                        for (const jellyfin::MediaSource &s : sources) {
                                                if (!s.audio_playable()) {
                                                        if (!audio_blocked) audio_blocked = &s;
                                                }
                                                transcode_available = transcode_available || !s.transcoding_url.empty();
                                                av1_only = av1_only || !s.video_playable();
                                                oversized = oversized || !s.direct_dimensions_safe();
                                        }
                                        if (transcode_available && hardware) {
                                                failed("This title needs server transcoding, but the hardware player cannot open HLS. Switch Settings \xE2\x86\x92 Playback to the FFmpeg player, or pick a directly playable version.");
                                        } else if (oversized) {
                                                failed("This server only offers an oversized video without a compatible route. Choose a 1080p or smaller copy, or enable server transcoding.");
                                        } else if (audio_blocked) {
                                                failed("The only copy of this title carries " +
                                                                std::string(audio_blocked->audio_codec.empty() ? "an audio track" : audio_blocked->audio_codec) +
                                                                " audio, which this player cannot output. Add a version with AAC or AC-3 audio, or allow the server to transcode.");
                                        } else if (av1_only) {
                                                failed("Every copy of this title is AV1, which this player cannot decode. Add an H.264 or HEVC version, or allow the server to transcode.");
                                        } else if (transcode_available) {
                                                failed("The server offered only a transcode route that could not be opened.");
                                        } else {
                                                failed("No copy meets your playback quality target. Try a lower-bitrate version, enable server transcoding, or increase the preferred resolution to 1080p.");
                                        }
                                        return;
                                }
                                diagnostics::record(diagnostics::Event::NativeRoute, best->width, best->height,
                                        choice.transcode ? 3 : best->play_method == "DirectStream" ? 2 : 1);
                                // One line per played server copy: the item, the source and the route,
                                // without the token or the query, so a log shows which item opened.
                                const std::string played_url = choice.transcode ? best->transcoding_url : best->direct_url;
                                platform::log("native play: name='%s' item='%s' source='%s' method='%s' url=%s",
                                        item.name.c_str(), item.id.c_str(), best->id.c_str(),
                                        choice.transcode ? "Transcode" : best->play_method.c_str(),
                                        played_url.substr(0, played_url.find('?')).c_str());
                                PlayerScreen::Args args;
                                args.stream.source = StreamItem::URL;
                                args.stream.url = choice.transcode ? best->transcoding_url : best->direct_url;
                                args.stream.request_headers = jellyfin::auth_headers(connection);
                                args.stream.name = item.name;
                                args.title = item.name;
                                args.subtitle = item.episode_label();
                                args.type = item.is_series() ? "series" : "movie";
                                args.provider_id = connection.id;
                                args.provider_item_id = item.id;
                                args.media_source_id = best->id;
                                args.media_play_method = choice.transcode ? "Transcode" : best->play_method;
                                args.resume_seconds = (double)item.position_ticks / 10000000.0;
                                // A failed copy falls back to another compatible copy of
                                // the same item, then to a server transcode. The copy id
                                // and method travel with it so progress stays truthful.
                                for (const jellyfin::MediaSource &f : jellyfin::fallback_sources(sources, hardware, best->id, choice.transcode, preferred_height)) {
                                        const bool direct = (hardware ? f.video_playable_hardware() && f.audio_playable_hardware()
                                                                                                  : f.video_playable() && f.audio_playable()) &&
                                                        f.has_direct_url();
                                        const std::string url = direct ? f.direct_url : f.transcoding_url;
                                        if (url.empty()) continue;
                                        StreamItem next;
                                        next.source = StreamItem::URL;
                                        next.url = url;
                                        next.request_headers = jellyfin::auth_headers(connection);
                                        next.name = item.name;
                                        args.fallback.push_back(std::move(next));
                                        args.fallback_media_source_ids.push_back(f.id);
                                        args.fallback_play_methods.push_back(direct ? f.play_method : "Transcode");
                                }
                                // A show keeps its series so the end of an episode can
                                // continue to the next one without asking the owner.
                                args.series_id = item.is_series() ? item.id : item.series_id;
                                args.series_name = item.is_series() ? item.name : item.series_name;
                                args.series_meta_id = series_meta_id;
                                args.season = item.season;
                                args.episode = item.episode;
                                args.on_exhausted = exhausted;
                                if (replace_player) opened(); // release old decoder before opening the next
                                nav.push(std::unique_ptr<Screen>(new PlayerScreen(fonts, nav, args)));
                                if (!replace_player) opened();
                        }, preferred_height);
}

} // namespace

void open(Fonts &fonts, Navigator &nav, const Card &card, const CardSource &source,
                std::function<void(const std::string &error)> failed, std::weak_ptr<int> guard,
                std::function<void()> exhausted, std::function<void()> opened) {
        if (!opened) opened = [] {};
        if (source.provider_id.empty()) {
                if (source.meta_id.empty()) {
                        failed("This Stremio entry has no id to open.");
                        return;
                }
                Card target = card;
                target.meta_id = source.meta_id;
                target.type = source.type.empty() ? card.type : source.type;
                open_details(target, fonts, nav);
                opened();
                return;
        }
        if (source.provider_id == "youtube") {
                if (!access_policy::rating_allowed(profile_controls::current(), "")) {
                        failed("Blocked by this profile's age rating limit.");
                        return;
                }
                const int height = VideoPlayer::hardware_selected() ? 1080 : 720;
                youtube::resolve(source.item_id, height,
                                [&fonts, &nav, card, source, guard, failed, opened](bool ok, youtube::Stream &stream,
                                                const std::string &error) {
                                        if (has_target(guard) && guard.expired()) return;
                                        if (!ok) {
                                                failed(error.empty() ? "YouTube did not offer a playable stream." : error);
                                                return;
                                        }
                                        if (stream.needs_two_inputs()) {
                                                failed("YouTube offered separate video and audio streams; this build needs a muxed H.264/AAC or HLS copy.");
                                                return;
                                        }
                                        if (!stream.playable()) {
                                                failed("YouTube did not offer a playable stream.");
                                                return;
                                        }
                                        if (!stream.hls.empty() && VideoPlayer::hardware_selected()) {
                                                failed("This YouTube route requires the FFmpeg player (HLS).");
                                                return;
                                        }
                                        PlayerScreen::Args args;
                                        args.stream.source = StreamItem::URL;
                                        args.stream.url = stream.url;
                                        if (!stream.user_agent.empty()) args.stream.request_headers.push_back("User-Agent: " + stream.user_agent);
                                        if (!stream.hls.empty()) args.stream.request_headers.push_back("Referer: https://www.youtube.com/");
                                        args.stream.name = stream.title.empty() ? card.title : stream.title;
                                        args.title = card.title;
                                        args.subtitle = "YouTube";
                                        args.type = "video";
                                        args.provider_id = "youtube";
                                        args.provider_item_id = source.item_id;
                                        args.media_source_id = "youtube";
                                        args.media_play_method = "DirectPlay";
                                        nav.push(std::unique_ptr<Screen>(new PlayerScreen(fonts, nav, args)));
                                        opened();
                                });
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
        item.season = source.season;
        item.episode = source.episode;
        item.series_id = source.series_id;
        item.series_name = source.series_name;
        // The rating and library of the copy being played, not of whichever copy
        // happened to be summarised on the card.
        item.official_rating = access_policy::effective_certification(card.meta_id, source.rating.empty() ? card.age_rating : source.rating);
        item.library_id = source.library_id.empty() ? card.library_id : source.library_id;
        auto lifetime = std::make_shared<int>(0); // owned by the request until it answers
        const bool show = item.is_series() || item.type == "Episode";
        negotiate_item(fonts, nav, *connection, item, lifetime, guard, opened, failed, show ? card.meta_id : std::string(), exhausted);
}

void play(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
                std::weak_ptr<int> alive, std::function<void()> opened, std::function<void(const std::string &error)> failed) {
        // A caller that owns its guard (a screen member) keeps the old semantics.
        negotiate_item(fonts, nav, connection, item, nullptr, alive, std::move(opened), std::move(failed), std::string(), {});
}

void play_next(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const std::string &series_id,
                const std::string &series_name, int season, int episode, std::weak_ptr<int> alive,
                std::function<void()> opened, std::function<void(const std::string &error)> failed,
                const std::string &series_meta_id) {
        if (series_id.empty()) {
                failed("No series is known for this episode.");
                return;
        }
        jellyfin::fetch_episodes(connection, series_id,
                        [&fonts, &nav, connection, series_id, series_name, season, episode, alive, opened, failed, series_meta_id](
                                        bool ok, std::vector<jellyfin::Item> &episodes, const std::string &error) {
                                if (alive.expired()) return;
                                if (!ok) {
                                        failed(error.empty() ? "The server did not list this show's episodes." : error);
                                        return;
                                }
                                std::vector<jellyfin::Item> owned;
                                for (const auto &candidate : episodes)
                                        if (candidate.series_id == series_id) owned.push_back(candidate);
                                if (owned.empty() && !episodes.empty()) {
                                        failed("The server did not return verifiable episodes for this series.");
                                        return;
                                }
                                const jellyfin::Item *next = jellyfin::episode_after(owned, season, episode);
                                if (!next) {
                                        failed("This was the last episode.");
                                        return;
                                }
                                jellyfin::Item copy = *next;
                                if (copy.series_id.empty()) copy.series_id = series_id;
                                if (copy.series_name.empty()) copy.series_name = series_name;
                                if (!copy.series_id.empty() && copy.series_id != series_id) {
                                        failed("The server returned an episode from a different series.");
                                        return;
                                }
                                // Prefer the current server. Only reopen universal resolution if
                                // this exact next episode cannot be negotiated here.
                                auto fallback = [&fonts, &nav, connection, copy, series_meta_id, series_name, alive, opened, failed](const std::string &why) {
                                        if (alive.expired()) return;
                                        if (series_meta_id.empty()) { failed(why); return; }
                                        DetailsScreen::Target target;
                                        target.meta_id = series_meta_id;
                                        target.type = "series";
                                        target.name = series_name;
                                        target.video_id = series_meta_id + ":" + std::to_string(copy.season) + ":" + std::to_string(copy.episode);
                                        target.provider_id = connection.id;
                                        target.item_id = copy.id;
                                        target.season = copy.season;
                                        target.episode = copy.episode;
                                        target.play_best = true;
                                        opened();
                                        nav.replace_player_with_details(std::make_unique<DetailsScreen>(fonts, nav, target));
                                };
                                std::function<void()> exhausted;
                                if (!series_meta_id.empty()) {
                                        exhausted = [&fonts, &nav, connection, copy, series_meta_id, series_name] {
                                                DetailsScreen::Target target;
                                                target.meta_id = series_meta_id;
                                                target.type = "series";
                                                target.name = series_name;
                                                target.video_id = series_meta_id + ":" + std::to_string(copy.season) + ":" + std::to_string(copy.episode);
                                                target.provider_id = connection.id;
                                                target.item_id = copy.id;
                                                target.season = copy.season;
                                                target.episode = copy.episode;
                                                target.play_best = true;
                                                nav.push(std::make_unique<DetailsScreen>(fonts, nav, target));
                                        };
                                }
                                negotiate_item(fonts, nav, connection, copy, nullptr, alive, [&nav, opened] {
                                        opened();
                                        nav.pop();
                                }, fallback, series_meta_id, exhausted, true);
                        });
}

} // namespace provider_play
