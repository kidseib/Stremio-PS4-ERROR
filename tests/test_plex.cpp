// Plex: the two replies the server sends (libraries, items) and the per-profile
// token file. Everything here runs on saved fixtures and the fake HTTP layer:
// no Plex server and no Plex account are needed.
#include "../src/providers/jellyfin.h"
#include "../src/providers/plex.h"
#include "../src/providers/plex_tokens.h"
#include "fakes.h"
#include "test.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

providers::Connection plex_connection() {
        providers::Connection c;
        c.id = "p1x";
        c.kind = providers::Kind::PLEX;
        c.label = "Living room";
        c.base_url = "http://plex.local:32400";
        c.username = "Plex";
        c.user_id = "plex-user";
        c.device_id = "prism-test";
        c.enabled = true;
        c.token = "fixture-token";
        return c;
}

bool header_contains(const http::Request &r, const std::string &line) {
        for (const std::string &h : r.headers) {
                if (h == line) return true;
        }
        return false;
}

// A saved reply, read from tests/fixtures: the file, not a live server.
std::string plex_fixture(const char *name) {
        for (const char *prefix : { "tests/fixtures/", "../tests/fixtures/", "../../tests/fixtures/" }) {
                std::ifstream file(std::string(prefix) + name);
                if (!file) continue;
                return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        }
        return std::string();
}

} // namespace

TEST(plex_library_list_from_the_saved_reply) {
        const std::string body = plex_fixture("plex_library_sections.json");
        CHECK(!body.empty()); // the fixture is missing, not the parser
        fake::reset();
        fake::handler = [body](const http::Request &r) {
                CHECK(r.url.find("/library/sections") != std::string::npos);
                CHECK(header_contains(r, "X-Plex-Token: fixture-token"));
                return fake::json(body);
        };
        const providers::Connection plex = plex_connection();
        std::vector<jellyfin::Library> views;
        jellyfin::fetch_views(plex, [&](bool ok, std::vector<jellyfin::Library> &out, const std::string &) {
                if (ok) views = out;
        });
        fake::settle();
        CHECK_EQ(views.size(), size_t(2)); // the music library is not browsable
        if (views.size() == 2) {
                CHECK_EQ(views[0].id, std::string("1"));
                CHECK_EQ(views[0].name, std::string("Movies"));
                CHECK_EQ(views[0].type, std::string("movies"));
                CHECK_EQ(views[1].id, std::string("2"));
                CHECK_EQ(views[1].name, std::string("TV Shows"));
                CHECK_EQ(views[1].type, std::string("tvshows"));
        }
}

TEST(plex_item_list_from_the_saved_reply) {
        const std::string body = plex_fixture("plex_library_items.json");
        CHECK(!body.empty());
        fake::reset();
        fake::handler = [body](const http::Request &r) {
                CHECK(r.url.find("/library/sections/2/all") != std::string::npos);
                CHECK(header_contains(r, "X-Plex-Container-Size: 60"));
                return fake::json(body);
        };
        const providers::Connection plex = plex_connection();
        std::vector<jellyfin::Item> items;
        jellyfin::fetch_items(plex, "2", 0, 60, [&](bool ok, std::vector<jellyfin::Item> &out, const std::string &) {
                if (ok) items = out;
        });
        fake::settle();
        CHECK_EQ(items.size(), size_t(2));
        if (items.size() == 2) {
                CHECK_EQ(items[0].id, std::string("10"));
                CHECK_EQ(items[0].name, std::string("Dune"));
                CHECK_EQ(items[0].type, std::string("Movie"));
                CHECK_EQ(items[0].imdb_id, std::string("tt1160419"));
                CHECK_EQ(items[0].tmdb_id, std::string("438631"));
                CHECK_EQ(items[0].year, 2021);
                CHECK_EQ(items[0].library_id, std::string("2"));
                CHECK_EQ(items[0].image_tag, std::string("/library/metadata/10/thumb/1"));
                CHECK_EQ(items[1].type, std::string("Episode"));
                CHECK_EQ(items[1].season, 1);
                CHECK_EQ(items[1].episode, 2);
                CHECK_EQ(items[1].series_name, std::string("Severance"));
                CHECK_EQ(items[1].series_imdb_id, std::string("tt11280740"));
                CHECK_EQ(items[1].position_ticks, int64_t(600000000));
        }
}

TEST(plex_token_is_kept_per_profile) {
        fake::reset();
        CHECK(!plex::storable_token(""));
        CHECK(!plex::storable_token("two words"));
        CHECK(plex::storable_token("secret-token"));
        CHECK(plex::save_account_token("alice", "alice-token", "Living room"));
        CHECK(plex::save_account_token("bob", "bob-token", "Attic"));
        CHECK_EQ(plex::account_token("alice"), std::string("alice-token"));
        CHECK_EQ(plex::account_token("bob"), std::string("bob-token"));
        // A profile that never signed in has no token, and neither has an empty one.
        CHECK(plex::account_token("carol").empty());
        CHECK(plex::account_token("").empty());
        // One file each, under a name the owner can recognise.
        CHECK(plex::token_file("alice") != plex::token_file("bob"));
        CHECK(plex::token_file("alice").find("plex_token_alice.json") != std::string::npos);
        CHECK_EQ(fake::files.count(plex::token_file("alice")), size_t(1));
        // A broken file reads as no token instead of a wrong one.
        fake::files[plex::token_file("carol")] = "not json";
        CHECK(plex::account_token("carol").empty());
        fake::files[plex::token_file("carol")] = "{\"token\":\"has space\"}";
        CHECK(plex::account_token("carol").empty());
        // Forgetting one profile leaves the other one signed in.
        CHECK(plex::forget_account_token("alice"));
        CHECK(plex::account_token("alice").empty());
        CHECK_EQ(plex::account_token("bob"), std::string("bob-token"));
        CHECK(!plex::save_account_token("bob", "", "Attic"));
        CHECK_EQ(plex::account_token("bob"), std::string("bob-token"));
}
