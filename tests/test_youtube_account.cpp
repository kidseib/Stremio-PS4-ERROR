#include "../src/providers/youtube_account.h"
#include "../src/platform/platform.h"
#include "fakes.h"
#include "test.h"

using namespace youtube_account;

TEST(youtube_account_uses_official_device_flow_and_readonly_scope) {
    fake::reset();
    fake::handler = [](const http::Request &r) {
        CHECK_EQ(r.url, std::string("https://oauth2.googleapis.com/device/code"));
        CHECK_EQ(r.method, std::string("POST"));
        CHECK(r.body.find("youtube.readonly") != std::string::npos);
        CHECK(r.body.find("secret") == std::string::npos);
        return fake::json(R"({"device_code":"device","user_code":"AB-CD","expires_in":600,"interval":5})");
    };
    start({"client", "secret"}, [](bool ok, Code c, std::string) {
        CHECK(ok); CHECK_EQ(c.user, std::string("AB-CD")); CHECK_EQ(c.interval, 5);
    });
    fake::settle();
}
TEST(youtube_account_device_poll_decodes_pending_slowdown_denial_expiry_and_success) {
    fake::reset();
    const Client client{"client", "secret"};
    Code code{"device", "AB-CD", 600, 5};
    for (const auto &entry : std::vector<std::pair<std::string, Poll>>{
        {"authorization_pending", Poll::Pending}, {"slow_down", Poll::SlowDown},
        {"access_denied", Poll::Denied}, {"expired_token", Poll::Expired}}) {
        fake::handler = [&](const http::Request &r) {
            CHECK_EQ(r.url, std::string("https://oauth2.googleapis.com/token"));
            CHECK(r.body.find("device_code=device") != std::string::npos);
            return fake::json("{\"error\":\"" + entry.first + "\"}", 400);
        };
        poll(client, code, [&](Poll result, Token t) { CHECK(result == entry.second); CHECK(t.access.empty()); });
        fake::settle();
    }
    fake::handler = [](const http::Request &) {
        return fake::json(R"({"access_token":"access","refresh_token":"refresh","expires_in":3600})");
    };
    poll(client, code, [](Poll result, Token t) {
        CHECK(result == Poll::Authorized); CHECK_EQ(t.access, std::string("access"));
        CHECK_EQ(t.expires_at, fake::unix_time + 3600);
    });
    fake::settle();
}

TEST(youtube_account_reads_only_owned_subscriptions_and_keeps_tokens_out_of_urls) {
    fake::reset();
    const Token token{"secret-token","refresh",fake::unix_time+3600};
    fake::handler = [](const http::Request &r) {
        CHECK(r.url.find("https://youtube.googleapis.com/youtube/v3/subscriptions?") == 0);
        CHECK(r.url.find("mine=true") != std::string::npos);
        CHECK(r.url.find("secret-token") == std::string::npos);
        CHECK_EQ(r.headers.at(0), std::string("Authorization: Bearer secret-token"));
        return fake::json(R"({"nextPageToken":"next","items":[{"snippet":{"title":"Channel","resourceId":{"channelId":"UC123"}}}]})");
    };
    list(token, List::Subscriptions, "", "", [](bool ok, Page p, std::string) {
        CHECK(ok); CHECK_EQ(p.next, std::string("next")); CHECK_EQ(p.items.size(), size_t(1));
        if (!p.items.empty()) CHECK_EQ(p.items[0].id, std::string("UC123"));
    });
    fake::settle();
    remember("adult", token);
    CHECK(session("child").access.empty());
    CHECK_EQ(session("adult").access, token.access);
    fake::handler = [](const http::Request &r) {
        CHECK_EQ(r.url, std::string("https://oauth2.googleapis.com/revoke"));
        CHECK(r.body.find("token=refresh") != std::string::npos);
        return fake::json("{}");
    };
    unlink("adult"); CHECK(session("adult").access.empty());
    fake::settle();
}

TEST(youtube_account_has_a_builtin_tv_client) {
    const Client client = default_client();
    CHECK(client.configured());
    CHECK(client.tv);
    CHECK_EQ(client.id, configured_client().id);
}

TEST(youtube_account_default_client_uses_youtube_tv_device_flow) {
    fake::reset();
    fake::handler = [](const http::Request &r) {
        CHECK_EQ(r.url, std::string("https://www.youtube.com/o/oauth2/device/code"));
        CHECK(r.body.find("client_id=861556708454-d6dlm3lh05idd8npek18k6be8ba3oc68.apps.googleusercontent.com") != std::string::npos);
        CHECK(r.body.find("gdata.youtube.com") != std::string::npos);
        return fake::json(R"({"device_code":"tv-device","user_code":"TV-CODE","expires_in":600,"interval":5})");
    };
    start(default_client(), [](bool ok, Code c, std::string) {
        CHECK(ok); CHECK_EQ(c.user, std::string("TV-CODE"));
    });
    fake::settle();
    fake::handler = [](const http::Request &r) {
        CHECK_EQ(r.url, std::string("https://www.youtube.com/o/oauth2/token"));
        return fake::json(R"({"error":"authorization_pending"})");
    };
    poll(default_client(), {"tv-device", "TV-CODE", 600, 5}, [](Poll result, Token) {
        CHECK(result == Poll::Pending);
    });
    fake::settle();
    fake::handler = [](const http::Request &r) {
        CHECK_EQ(r.url, std::string("https://www.youtube.com/o/oauth2/token"));
        return fake::json(R"({"access_token":"tv-access","refresh_token":"tv-refresh","expires_in":3600,"scope":"http://gdata.youtube.com https://www.googleapis.com/auth/youtube"})");
    };
    poll(default_client(), {"tv-device", "TV-CODE", 600, 5}, [](Poll result, Token t) {
        CHECK(result == Poll::Authorized);
        CHECK_EQ(t.access, std::string("tv-access"));
    });
    fake::settle();
}

TEST(youtube_account_reads_downloaded_tv_client_configuration) {
    fake::reset();
    const std::string path = platform::data_dir() + "youtube_oauth_client.json";
    CHECK(configured_client().configured());
    platform::write_file(path, R"({"installed":{"client_id":"tv-client","client_secret":"tv-secret"}})");
    CHECK_EQ(configured_client().id, std::string("tv-client"));
    CHECK_EQ(configured_client().secret, std::string("tv-secret"));
    platform::write_file(path, R"({"client_id":"invalid id","client_secret":"test"})");
    CHECK(configured_client().configured());
    CHECK_EQ(configured_client().id, default_client().id);
}

TEST(youtube_account_channel_uploads_uses_official_playlist_and_video_ids) {
    fake::reset();
    const Token token{"access","refresh",fake::unix_time+3600};
    int calls = 0;
    fake::handler = [&](const http::Request &r) {
        CHECK_EQ(r.headers.at(0), std::string("Authorization: Bearer access"));
        ++calls;
        if (calls == 1) {
            CHECK_EQ(r.url, std::string("https://youtube.googleapis.com/youtube/v3/channels?part=contentDetails&id=UC123"));
            return fake::json(R"({"items":[{"contentDetails":{"relatedPlaylists":{"uploads":"UU123"}}}]})");
        }
        CHECK(r.url.find("https://youtube.googleapis.com/youtube/v3/playlistItems?") == 0);
        CHECK(r.url.find("playlistId=UU123") != std::string::npos);
        CHECK(r.url.find("pageToken=cursor") != std::string::npos);
        return fake::json(R"({"prevPageToken":"prev","nextPageToken":"next","items":[{"id":"record","snippet":{"title":"Video","resourceId":{"videoId":"video123"}}}]})");
    };
    list(token, List::ChannelUploads, "cursor", "UC123", [](bool ok, Page p, std::string) {
        CHECK(ok); CHECK_EQ(p.items.size(), size_t(1));
        if (!p.items.empty()) CHECK_EQ(p.items[0].id, std::string("video123"));
        CHECK_EQ(p.previous, std::string("prev")); CHECK_EQ(p.next, std::string("next"));
    });
    fake::settle();
    CHECK_EQ(calls, 2);
}

TEST(youtube_account_accepts_web_json_and_saves_client_from_ui) {
    fake::reset();
    const std::string path = platform::data_dir() + "youtube_oauth_client.json";
    platform::remove_file(path);
    platform::write_file(path, R"({"web":{"client_id":"web-client","client_secret":"web-secret"}})");
    CHECK_EQ(configured_client().id, std::string("web-client"));
    CHECK_EQ(configured_client().secret, std::string("web-secret"));

    const Client client{"saved-client", "saved-secret"};
    std::string error = "old";
    CHECK(save_client(client, error));
    CHECK(error.empty());
    CHECK_EQ(configured_client().id, std::string("saved-client"));
    CHECK_EQ(configured_client().secret, std::string("saved-secret"));

    CHECK(!save_client({"bad id", "saved-secret"}, error));
    CHECK(!error.empty());
    CHECK_EQ(configured_client().id, std::string("saved-client"));
    platform::remove_file(path);
    CHECK_EQ(configured_client().id, default_client().id);
}
