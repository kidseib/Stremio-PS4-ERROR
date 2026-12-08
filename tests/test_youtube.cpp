#include "../src/providers/youtube.h"

#include "fakes.h"
#include "test.h"
#include <memory>

TEST(youtube_reads_the_visitor_id_from_sw_json) {
        std::string visitor;
        CHECK(youtube::parse_visitor(R"()]}'
[[0,0,[[[0,0,0,0,0,0,0,0,0,0,0,0,0,"CgtVISITOR123"]]]]])", visitor));
        CHECK_EQ(visitor, std::string("CgtVISITOR123"));
        CHECK(!youtube::parse_visitor("not json", visitor));
        CHECK(visitor.empty());
}

TEST(youtube_search_reads_nested_video_renderers) {
        const std::string body =
                        R"({"contents":{"twoColumnSearchResultsRenderer":{"primaryContents":{"sectionListRenderer":)"
                        R"({"contents":[{"itemSectionRenderer":{"contents":[)"
                        R"({"videoRenderer":{"videoId":"abc123","title":{"runs":[{"text":"Dune trailer"}]},)"
                        R"("ownerText":{"runs":[{"text":"Warner Bros."}]},"lengthText":{"simpleText":"2:31"},)"
                        R"("thumbnail":{"thumbnails":[{"url":"https://i.ytimg.com/vi/abc123/hq.jpg"}]}}},)"
                        R"({"videoRenderer":{"videoId":"abc123","title":{"simpleText":"duplicate"}}})"
                        R"(]}}]}}}}})";
        std::vector<youtube::Video> videos;
        std::string error;
        CHECK(youtube::parse_search(body, videos, error));
        CHECK_EQ(videos.size(), size_t(1));
        if (videos.size() == 1) {
                CHECK_EQ(videos[0].id, std::string("abc123"));
                CHECK_EQ(videos[0].title, std::string("Dune trailer"));
                CHECK_EQ(videos[0].channel, std::string("Warner Bros."));
                CHECK_EQ(videos[0].duration, std::string("2:31"));
                CHECK_EQ(videos[0].thumbnail, std::string("https://i.ytimg.com/vi/abc123/hq.jpg"));
        }
}

TEST(youtube_search_rejects_an_empty_reply) {
        std::vector<youtube::Video> videos;
        std::string error;
        CHECK(!youtube::parse_search(R"({"contents":{}})", videos, error));
        CHECK(!error.empty());
}

TEST(youtube_player_picks_the_highest_muxed_h264_within_the_limit) {
        const std::string body = R"({"playabilityStatus":{"status":"OK"},"videoDetails":)"
                                 R"({"title":"Dune trailer","lengthSeconds":"151"},)"
                                 R"("streamingData":{"formats":[)"
                                 R"({"itag":18,"url":"https://v/360.mp4","mimeType":"video/mp4; codecs=\"avc1.42001E, mp4a.40.2\"","height":360},)"
                                 R"({"itag":22,"url":"https://v/720.mp4","mimeType":"video/mp4; codecs=\"avc1.64001F, mp4a.40.2\"","height":720},)"
                                 R"({"itag":37,"url":"https://v/1080.mp4","mimeType":"video/mp4; codecs=\"avc1.640028, mp4a.40.2\"","height":1080}]}})";
        youtube::Stream stream;
        std::string error;
        CHECK(youtube::parse_player(body, stream, error, 720));
        CHECK_EQ(stream.url, std::string("https://v/720.mp4"));
        CHECK_EQ(stream.height, 720);
        CHECK(stream.playable());
        CHECK(!stream.needs_two_inputs());
}

TEST(youtube_player_keeps_separate_adaptive_streams_for_a_future_two_input_route) {
        const std::string body = R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"title":"Video"},)"
                                 R"("streamingData":{"adaptiveFormats":[)"
                                 R"({"itag":137,"url":"https://v/video.mp4","mimeType":"video/mp4; codecs=\"avc1.640028\"","height":1080},)"
                                 R"({"itag":140,"url":"https://v/audio.m4a","mimeType":"audio/mp4; codecs=\"mp4a.40.2\""}]}})";
        youtube::Stream stream;
        std::string error;
        CHECK(youtube::parse_player(body, stream, error, 720));
        CHECK(stream.url.empty());
        CHECK_EQ(stream.video_url, std::string("https://v/video.mp4"));
        CHECK_EQ(stream.audio_url, std::string("https://v/audio.m4a"));
        CHECK(stream.needs_two_inputs());
}

TEST(youtube_player_uses_hls_when_no_h264_is_offered) {
        const std::string body = R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"title":"Live"},)"
                                 R"("streamingData":{"adaptiveFormats":[)"
                                 R"({"itag":399,"url":"https://v/av1.mp4","mimeType":"video/mp4; codecs=\"av01.0.08M.08\"","height":1080}],)"
                                 R"("hlsManifestUrl":"https://manifest/hls.m3u8"}})";
        youtube::Stream stream;
        std::string error;
        CHECK(youtube::parse_player(body, stream, error, 1080));
        CHECK_EQ(stream.url, std::string("https://manifest/hls.m3u8"));
        CHECK(stream.playable());
}

TEST(youtube_player_refuses_av1_only_without_a_fallback) {
        const std::string body = R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"title":"AV1"},)"
                                 R"("streamingData":{"adaptiveFormats":[)"
                                 R"({"itag":399,"url":"https://v/av1.mp4","mimeType":"video/mp4; codecs=\"av01.0.08M.08\"","height":1080}]}})";
        youtube::Stream stream;
        std::string error;
        CHECK(!youtube::parse_player(body, stream, error, 1080));
        CHECK(!error.empty());
}

TEST(youtube_player_reports_a_playability_reason) {
        const std::string body = R"({"playabilityStatus":{"status":"LOGIN_REQUIRED","reason":"Sign in to confirm your age"}})";
        youtube::Stream stream;
        std::string error;
        CHECK(!youtube::parse_player(body, stream, error, 720));
        CHECK_EQ(error, std::string("Sign in to confirm your age"));
}

TEST(youtube_resolve_keeps_a_muxed_mp4_when_the_player_also_offers_hls) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                if (r.url.find("sw.js_data") != std::string::npos) return fake::json("no visitor", 404);
                if (r.url.find("/player?") != std::string::npos) {
                        return fake::json(R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"title":"Video"},)"
                                          R"("streamingData":{"formats":[)"
                                          R"({"itag":22,"url":"https://v/720.mp4","mimeType":"video/mp4; codecs=\"avc1.64001F, mp4a.40.2\"","height":720}],)"
                                          R"("hlsManifestUrl":"https://manifest/hls.m3u8"}})");
                }
                return fake::json("not found", 404);
        };
        bool ok = false;
        youtube::Stream stream;
        std::string error;
        youtube::resolve("abc123", 720, [&](bool resolved, youtube::Stream &value, const std::string &why) {
                ok = resolved;
                stream = value;
                error = why;
        });
        fake::settle();
        CHECK(ok);
        CHECK(error.empty());
        CHECK_EQ(stream.url, std::string("https://v/720.mp4"));
}

TEST(youtube_resolve_releases_callback_after_all_profiles_fail) {
        fake::reset();
        fake::handler = [](const http::Request &) { return fake::json("not available", 404); };
        auto token = std::make_shared<int>(1);
        std::weak_ptr<int> weak = token;
        int completed = 0;
        youtube::resolve("abc123", 720, [token, &completed](bool ok, youtube::Stream &, const std::string &) {
                CHECK(!ok);
                ++completed;
        });
        token.reset();
        fake::settle();
        CHECK_EQ(completed, 1);
        CHECK(weak.expired());
}

TEST(youtube_resolve_does_not_let_first_360p_response_hide_later_hd) {
        fake::reset();
        int replies = 0;
        fake::handler = [&replies](const http::Request &r) {
                if (r.url.find("sw.js_data") != std::string::npos) return fake::json("no visitor", 404);
                if (r.url.find("/player?") == std::string::npos) return fake::json("not found", 404);
                if (++replies == 1) return fake::json(
                        R"({"playabilityStatus":{"status":"OK"},"streamingData":{"formats":[)"
                        R"({"itag":18,"url":"https://v/360.mp4","mimeType":"video/mp4; codecs=\"avc1.42001E, mp4a.40.2\"","height":360}]}})");
                return fake::json(
                        R"({"playabilityStatus":{"status":"OK"},"streamingData":{"formats":[)"
                        R"({"itag":22,"url":"https://v/720.mp4","mimeType":"video/mp4; codecs=\"avc1.64001F, mp4a.40.2\"","height":720},)"
                        R"({"itag":37,"url":"https://v/1080.mp4","mimeType":"video/mp4; codecs=\"avc1.640028, mp4a.40.2\"","height":1080}],)"
                        R"("hlsManifestUrl":"https://v/hls.m3u8"}})");
        };
        youtube::Stream stream;
        int completed = 0;
        youtube::resolve("video", 720, [&](bool ok, youtube::Stream &value, const std::string &) {
                CHECK(ok);
                ++completed;
                stream = value;
        });
        fake::settle();
        CHECK_EQ(completed, 1);
        CHECK_EQ(stream.height, 720);
        CHECK_EQ(stream.url, std::string("https://v/720.mp4"));
        CHECK_EQ(stream.formats.size(), size_t(4));
        if (stream.formats.size() == 4) {
                CHECK_EQ(stream.formats[0].height, 1080);
                CHECK_EQ(stream.formats[1].height, 720);
                CHECK_EQ(stream.formats[2].height, 360);
                CHECK(stream.formats[0].user_agent == stream.user_agent);
                CHECK(stream.formats[3].hls);
                CHECK_EQ(stream.formats[3].height, 0);
        }
}

TEST(youtube_hls_route_does_not_inherit_an_unplayable_adaptive_pair) {
        youtube::Stream stream;
        std::string error;
        CHECK(youtube::parse_player(
                R"({"playabilityStatus":{"status":"OK"},"streamingData":{"adaptiveFormats":[)"
                R"({"itag":137,"url":"https://v/video.mp4","mimeType":"video/mp4; codecs=\"avc1.640028\"","height":1080},)"
                R"({"itag":140,"url":"https://v/audio.m4a","mimeType":"audio/mp4; codecs=\"mp4a.40.2\""}],)"
                R"("hlsManifestUrl":"https://v/hls.m3u8"}})", stream, error, 1080));
        CHECK(stream.playable());
        CHECK(!stream.needs_two_inputs());
        CHECK_EQ(stream.height, 0);
        CHECK_EQ(stream.url, std::string("https://v/hls.m3u8"));
        CHECK_EQ(stream.formats.size(), size_t(1));
}
