// Live test of the Plex adapter over the real HTTP backend. Run against
// tools/mock_plex.py:
//
//   python3 tools/mock_plex.py 32401 &
//   build/plex_live http://127.0.0.1:32401
//
// It covers the same dispatch the UI uses: validate, libraries, items, GUIDs,
// episodes, playback negotiation, search, progress, watched state and resume.
#include "../src/net/http.h"
#include "../src/platform/platform.h"
#include "../src/providers/connection_store.h"
#include "../src/providers/jellyfin.h"
#include "../src/providers/plex.h"

#include <chrono>
#include <cstdio>
#include <thread>
#include <unistd.h>

namespace {

int failures = 0;

void check(bool ok, const char *what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok) failures++;
}

template <class Predicate>
bool wait_for(Predicate done, int seconds = 10) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (std::chrono::steady_clock::now() < deadline) {
                http::poll();
                if (done()) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
}

} // namespace

int main(int argc, char **argv) {
        const std::string base = argc > 1 ? argv[1] : "http://127.0.0.1:32401";
        http::init(2);

        providers::Connection c;
        c.kind = providers::Kind::PLEX;
        c.base_url = base;
        c.token = "secret-token";
        c.device_id = "PRISM-TEST-DEVICE";
        c.label = "Mock Plex";

        bool validated = false;
        std::string detail;
        plex::validate(c, [&](bool ok, const std::string &d) {
                validated = ok;
                detail = d;
        });
        check(wait_for([&] { return !detail.empty() || validated; }), "identity answers");
        check(validated && detail.find("Mock Plex") != std::string::npos, "identity names the server");

        bool views_done = false;
        std::vector<jellyfin::Library> views;
        jellyfin::fetch_views(c, [&](bool ok, std::vector<jellyfin::Library> &list, const std::string &) {
                views_done = true;
                if (ok) views = list;
        });
        check(wait_for([&] { return views_done; }), "library list answers");
        check(views.size() == 2, "two Plex libraries");

        bool items_done = false;
        std::vector<jellyfin::Item> items;
        jellyfin::fetch_items(c, "1", 0, 60, [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
                items_done = true;
                if (ok) items = list;
        });
        check(wait_for([&] { return items_done; }), "movie page answers");
        check(items.size() == 1, "one movie");
        check(!items.empty() && items[0].imdb_id == "tt1160419", "IMDb GUID is mapped");
        check(!items.empty() && items[0].tmdb_id == "438631", "TMDB GUID is mapped");
        check(!items.empty() && items[0].tvdb_id == "12345", "TVDB GUID is mapped");
        check(!items.empty() && items[0].position_ticks == 600000LL * 10000, "resume position is mapped");
        check(!items.empty() && items[0].library_id == "1", "library provenance is kept");

        bool item_done = false;
        jellyfin::Item detail_item;
        jellyfin::fetch_item(c, "10", [&](bool ok, jellyfin::Item &item, const std::string &) {
                item_done = true;
                if (ok) detail_item = item;
        });
        check(wait_for([&] { return item_done; }), "item details answer");
        check(!detail_item.overview.empty(), "synopsis is mapped");
        check(!detail_item.backdrop_tag.empty(), "wide artwork tag is mapped");
        check(detail_item.library_id == "1", "item details keep their library section");

        bool episodes_done = false;
        std::vector<jellyfin::Item> episodes;
        jellyfin::fetch_episodes(c, "20", [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
                episodes_done = true;
                if (ok) episodes = list;
        });
        check(wait_for([&] { return episodes_done; }), "episode list answers");
        check(episodes.size() == 2, "two episodes");
        check(episodes.size() == 2 && episodes[0].series_imdb_id == "tt3230854",
                        "the show IMDb id survives the episode mapping");
        check(episodes.size() == 2 && episodes[1].episode_label().find("S1") == 0,
                        "episode labels include the season");

        bool playback_done = false;
        std::vector<jellyfin::MediaSource> sources;
        jellyfin::fetch_playback(c, "10", [&](bool ok, std::vector<jellyfin::MediaSource> &list, const std::string &) {
                playback_done = true;
                if (ok) sources = list;
        });
        check(wait_for([&] { return playback_done; }), "playback info answers");
        check(!sources.empty() && sources[0].has_direct_url(), "a direct source is offered");
        check(!sources.empty() && sources[0].direct_url == base + "/library/parts/5/file.mp4",
                        "the direct URL points at the part");
        check(!sources.empty() && sources[0].transcoding_url.find("/video/:/transcode/universal/start.m3u8") != std::string::npos,
                        "an HLS transcode route is offered");
        check(!sources.empty() && sources[0].transcoding_url.find("subtitles=none") != std::string::npos,
                        "the transcode route does not burn in a subtitle");

        if (!sources.empty() && sources[0].has_direct_url()) {
                http::Request video;
                video.url = sources[0].direct_url;
                video.headers = jellyfin::auth_headers(c);
                video.max_body = 4096;
                bool video_done = false;
                http::Response video_res;
                http::send(video, [&](http::Response &res) {
                        video_done = true;
                        video_res = res;
                });
                check(wait_for([&] { return video_done; }), "the part route answers");
                check(video_res.ok(), "the part route accepts the Plex token");
                check(video_res.body.size() > 8 && video_res.body.compare(4, 4, "ftyp") == 0,
                                "the part route returns an MP4 container");

                http::Request denied;
                denied.url = sources[0].direct_url;
                denied.max_body = 4096;
                http::Response denied_res = http::perform(denied);
                check(denied_res.status == 401, "the part route refuses a request without the token");
        }

        bool search_done = false;
        std::vector<jellyfin::Item> found;
        jellyfin::search(c, "dune", 20, [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
                search_done = true;
                if (ok) found = list;
        });
        check(wait_for([&] { return search_done; }), "search answers");
        check(found.size() == 1 && found[0].name == "Dune", "search finds the title");

        bool lookup_done = false;
        std::vector<jellyfin::Item> matched;
        jellyfin::find_by_imdb(c, "tt1160419", [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
                lookup_done = true;
                if (ok) matched = list;
        });
        check(wait_for([&] { return lookup_done; }), "IMDb lookup answers");
        check(matched.size() == 1 && matched[0].id == "10", "IMDb lookup finds exactly the right film");

        jellyfin::report_progress(c, "10", sources.empty() ? "" : sources[0].id, 1000, false, "start");
        jellyfin::set_played(c, "10", true, [](bool ok, const std::string &) { check(ok, "watched state is accepted"); });
        jellyfin::clear_resume(c, "10", [](bool ok, const std::string &) { check(ok, "resume clear is accepted"); });
        jellyfin::set_favorite(c, "10", true, [](bool ok, const std::string &) { check(ok, "favourite is Prism-only and succeeds"); });
        wait_for([] { return false; }, 1);

        providers::Connection stale = c;
        stale.token = "stale-token";
        bool stale_done = false;
        jellyfin::test_connection(stale, [&](bool ok, const std::string &) {
                stale_done = true;
                check(!ok, "a stale token is refused");
        });
        check(wait_for([&] { return stale_done; }), "refused test connection answers");

        std::printf("\n%s (%d failures)\n", failures == 0 ? "PASS" : "FAILED", failures);
        std::fflush(stdout);
        _exit(failures == 0 ? 0 : 1);
}
