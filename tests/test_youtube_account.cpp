#include "../src/providers/youtube_account.h"
#include "../src/providers/youtube.h"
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

TEST(youtube_account_keeps_the_sign_in_in_the_data_folder) {
    fake::reset();
    const Token token{"access-one", "refresh-one", fake::unix_time + 3600};
    remember("adult", token);
    // The sign-in is read back from Prism's own data folder, one file per
    // profile, so a restart needs no second approval.
    const Token loaded = session("adult");
    CHECK_EQ(loaded.access, std::string("access-one"));
    CHECK_EQ(loaded.refresh, std::string("refresh-one"));
    CHECK_EQ(loaded.expires_at, fake::unix_time + 3600);
    CHECK(session("child").access.empty());
    fake::handler = [](cons