// Provider foundation: URL normalisation, the connection store, and the
// native Jellyfin client against the fake HTTP layer.
#include "../src/providers/connection_store.h"
#include "../src/providers/jellyfin.h"
#include "../src/providers/plex.h"
#include "../src/providers/provider.h"
#include "../src/providers/server_discovery.h"
#include "fakes.h"
#include "test.h"

#include <algorithm>

namespace {

providers::Connection jellyfin_connection() {
	providers::Connection c;
	c.id = "c0ffee0000000001";
	c.kind = providers::Kind::JELLYFIN;
	c.label = "Living room";
	c.base_url = "https://jelly.example";
	c.username = "owner";
	c.user_id = "user1";
	c.token = "secret-token";
	c.device_id = "PRISM-PS4-1";
	return c;
}

bool header_contains(const http::Request &r, const std::string &needle) {
	for (const std::string &h : r.headers) {
		if (h.find(needle) != std::string::npos) return true;
	}
	return false;
}

} // namespace

// --- URL handling ------------------------------------------------------------------

TEST(provider_url_normalizes_addresses) {
	std::string out, error;
	CHECK(providers::normalize_base_url("192.168.1.5:8096", out, error));
	CHECK_EQ(out, std::string("http://192.168.1.5:8096"));
	CHECK(providers::normalize_base_url("  http://NAS.local:8096/  ", out, error));
	CHECK_EQ(out, std::string("http://nas.local:8096"));
	CHECK(providers::normalize_base_url("https://jelly.example/jellyfin/", out, error));
	CHECK_EQ(out, std::string("https://jelly.example/jellyfin"));
	// A bare LAN host gets the service's usual port, but an explicit scheme or
	// port always wins.
	CHECK(providers::normalize_base_url("192.168.1.5", providers::Kind::JELLYFIN, out, error));
	CHECK_EQ(out, std::string("http://192.168.1.5:8096"));
	CHECK(providers::normalize_base_url("192.168.1.5", providers::Kind::EMBY, out, error));
	CHECK_EQ(out, std::string("http://192.168.1.5:8096"));
	CHECK(providers::normalize_base_url("plex.local", providers::Kind::PLEX, out, error));
	CHECK_EQ(out, std::string("http://plex.local:32400"));
	CHECK(providers::normalize_base_url("https://plex.example", providers::Kind::PLEX, out, error));
	CHECK_EQ(out, std::string("https://plex.example"));
	CHECK(providers::normalize_base_url("192.168.1.5:9000", providers::Kind::JELLYFIN, out, error));
	CHECK_EQ(out, std::string("http://192.168.1.5:9000"));
	CHECK(providers::normalize_base_url("HTTPS://Jelly.Example", out, error));
	CHECK_EQ(out, std::string("https://jelly.example"));
}

TEST(provider_url_rejects_bad_addresses) {
	std::string out, error;
	CHECK(!providers::normalize_base_url("", out, error));
	CHECK(!error.empty());
	CHECK(!providers::normalize_base_url("ftp://host", out, error));
	CHECK(!providers::normalize_base_url("http://user:pass@host", out, error));
	CHECK(!providers::normalize_base_url("http://host/?x=1", out, error));
	CHECK(!providers::normalize_base_url("http://host/jellyfin#frag", out, error));
	CHECK(error.find("fragment") != std::string::npos);
	CHECK(!providers::normalize_base_url("http://", out, error));
	CHECK(!providers::normalize_base_url("two words", out, error));
}

TEST(provider_artwork_url_has_one_query_string) {
	const std::string url = jellyfin::artwork_url("http://host:8096", "m1", "t-m1", 480, false, "p1");
	CHECK(url.find("/Items/m1/Images/Primary?maxWidth=480") != std::string::npos);
	CHECK_EQ(url.find('?') != std::string::npos && url.find('?', url.find('?') + 1) == std::string::npos, true);
	CHECK(url.find("&prism=p1") != std::string::npos);
	CHECK(url.find("tag=t-m1") != std::string::npos);
	const std::string wide = jellyfin::artwork_url("https://h/jf", "m2", "", 1920, true, "p2");
	CHECK(wide.find("/Images/Backdrop/0?maxWidth=1920") != std::string::npos);
	CHECK(wide.find("&prism=p2") != std::string::npos);
}

// --- Store -------------------------------------------------------------------------

TEST(provider_backdrop_inherits_from_parent_and_poster) {
        jellyfin::Item item;
        item.id = "e1";
        item.image_tag = "poster";
        CHECK(jellyfin::artwork_backdrop("http://h", item, 1280, "p").find("/Items/e1/Images/Primary") != std::string::npos);
        item.parent_backdrop_item_id = "s1";
        item.parent_backdrop_tag = "wide";
        CHECK(jellyfin::artwork_backdrop("http://h", item, 1280, "p").find("/Items/s1/Images/Backdrop/0") != std::string::npos);
        item.backdrop_tag = "own";
        CHECK(jellyfin::artwork_backdrop("http://h", item, 1280, "p").find("/Items/e1/Images/Backdrop/0") != std::string::npos);
}

TEST(provider_store_round_trips_and_keeps_identity) {
	providers::Store s;
	providers::Connection c = jellyfin_connection();
	c.id.clear();
	c.order = -1;
	c = s.add(c);
	CHECK(!c.id.empty());
	CHECK_EQ(c.order, 0);

	providers::Store loaded;
	CHECK(loaded.from_json(s.to_json()));
	CHECK_EQ(loaded.all().size(), size_t(1));
	const providers::Connection *back = loaded.all().empty() ? nullptr : &loaded.all()[0];
	CHECK(back != nullptr);
	if (back) {
		CHECK_EQ(back->id, c.id);
		CHECK_EQ(back->base_url, std::string("https://jelly.example"));
		CHECK_EQ(back->token, std::string("secret-token"));
		CHECK(back->kind == providers::Kind::JELLYFIN);
	}
	// The token must not leak into the label or the id.
	CHECK(back && back->label.find("secret-token") == std::string::npos);
	CHECK(s.to_json().find("\"label\"") != std::string::npos);
}

TEST(provider_store_adds_two_servers_with_distinct_ids) {
	providers::Store s;
	providers::Connection a = jellyfin_connection();
	providers::Connection b = jellyfin_connection();
	a.id.clear();
	b.id.clear();
	b.base_url = "http://192.168.1.9:8096";
	s.add(a);
	s.add(b);
	CHECK_EQ(s.all().size(), size_t(2));
	CHECK(s.all()[0].id != s.all()[1].id);
	CHECK(s.all()[0].order != s.all()[1].order);
	// Two servers with the same label are still separate connections.
	CHECK_EQ(s.all()[0].label, s.all()[1].label);
}

TEST(provider_store_removes_only_the_named_connection) {
	providers::Store s;
	providers::Connection a = jellyfin_connection();
	providers::Connection b = jellyfin_connection();
	a.id.clear();
	b.id.clear();
	a = s.add(a);
	b = s.add(b);
	const std::string keep = b.id;
	CHECK(s.remove(a.id));
	CHECK_EQ(s.all().size(), size_t(1));
	CHECK_EQ(s.all()[0].id, keep);
	CHECK(s.find(a.id) == nullptr);
	CHECK(s.find(keep) != nullptr);
	CHECK(!s.remove("missing"));
}

TEST(provider_store_rail_shortcuts_respect_toggles) {
	providers::Store s;
	providers::Connection shown = jellyfin_connection();
	providers::Connection hidden = jellyfin_connection();
	providers::Connection off = jellyfin_connection();
	shown.id.clear();
	hidden.id.clear();
	off.id.clear();
	hidden.in_rail = false;
	off.enabled = false;
	shown = s.add(shown);
	s.add(hidden);
	s.add(off);
	const auto rail = s.rail_shortcuts();
	CHECK_EQ(rail.size(), size_t(1));
	CHECK(rail.size() == 1 && rail[0]->id == shown.id);
}

TEST(provider_store_keeps_a_corrupt_file) {
	fake::reset();
	fake::files["/fake/connections.json"] = "{not json";
	providers::Store s;
	CHECK(!s.load("/fake/connections.json"));
	CHECK(s.all().empty());
	CHECK(fake::files.count("/fake/connections.json.bad") == 1);
	CHECK(fake::files.count("/fake/connections.json") == 0);
}

TEST(provider_store_saves_atomically) {
	providers::Store s;
	providers::Connection c = jellyfin_connection();
	c.id.clear();
	s.add(c);
	fake::reset();
	CHECK(s.save("/fake/connections.json"));
	CHECK(fake::files.count("/fake/connections.json") == 1);
	CHECK(fake::files.count("/fake/connections.json.tmp") == 0); // renamed into place
	providers::Store loaded;
	CHECK(loaded.load("/fake/connections.json"));
	CHECK_EQ(loaded.all().size(), size_t(1));
}

TEST(provider_store_keeps_rail_order_across_a_restart) {
	// The file is the only record of order; loading it must not move the first
	// connection (order 0) behind the second. Regression: order 0 used to mean
	// "missing", so every restart reversed the rail.
	fake::reset();
	providers::Store saved;
	providers::Connection a = jellyfin_connection();
	providers::Connection b = jellyfin_connection();
	a.id.clear();
	b.id.clear();
	a.label = "First";
	b.label = "Second";
	b.base_url = "http://192.168.1.9:8096";
	const providers::Connection stored_a = saved.add(a);
	const providers::Connection stored_b = saved.add(b);
	CHECK(saved.save("/fake/connections.json"));

	providers::Store loaded;
	CHECK(loaded.load("/fake/connections.json"));
	CHECK_EQ(loaded.all().size(), size_t(2));
	const std::vector<const providers::Connection *> rail = loaded.rail_shortcuts();
	CHECK_EQ(rail.size(), size_t(2));
	if (rail.size() == 2) {
		CHECK_EQ(rail[0]->id, stored_a.id);
		CHECK_EQ(rail[1]->id, stored_b.id);
	}
	providers::Connection *found_a = loaded.find(stored_a.id);
	CHECK(found_a != nullptr);
	if (found_a) CHECK_EQ(found_a->order, 0);

	// The next connection still goes last, not on top of a saved slot.
	providers::Connection c = jellyfin_connection();
	c.id.clear();
	c.label = "Third";
	c.base_url = "http://192.168.1.10:8096";
	const providers::Connection stored_c = loaded.add(c);
	CHECK_EQ(stored_c.order, 2);
	CHECK_EQ(loaded.rail_shortcuts().back()->id, stored_c.id);
}

// --- Jellyfin parsing --------------------------------------------------------------

TEST(jellyfin_parses_auth_and_requires_a_token) {
	jellyfin::Auth auth;
	std::string error;
	CHECK(jellyfin::parse_auth(
			R"({"User":{"Id":"u1","Name":"owner"},"AccessToken":"tok","ServerName":"Jelly","ServerVersion":"10.9"})",
			auth, error));
	CHECK_EQ(auth.user_id, std::string("u1"));
	CHECK_EQ(auth.token, std::string("tok"));
	CHECK_EQ(auth.server_name, std::string("Jelly"));
	CHECK(jellyfin::parse_auth(R"({"User":{"Id":"u1"},"AccessToken":""})", auth, error) == false);
	CHECK(!error.empty());
}

TEST(jellyfin_parses_libraries_and_skips_playlists) {
	std::vector<jellyfin::Library> views;
	CHECK(jellyfin::parse_views(
			R"({"Items":[{"Id":"1","Name":"Movies","CollectionType":"movies"},)"
			R"({"Id":"2","Name":"Shows","CollectionType":"tvshows"},)"
			R"({"Id":"3","Name":"Playlists","CollectionType":"playlists"}]})",
			views));
	CHECK_EQ(views.size(), size_t(2));
	CHECK_EQ(views[0].type, std::string("movies"));
	CHECK_EQ(views[1].name, std::string("Shows"));
}

TEST(jellyfin_parses_items_with_progress) {
	std::vector<jellyfin::Item> items;
	CHECK(jellyfin::parse_items(
			R"({"Items":[{"Id":"i1","Name":"Dune","Type":"Movie","ProductionYear":2021,")"
			R"(DateCreated":"2024-05-01T12:34:56.0000000Z",)"
			R"("RunTimeTicks":3600000000,"ImageTags":{"Primary":"tag1"},"UserData":{"PlaybackPositionTicks":900000000}}]})",
			items));
	CHECK_EQ(items.size(), size_t(1));
	if (items.size() == 1) {
		CHECK_EQ(items[0].name, std::string("Dune"));
		CHECK_EQ(items[0].year, 2021);
		CHECK_EQ(items[0].date_created, int64_t(1714566896));
		CHECK_EQ(items[0].image_tag, std::string("tag1"));
		CHECK_NEAR(items[0].progress(), 0.25, 0.001);
		CHECK_EQ(items[0].minutes_left(), 4);
	}
}

TEST(jellyfin_parses_episode_labels) {
	jellyfin::Item e;
	e.type = "Episode";
	e.season = 2;
	e.episode = 5;
	e.runtime_ticks = 27000000000LL; // 45 min
	CHECK_EQ(e.episode_label(), std::string("S2 \xC2\xB7 E5  \xC2\xB7  45:00"));
	CHECK(e.is_episode());
	CHECK(!e.is_series());
}

TEST(jellyfin_every_browse_path_asks_for_backdrops) {
	// 1.9.1: a browse or metadata request that omits Backdrop from
	// EnableImageTypes makes Jellyfin leave BackdropImageTags out of the answer,
	// so the screen falls back to the empty native backdrop. One assertion per
	// path, so a future query cannot lose it silently.
	const std::vector<std::string> paths = {
		jellyfin::items_path("u1", "lib", 0, 60),
		jellyfin::latest_path("u1", "lib", 12),
		jellyfin::latest_path("u1", std::string(), 4, 12),
		jellyfin::resume_path("u1", 12),
		jellyfin::episodes_path("u1", "series1"),
		jellyfin::item_path("u1", "item1"),
		jellyfin::search_page_path("u1", "star wars", 0, 30),
		jellyfin::provider_lookup_path("u1", "imdb", "tt1", 5),
	};
	for (const std::string &path : paths) {
		CHECK(path.find("EnableImageTypes=Primary,Backdrop") != std::string::npos);
	}
}

TEST(jellyfin_parses_playback_sources) {
	std::vector<jellyfin::MediaSource> sources;
	CHECK(jellyfin::parse_playback(
			R"({"MediaSources":[{"Id":"s1","Name":"1080p","Container":"mkv",)"
			R"("SupportsDirectPlay":true,"DirectStreamUrl":"/Videos/i1/stream?static=true&mediaSourceId=s1"}]})",
			sources));
	CHECK_EQ(sources.size(), size_t(1));
	if (sources.size() == 1) {
		CHECK(sources[0].supports_direct_play);
		CHECK_EQ(sources[0].play_method, std::string("DirectPlay"));
		CHECK(sources[0].direct_url.find("/Videos/i1/stream") == 0);
	}
	// Artwork and API paths never carry the token.
	CHECK(jellyfin::image_path("i1", "tag1", 640, false).find("token") == std::string::npos);
	CHECK(jellyfin::items_path("u1", "lib", 0, 60).find("EnableImageTypes=Primary,Backdrop") != std::string::npos);
        CHECK(jellyfin::items_path("u1", "lib", 0, 60).find("ImageTypeLimit=2") != std::string::npos);
	CHECK(jellyfin::items_path("u1", "lib", 0, 60).find("secret") == std::string::npos);
}

TEST(jellyfin_playback_prefers_direct_play_then_remux) {
	// A server that must remux (container/protocol) still sends ordinary HTTP
	// bytes: DirectStream is a usable route, but it is labelled as such.
	std::vector<jellyfin::MediaSource> sources;
	CHECK(jellyfin::parse_playback(
			R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":false,"SupportsDirectStream":true,)"
			R"("DirectStreamUrl":"/Videos/i1/stream?static=true&mediaSourceId=s1",)"
			R"("TranscodingUrl":"/videos/i1/master.m3u8"}]})",
			sources));
	CHECK_EQ(sources.size(), size_t(1));
	if (sources.size() == 1) {
		CHECK_EQ(sources[0].play_method, std::string("DirectStream"));
		CHECK(sources[0].has_direct_url());
		CHECK(!sources[0].transcode_only());
	}
}

TEST(jellyfin_playback_does_not_pretend_a_transcode_is_direct) {
	std::vector<jellyfin::MediaSource> sources;
	CHECK(jellyfin::parse_playback(
			R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":false,"SupportsDirectStream":false,)"
			R"("DirectStreamUrl":"/Videos/i1/stream?static=true",)"
			R"("TranscodingUrl":"/videos/i1/master.m3u8?api_key=should-not-be-used"}]})",
			sources));
	CHECK_EQ(sources.size(), size_t(1));
	if (sources.size() == 1) {
		// The HLS playlist is not a byte range: the byte reader cannot open it,
		// so it must not be offered as a direct URL.
		CHECK(sources[0].transcode_only());
		CHECK(!sources[0].has_direct_url());
	}
}

TEST(jellyfin_progress_body_is_scoped_to_the_item) {
	const std::string body = jellyfin::progress_body("i1", "s1", 1234, true, "DirectPlay");
	CHECK(body.find("\"ItemId\":\"i1\"") != std::string::npos);
	CHECK(body.find("\"PositionTicks\":1234") != std::string::npos);
	CHECK(body.find("\"IsPaused\":true") != std::string::npos);
	CHECK(body.find("secret-token") == std::string::npos);
}

TEST(jellyfin_errors_are_readable) {
	http::Response r;
	r.status = 401;
	CHECK(jellyfin::error_for(r, "nope").find("sign-in") != std::string::npos);
	r.status = 403;
	CHECK(jellyfin::error_for(r, "nope").find("not allowed") != std::string::npos);
	r.status = 0;
	r.error = "Could not resolve host: jelly.example";
	CHECK(jellyfin::error_for(r, "nope").find("find that server") != std::string::npos);
	r.error = "SSL certificate problem: self signed certificate";
	CHECK(jellyfin::error_for(r, "nope").find("certificate") != std::string::npos);
	r.error = "Connection timed out";
	CHECK(jellyfin::error_for(r, "nope").find("too long") != std::string::npos);
	r.error = "Couldn't connect to server";
	CHECK(jellyfin::error_for(r, "nope").find("Couldn't reach") != std::string::npos);
}

TEST(jellyfin_server_label_is_the_host) {
	CHECK_EQ(jellyfin::server_label("https://jelly.example"), std::string("jelly.example"));
	CHECK_EQ(jellyfin::server_label("http://192.168.1.5:8096"), std::string("192.168.1.5:8096"));
	CHECK_EQ(jellyfin::server_label(""), std::string("Jellyfin"));
}

// --- Jellyfin requests -------------------------------------------------------------

TEST(jellyfin_login_posts_credentials_in_the_body) {
	fake::reset();
	fake::handler = [](const http::Request &r) {
		CHECK_EQ(r.method, std::string("POST"));
		CHECK(r.url.find("/Users/AuthenticateByName") != std::string::npos);
		CHECK(header_contains(r, "MediaBrowser"));
		CHECK(header_contains(r, "DeviceId=\"PRISM-PS4-1\""));
		CHECK(r.body.find("\"Username\":\"owner\"") != std::string::npos);
		CHECK(r.body.find("\"Pw\":\"hunter2\"") != std::string::npos);
		return fake::json(R"({"User":{"Id":"u1","Name":"owner"},"AccessToken":"tok"})");
	};
	jellyfin::Auth got;
	std::string error;
	bool called = false;
	jellyfin::login(jellyfin_connection(), "owner", "hunter2",
			[&](bool ok, const jellyfin::Auth &auth, const std::string &err) {
				called = true;
				got = auth;
				error = err;
			});
	fake::settle();
	CHECK(called);
	CHECK(error.empty());
	CHECK_EQ(got.token, std::string("tok"));
	CHECK_EQ(got.user_id, std::string("u1"));
}

TEST(jellyfin_authorization_header_carries_the_identity_and_token) {
	const std::string header = jellyfin::authorization_header("dev-1", "1.6.1", "tok");
	CHECK(header.rfind("Authorization: MediaBrowser ", 0) == 0);
	CHECK(header.find("Client=\"Prism\"") != std::string::npos);
	CHECK(header.find("DeviceId=\"dev-1\"") != std::string::npos);
	CHECK(header.find("Version=\"1.6.1\"") != std::string::npos);
	CHECK(header.find("Token=\"tok\"") != std::string::npos);
	// Sign-in has no token yet: that scheme is what registers the device.
	const std::string login = jellyfin::login_authorization("dev-1", "1.6.1");
	CHECK(login.find("Token=") == std::string::npos);
	// A quote or a line break in a value cannot end the scheme or add a header.
	const std::string hostile = jellyfin::authorization_header("d\"x\r\nInjected: yes", "1.6.1", "t\r\n");
	CHECK(hostile.find('\r') == std::string::npos);
	CHECK(hostile.find('\n') == std::string::npos);
}

TEST(jellyfin_requests_use_the_header_not_the_url) {
	fake::reset();
	fake::handler = [](const http::Request &r) {
		// Jellyfin 10.11 moved X-Emby-Token behind a legacy flag (off by default
		// in 12.x); the MediaBrowser Authorization scheme works on every version.
		CHECK(header_contains(r, "Authorization: MediaBrowser"));
		CHECK(header_contains(r, "Token=\"secret-token\""));
		CHECK(!header_contains(r, "X-Emby-Token"));
		CHECK(r.url.find("secret-token") == std::string::npos);
		return fake::json(R"({"Items":[{"Id":"i1","Name":"Dune","Type":"Movie"}]})");
	};
	std::vector<jellyfin::Item> got;
	jellyfin::ItemsDone done = [&](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
		if (ok) got = items;
	};
	jellyfin::fetch_items(jellyfin_connection(), "lib1", 0, 60, done);
	fake::settle();
	CHECK_EQ(got.size(), size_t(1));
}

TEST(jellyfin_view_libraries_reports_errors) {
	fake::reset();
	fake::handler = [](const http::Request &) { return fake::json("{}", 401); };
	std::string error;
	bool called = false;
	jellyfin::fetch_views(jellyfin_connection(), [&](bool ok, std::vector<jellyfin::Library> &, const std::string &err) {
		called = true;
		CHECK(!ok);
		error = err;
	});
	fake::settle();
	CHECK(called);
	CHECK(error.find("Sign in again") != std::string::npos);
}

TEST(jellyfin_refused_token_is_not_reported_as_a_wrong_password) {
	// The regression the owner hit on a real server: AuthenticateByName
	// succeeded (the device appeared in the server's dashboard) and the very
	// next request answered 401 because the token was sent in the legacy
	// X-Emby-Token header. That must read as a refused session, not as bad
	// credentials.
	fake::reset();
	fake::handler = [](const http::Request &) { return fake::json("{}", 401); };
	std::string error;
	jellyfin::fetch_views(jellyfin_connection(), [&](bool ok, std::vector<jellyfin::Library> &, const std::string &err) {
		CHECK(!ok);
		error = err;
	});
	fake::settle();
	CHECK(jellyfin::session_rejected(error));
	CHECK(error.find("password") == std::string::npos);
	CHECK(error.find("Sign in again") != std::string::npos);
}

TEST(jellyfin_test_connection_reports_the_signed_in_account) {
	fake::reset();
	fake::handler = [](const http::Request &r) {
		CHECK(r.url.find("/Users/Me") != std::string::npos);
		CHECK(header_contains(r, "Token=\"secret-token\""));
		return fake::json(R"({"Id":"u1","Name":"owner"})");
	};
	bool called = false, ok = false;
	std::string detail;
	jellyfin::test_connection(jellyfin_connection(), [&](bool good, const std::string &text) {
		called = true;
		ok = good;
		detail = text;
	});
	fake::settle();
	CHECK(called);
	CHECK(ok);
	CHECK(detail.find("owner") != std::string::npos);
}

TEST(jellyfin_test_connection_explains_a_refused_session) {
	fake::reset();
	fake::handler = [](const http::Request &) { return fake::json("{}", 401); };
	bool called = false, ok = true;
	std::string detail;
	jellyfin::test_connection(jellyfin_connection(), [&](bool good, const std::string &text) {
		called = true;
		ok = good;
		detail = text;
	});
	fake::settle();
	CHECK(called);
	CHECK(!ok);
	CHECK(jellyfin::session_rejected(detail));
}

TEST(jellyfin_playback_turns_server_paths_into_full_urls) {
	fake::reset();
	fake::handler = [](const http::Request &r) {
		CHECK(r.url.find("/Items/i1/PlaybackInfo") != std::string::npos);
		return fake::json(
				R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true,)"
				R"("DirectStreamUrl":"/Videos/i1/stream?static=true&mediaSourceId=s1"}]})");
	};
	std::vector<jellyfin::MediaSource> sources;
	bool called = false;
	jellyfin::fetch_playback(jellyfin_connection(), "i1",
			[&](bool ok, std::vector<jellyfin::MediaSource> &list, const std::string &) {
				called = true;
				if (ok) sources = list;
			});
	fake::settle();
	CHECK(called);
	CHECK_EQ(sources.size(), size_t(1));
	CHECK(sources.size() == 1 && sources[0].direct_url.rfind("https://jelly.example/Videos/i1/stream", 0) == 0);
}

TEST(jellyfin_skips_av1_direct_and_remux_routes_and_can_use_another_copy) {
	fake::reset();
	bool with_h264 = true;
	fake::handler = [&](const http::Request &r) {
		const Json body = Json::parse(r.body);
		const auto codecs = body["DeviceProfile"]["DirectPlayProfiles"][size_t(0)]["VideoCodec"].as_string();
		CHECK(codecs.find("h264") != std::string::npos);
		// The AV1 answer is a platform rule: the console skips it, the PC decodes it.
		if (jellyfin::av1_decode_available()) CHECK(codecs.find("av1") != std::string::npos);
		else CHECK(codecs.find("av1") == std::string::npos);
		std::string list = R"({"Id":"av","SupportsDirectPlay":true,"SupportsDirectStream":true,"DirectStreamUrl":"/video","MediaStreams":[{"Type":"Video","Codec":"AV1"}]})";
		if (with_h264) list += R"(,{"Id":"ok","SupportsDirectPlay":true,"MediaStreams":[{"Type":"Video","Codec":"h264"}]})";
		return fake::json("{\"MediaSources\":[" + list + "]}");
	};
	if (jellyfin::av1_decode_available()) {
		// PC rule: an AV1 copy is taken as it is, with no transcode.
		with_h264 = false;
		bool called = false;
		jellyfin::fetch_playback(jellyfin_connection(), "i1",
				[&](bool ok, std::vector<jellyfin::MediaSource> &sources, const std::string &) {
					called = true;
					CHECK(ok);
					CHECK(sources.size() == 1 && sources.front().id == "av");
					CHECK(sources.front().video_playable());
					CHECK(sources.front().has_direct_url());
				});
		fake::settle();
		CHECK(called);
		return;
	}
	for (bool alternate : {true, false}) {
		with_h264 = alternate;
		bool called = false;
		jellyfin::fetch_playback(jellyfin_connection(), "i1",
				[&](bool ok, std::vector<jellyfin::MediaSource> &sources, const std::string &error) {
					called = true;
					CHECK(ok == alternate);
					if (alternate) {
						CHECK(sources.size() == 2 && sources.front().id == "ok" && sources.front().has_direct_url());
					} else {
						CHECK(error.find("AV1") != std::string::npos);
					}
					for (const auto &source : sources) {
						if (source.id == "av") CHECK(!source.has_direct_url());
					}
				});
		fake::settle();
		CHECK(called);
	}
}

TEST(jellyfin_playback_profile_caps_ps4_to_1080p) {
        // Switchfin's PS4 target is 1080p/8 Mbps. Prism allows a little more
        // bitrate but must never ask the server to prefer a 4K direct copy.
        fake::reset();
        std::string sent;
        fake::handler = [&](const http::Request &r) {
                sent = r.body;
                return fake::json(R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true}]})");
        };
        jellyfin::fetch_playback(jellyfin_connection(), "i1", [](bool, std::vector<jellyfin::MediaSource> &, const std::string &) {});
        fake::settle();
        const Json body = Json::parse(sent);
        CHECK(body["MaxStreamingBitrate"].as_int() <= 12000000);
        bool capped = false;
        for (const Json &profile : body["DeviceProfile"]["CodecProfiles"].elements()) {
                for (const Json &condition : profile["Conditions"].elements()) {
                        if (condition["Property"].as_string() == "Height" && condition["Value"].as_int() == 1080) capped = true;
                }
        }
        CHECK(capped);
}

TEST(jellyfin_profile_asks_for_sidecar_subtitles_on_the_desktop) {
	// 2.0.9: the platform check was inverted: the console got the sidecar
	// subtitle formats and the PC did not. The profile belongs on the PC; the
	// console keeps its old shape. (SubtitleStreamIndex=-1 already asks for no
	// subtitle selection; this pins the profile shape, not a burn-in change.)
	fake::reset();
	std::string sent;
	fake::handler = [&](const http::Request &r) {
		sent = r.body;
		return fake::json(R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true}]})");
	};
	jellyfin::fetch_playback(jellyfin_connection(), "i1", [](bool, std::vector<jellyfin::MediaSource> &, const std::string &) {});
	fake::settle();
	const Json body = Json::parse(sent);
	CHECK_EQ(body["SubtitleStreamIndex"].as_int(), int64_t(-1));
	CHECK_EQ(body["SubtitleMethod"].as_string(), std::string("External"));
	const Json &subtitles = body["DeviceProfile"]["SubtitleProfiles"];
	if (jellyfin::av1_decode_available()) {
		CHECK(subtitles.is_array());
		CHECK(subtitles.size() > 0);
		bool external = false;
		for (const Json &one : subtitles.elements()) {
			if (one["Format"].as_string() == "srt" && one["Method"].as_string() == "External") external = true;
		}
		CHECK(external);
	} else {
		CHECK(subtitles.is_null());
	}
}

TEST(jellyfin_builds_the_static_route_when_only_direct_play_is_flagged) {
	// Real servers may answer SupportsDirectPlay without DirectStreamUrl. That is
	// still playable through Jellyfin's documented static stream route.
	fake::reset();
	fake::handler = [](const http::Request &) {
		return fake::json(R"({"MediaSources":[{"Id":"s9","SupportsDirectPlay":true}]})");
	};
	std::vector<jellyfin::MediaSource> sources;
	jellyfin::fetch_playback(jellyfin_connection(), "i7",
			[&](bool ok, std::vector<jellyfin::MediaSource> &list, const std::string &) {
				if (ok) sources = list;
			});
	fake::settle();
	CHECK_EQ(sources.size(), size_t(1));
	if (sources.size() == 1) {
		CHECK_EQ(sources[0].direct_url,
				std::string("https://jelly.example/Videos/i7/stream?static=true&mediaSourceId=s9"));
		CHECK_EQ(sources[0].play_method, std::string("DirectPlay"));
	}
}

// --- Library discovery -------------------------------------------------------------

TEST(provider_views_keep_mixed_libraries) {
	// Jellyfin's "Mixed Movies and Shows" library has no CollectionType. 1.6.3
	// dropped it, so a server looked like it only had its first category.
	const std::string body = R"({"Items":[
		{"Id":"lib-movies","Name":"Movies","CollectionType":"movies"},
		{"Id":"lib-shows","Name":"TV Shows","CollectionType":"tvshows"},
		{"Id":"lib-mixed","Name":"Movies & Shows"},
		{"Id":"lib-music","Name":"Music","CollectionType":"music"},
		{"Id":"lib-list","Name":"Playlists","CollectionType":"playlists"}]})";
	std::vector<jellyfin::Library> views;
	CHECK(jellyfin::parse_views(body, views));
	CHECK_EQ(views.size(), size_t(4)); // playlists are still skipped
	CHECK_EQ(views[2].name, std::string("Movies & Shows"));
	CHECK_EQ(views[2].type, std::string("mixed"));
	CHECK(views[2].browsable());
	CHECK(views[2].is_mixed());
	CHECK(views[0].browsable());
	CHECK(!views[3].browsable()); // Music is not a movie/TV grid
}

TEST(provider_home_paths_scope_to_the_library) {
	const std::string latest = jellyfin::latest_path("u1", "lib-mixed", 12);
	CHECK(latest.find("/Users/u1/Items?") != std::string::npos);
	CHECK(latest.find("ParentId=lib-mixed") != std::string::npos);
	CHECK(latest.find("SortBy=DateCreated") != std::string::npos);
	CHECK(latest.find("Fields=") != std::string::npos);
	CHECK(latest.find("DateCreated,") != std::string::npos);
	CHECK(latest.find("IncludeItemTypes=Movie,Series") != std::string::npos);
	CHECK(latest.find("Limit=12") != std::string::npos);
	const std::string paged = jellyfin::latest_path("u1", "lib-mixed", 24, 24);
	CHECK(paged.find("StartIndex=24") != std::string::npos);
	CHECK(paged.find("Limit=24") != std::string::npos);
	const std::string resume = jellyfin::resume_path("u1", 8);
	CHECK(resume.find("/Users/u1/Items/Resume") != std::string::npos);
	CHECK(resume.find("MediaTypes=Video") != std::string::npos);
	CHECK(resume.find("Limit=8") != std::string::npos);
	// The token never travels in a path.
	CHECK(latest.find("token") == std::string::npos);
}

TEST(jellyfin_search_asks_the_server_and_encodes_the_term) {
	const std::string path = jellyfin::search_path("u1", "dune part two & more", 20);
	CHECK(path.find("/Users/u1/Items") == 0);
	CHECK(path.find("SearchTerm=dune%20part%20two%20%26%20more") != std::string::npos);
	CHECK(path.find("IncludeItemTypes=Movie,Series") != std::string::npos);
	CHECK(path.find("ProviderIds") != std::string::npos);
	CHECK(path.find("Limit=20") != std::string::npos);
	// A single search answer stays bounded; reaching further matches uses the
	// server cursor rather than a bigger download.
	CHECK(jellyfin::search_path("u1", "x", 100000).find("Limit=60") != std::string::npos);
	const std::string page = jellyfin::search_page_path("u1", "x", 120, 200);
	CHECK(page.find("StartIndex=120") != std::string::npos);
	CHECK(page.find("Limit=200") != std::string::npos);
	CHECK(page.find("SearchTerm=x") != std::string::npos);
	CHECK(page.find("OfficialRating") != std::string::npos);
}

TEST(jellyfin_favorite_uses_the_users_favorite_route) {
        CHECK_EQ(jellyfin::favorite_path("u1", "m1"), std::string("/Users/u1/FavoriteItems/m1"));
        fake::reset();
        std::string method, url;
        fake::handler = [&](const http::Request &r) {
                method = r.method;
                url = r.url;
                return fake::json("", 204);
        };
        bool done = false, ok = false;
        jellyfin::set_favorite(jellyfin_connection(), "m1", true, [&](bool answered, const std::string &) {
                done = true;
                ok = answered;
        });
        fake::settle();
        CHECK(done);
        CHECK(ok);
        CHECK_EQ(method, std::string("POST"));
        CHECK(url.find("/Users/user1/FavoriteItems/m1") != std::string::npos);

        method.clear();
        done = ok = false;
        jellyfin::set_favorite(jellyfin_connection(), "m1", false, [&](bool answered, const std::string &) {
                done = true;
                ok = answered;
        });
        fake::settle();
        CHECK(done);
        CHECK(ok);
        CHECK_EQ(method, std::string("DELETE"));
}

TEST(jellyfin_clear_resume_writes_the_user_data_route) {
        fake::reset();
        std::string method, url, body;
        fake::handler = [&](const http::Request &r) {
                method = r.method;
                url = r.url;
                body = r.body;
                return fake::json("", 200);
        };
        bool done = false, ok = false;
        jellyfin::clear_resume(jellyfin_connection(), "ep1", [&](bool answered, const std::string &) {
                done = true;
                ok = answered;
        });
        fake::settle();
        CHECK(done);
        CHECK(ok);
        CHECK_EQ(method, std::string("POST"));
        CHECK(url.find("/Users/user1/Items/ep1/UserData") != std::string::npos);
        CHECK(body.find("\"PlaybackPositionTicks\":0") != std::string::npos);
}

TEST(jellyfin_provider_lookup_is_scoped_to_one_id) {
	const std::string path = jellyfin::provider_lookup_path("u1", "Imdb", "tt1160419", 5);
	CHECK(path.find("AnyProviderIdEquals=Imdb.tt1160419") != std::string::npos);
	CHECK(path.find("Limit=5") != std::string::npos);
}

TEST(jellyfin_parses_provider_ids_for_matching) {
	std::vector<jellyfin::Item> items;
	CHECK(jellyfin::parse_items(
			R"({"Items":[{"Id":"m1","Name":"Dune","Type":"Movie","ProductionYear":2021,)"
			R"("ProviderIds":{"Imdb":"tt1160419","Tmdb":"438631"}}]})",
			items));
	CHECK_EQ(items.size(), size_t(1));
	if (items.size() == 1) {
		CHECK_EQ(items[0].imdb_id, std::string("tt1160419"));
		CHECK_EQ(items[0].tmdb_id, std::string("438631"));
	}
	CHECK(jellyfin::parse_items(
			R"({"Items":[{"Id":"e2","Name":"Hands","Type":"Episode","SeriesId":"s1",)"
			R"("ParentIndexNumber":1,"IndexNumber":2,"SeriesProviderIds":{"Imdb":"tt14452776"}}]})",
			items));
	CHECK_EQ(items.size(), size_t(1));
	if (items.size() == 1) CHECK_EQ(items[0].series_imdb_id, std::string("tt14452776"));
}

TEST(jellyfin_created_dates_are_real_or_zero) {
	CHECK_EQ(jellyfin::parse_created("2024-05-01T12:34:56.0000000Z"), int64_t(1714566896));
	CHECK_EQ(jellyfin::parse_created(""), int64_t(0));
	CHECK_EQ(jellyfin::parse_created("not a date"), int64_t(0));
}

TEST(providers_name_kinds_and_route_emby) {
        CHECK(std::string(providers::kind_name(providers::Kind::PLEX)) == "Plex");
        CHECK(std::string(providers::kind_name(providers::Kind::EMBY)) == "Emby");
        CHECK(std::string(providers::kind_name(providers::Kind::YOUTUBE)) == "YouTube");
        CHECK(providers::implemented(providers::Kind::JELLYFIN));
        CHECK(providers::implemented(providers::Kind::EMBY));
        CHECK(providers::implemented(providers::Kind::PLEX));
        CHECK(!providers::implemented(providers::Kind::YOUTUBE));
        CHECK(providers::is_server(providers::Kind::PLEX));
        CHECK(!providers::is_server(providers::Kind::STREMIO));
        providers::Connection plex;
        plex.id = "p1";
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        plex.enabled = true;
        CHECK(providers::supports(plex, providers::CAP_BROWSE));
        CHECK(providers::supports(plex, providers::CAP_PLAY));
        CHECK(providers::supports(plex, providers::CAP_SEARCH));
        providers::Connection emby = jellyfin_connection();
        emby.kind = providers::Kind::EMBY;
        CHECK(providers::supports(emby, providers::CAP_BROWSE));
        CHECK(providers::supports(emby, providers::CAP_PLAY));
        CHECK(providers::supports(emby, providers::CAP_SEARCH));
        CHECK(providers::supports(emby, providers::CAP_UNIFIED));
}

TEST(plex_artwork_uses_the_server_path_without_a_token) {
        CHECK(plex::is_artwork_path("/library/metadata/1/thumb/2"));
        CHECK(!plex::is_artwork_path("tag"));
        const std::string url = plex::artwork_url("http://plex:32400", "/library/metadata/1/thumb/2", "p1");
        CHECK(url.rfind("http://plex:32400/library/metadata/1/thumb/2?", 0) == 0);
        CHECK(url.find("prism=p1") != std::string::npos);
        CHECK(url.find("X-Plex-Token") == std::string::npos);
}

TEST(plex_requests_use_the_token_header) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                CHECK(header_contains(r, "X-Plex-Token: secret-token"));
                CHECK(r.url.find("secret-token") == std::string::npos);
                CHECK(r.url.find("/library/sections") != std::string::npos);
                return fake::json(R"({"MediaContainer":{"Directory":[)"
                                  R"({"key":"1","title":"Movies","type":"movie"},)"
                                  R"({"key":"2","title":"Shows","type":"show"}]}})");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        std::vector<jellyfin::Library> views;
        jellyfin::fetch_views(plex, [&](bool ok, std::vector<jellyfin::Library> &out, const std::string &) {
                if (ok) views = out;
        });
        fake::settle();
        CHECK_EQ(views.size(), size_t(2));
        if (views.size() == 2) {
                CHECK_EQ(views[0].id, std::string("1"));
                CHECK_EQ(views[0].type, std::string("movies"));
                CHECK_EQ(views[1].type, std::string("tvshows"));
        }
}

TEST(plex_maps_metadata_and_provider_ids) {
        fake::reset();
        fake::handler = [](const http::Request &) {
                return fake::json(R"({"MediaContainer":{"Metadata":[{"ratingKey":"10","type":"movie",)"
                                  R"("title":"Dune","summary":"Spice.","contentRating":"PG-13","year":2021,)"
                                  R"("addedAt":1700000000,"duration":9000000,"viewOffset":60000,"viewCount":0,)"
                                  R"("thumb":"/library/metadata/10/thumb/1","Guid":[)"
                                  R"({"id":"imdb://tt1160419"},{"id":"tmdb://438631"}]}]}})");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        std::vector<jellyfin::Item> items;
        jellyfin::fetch_items(plex, "1", 0, 60, [&](bool ok, std::vector<jellyfin::Item> &out, const std::string &) {
                if (ok) items = out;
        });
        fake::settle();
        CHECK_EQ(items.size(), size_t(1));
        if (items.size() == 1) {
                CHECK_EQ(items[0].id, std::string("10"));
                CHECK_EQ(items[0].type, std::string("Movie"));
                CHECK_EQ(items[0].imdb_id, std::string("tt1160419"));
                CHECK_EQ(items[0].tmdb_id, std::string("438631"));
                CHECK_EQ(items[0].year, 2021);
                CHECK_EQ(items[0].position_ticks, int64_t(600000000));
                CHECK_EQ(items[0].library_id, std::string("1"));
        }
}

TEST(plex_metadata_keeps_the_library_it_came_from) {
        // Real Plex metadata names its section (librarySectionID). Without it,
        // the card's own-item lookup returned no library id, so a profile with
        // library allowlists refused the card's Plex copy.
        fake::reset();
        fake::handler = [](const http::Request &r) {
                CHECK(r.url.find("/library/metadata/10") != std::string::npos);
                return fake::json(R"({"MediaContainer":{"Metadata":[{"ratingKey":"10","type":"movie",)"
                                  R"("title":"Dune","librarySectionID":"2"}]}})");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        jellyfin::Item item;
        bool ok = false;
        jellyfin::fetch_item(plex, "10", [&](bool result, jellyfin::Item &out, const std::string &) {
                ok = result;
                if (result) item = out;
        });
        fake::settle();
        CHECK(ok);
        CHECK_EQ(item.library_id, std::string("2"));
}

TEST(plex_playback_prefers_direct_and_keeps_an_hls_route) {
        fake::reset();
        fake::handler = [](const http::Request &) {
                return fake::json(R"({"MediaContainer":{"Metadata":[{"ratingKey":"10","Media":[)"
                                  R"({"id":1,"title":"1080p","videoCodec":"h264","audioCodec":"aac","height":1080,)"
                                  R"("bitrate":8000,"duration":9000000,"Part":[{"id":5,)"
                                  R"("key":"/library/parts/5/file.mp4","container":"mp4"}]}]}]}})");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        std::vector<jellyfin::MediaSource> sources;
        jellyfin::fetch_playback(plex, "10", [&](bool ok, std::vector<jellyfin::MediaSource> &out, const std::string &) {
                if (ok) sources = out;
        });
        fake::settle();
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) {
                CHECK_EQ(sources[0].play_method, std::string("DirectPlay"));
                CHECK_EQ(sources[0].direct_url, std::string("http://plex.local:32400/library/parts/5/file.mp4"));
                CHECK(!sources[0].transcoding_url.empty());
                CHECK_EQ(sources[0].video_codec, std::string("h264"));
                CHECK_EQ(sources[0].bitrate, int64_t(8000000));
                CHECK(sources[0].transcoding_url.find("videoResolution=1920x1080") != std::string::npos);
                // Plex's "auto" lets the server pick and burn a default subtitle
                // into the video; Prism asks for no subtitle on a transcode.
                CHECK(sources[0].transcoding_url.find("subtitles=none") != std::string::npos);
                CHECK(sources[0].transcoding_url.find("subtitles=auto") == std::string::npos);
        }
}

TEST(plex_av1_never_becomes_direct_play) {
        fake::reset();
        fake::handler = [](const http::Request &) {
                return fake::json(R"({"MediaContainer":{"Metadata":[{"ratingKey":"11","Media":[)"
                                  R"({"id":1,"title":"AV1","videoCodec":"av1","audioCodec":"aac","height":2160,)"
                                  R"("Part":[{"id":6,"key":"/library/parts/6/file.mkv","container":"mkv"}]}]}]}})");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        std::vector<jellyfin::MediaSource> sources;
        jellyfin::fetch_playback(plex, "11", [&](bool ok, std::vector<jellyfin::MediaSource> &out, const std::string &) {
                if (ok) sources = out;
        });
        fake::settle();
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) {
                CHECK_EQ(sources[0].play_method, std::string("UnsupportedAV1"));
                CHECK(sources[0].direct_url.empty());
                CHECK(!sources[0].transcoding_url.empty());
                CHECK(sources[0].transcoding_url.find("subtitles=none") != std::string::npos);
        }
}

TEST(plex_search_asks_for_guids_and_resume_clear_names_the_item) {
        fake::reset();
        bool searched = false, cleared = false;
        fake::handler = [&](const http::Request &r) {
                if (r.url.find("/search?") != std::string::npos) {
                        searched = true;
                        CHECK(r.url.find("includeGuids=1") != std::string::npos);
                        CHECK(r.url.find("query=Dune") != std::string::npos);
                        return fake::json(R"({"MediaContainer":{"Metadata":[]}})");
                }
                if (r.url.find("/:/timeline") != std::string::npos) {
                        cleared = true;
                        CHECK(r.url.find("ratingKey=10") != std::string::npos);
                        CHECK(r.url.find("key=%2Flibrary%2Fmetadata%2F10") != std::string::npos);
                        CHECK(r.url.find("state=stopped") != std::string::npos);
                        return fake::json("{}");
                }
                return fake::json("{}");
        };
        providers::Connection plex = jellyfin_connection();
        plex.kind = providers::Kind::PLEX;
        plex.base_url = "http://plex.local:32400";
        std::vector<jellyfin::Item> items;
        jellyfin::search(plex, "Dune", 10, [&](bool ok, std::vector<jellyfin::Item> &out, const std::string &) {
                if (ok) items = out;
        });
        jellyfin::clear_resume(plex, "10");
        fake::settle();
        CHECK(searched);
        CHECK(cleared);
}

TEST(emby_requests_use_the_documented_header_pair) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                CHECK(header_contains(r, "X-Emby-Authorization: Emby Client=\"Prism\""));
                CHECK(header_contains(r, "DeviceId=\"PRISM-PS4-1\""));
                CHECK(header_contains(r, "X-Emby-Token: secret-token"));
                CHECK(!header_contains(r, "Authorization: MediaBrowser"));
                CHECK(r.url.find("secret-token") == std::string::npos);
                return fake::json(R"({"Items":[{"Id":"i1","Name":"Dune","Type":"Movie"}]})");
        };
        providers::Connection emby = jellyfin_connection();
        emby.kind = providers::Kind::EMBY;
        std::vector<jellyfin::Item> got;
        jellyfin::fetch_items(emby, "lib1", 0, 60,
                        [&](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
                                if (ok) got = items;
                        });
        fake::settle();
        CHECK_EQ(got.size(), size_t(1));
}

TEST(emby_sign_in_uses_its_own_scheme) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                CHECK(header_contains(r, "X-Emby-Authorization: Emby Client=\"Prism\""));
                CHECK(!header_contains(r, "Authorization: MediaBrowser"));
                return fake::json(R"({"AccessToken":"tok","User":{"Id":"u1","Name":"owner"},)"
                                  R"("ServerName":"Emby"})");
        };
        providers::Connection emby = jellyfin_connection();
        emby.kind = providers::Kind::EMBY;
        bool called = false;
        jellyfin::login(emby, "owner", "hunter2", [&](bool ok, const jellyfin::Auth &auth, const std::string &) {
                called = true;
                CHECK(ok);
                CHECK_EQ(auth.token, std::string("tok"));
        });
        fake::settle();
        CHECK(called);
}

TEST(jellyfin_reads_audio_and_video_codecs) {
        std::vector<jellyfin::MediaSource> sources;
        CHECK(jellyfin::parse_playback(
                        R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true,"DirectStreamUrl":"/v","MediaStreams":[)"
                        R"({"Type":"Video","Codec":"HEVC","Height":1080},{"Type":"Audio","Codec":"DTS","Channels":6},)"
                        R"({"Type":"Audio","Codec":"AAC","Channels":2,"Index":2}],"DefaultAudioStreamIndex":2}]})",
                        sources));
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) {
                CHECK_EQ(sources[0].video_codec, std::string("hevc"));
                CHECK_EQ(sources[0].height, 1080);
                CHECK_EQ(sources[0].audio_codec, std::string("aac"));
                CHECK_EQ(sources[0].audio_channels, 2);
                CHECK(sources[0].audio_playable());
                CHECK(sources[0].video_playable());
        }
        // A DTS-only copy is playable through FFmpeg's software decoder but not
        // through the narrower AvPlayer backend.
        CHECK(jellyfin::parse_playback(
                        R"({"MediaSources":[{"Id":"s2","SupportsDirectPlay":true,"DirectStreamUrl":"/v2",)"
                        R"("MediaStreams":[{"Type":"Video","Codec":"h264","Height":1080},)"
                        R"({"Type":"Audio","Codec":"dts","Channels":6}]}]})",
                        sources));
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) {
                CHECK(sources[0].audio_playable());
                CHECK(!sources[0].audio_playable_hardware());
        }
        CHECK(jellyfin::audio_codec_playable("aac"));
        CHECK(jellyfin::audio_codec_playable("EAC3"));
        // The FFmpeg backend decodes DTS/TrueHD in software; the narrower
        // AvPlayer backend does not. Do not refuse a copy the default can play.
        CHECK(jellyfin::audio_codec_playable("truehd"));
        CHECK(jellyfin::audio_codec_playable("dts"));
        CHECK(!jellyfin::audio_codec_playable_hardware("truehd"));
        CHECK(!jellyfin::audio_codec_playable_hardware("dts"));
        CHECK(jellyfin::audio_codec_playable_hardware("aac"));
        CHECK(jellyfin::audio_codec_playable("")); // unknown is not proof of a fault
}

TEST(jellyfin_episode_order_helpers) {
        std::vector<jellyfin::Item> episodes(4);
        episodes[0].id = "e1"; episodes[0].season = 1; episodes[0].episode = 1; episodes[0].played = true;
        episodes[1].id = "e2"; episodes[1].season = 1; episodes[1].episode = 2;
        episodes[2].id = "e3"; episodes[2].season = 1; episodes[2].episode = 3;
        episodes[3].id = "e4"; episodes[3].season = 2; episodes[3].episode = 1;
        const jellyfin::Item *chosen = jellyfin::choose_episode(episodes, 1, 2);
        CHECK(chosen && chosen->id == "e2");
        // No episode named: the first unwatched regular episode.
        chosen = jellyfin::choose_episode(episodes, 2, 9);
        CHECK(chosen == nullptr);
        chosen = jellyfin::choose_episode(episodes, -1, -1);
        CHECK(chosen && chosen->id == "e2");
        const jellyfin::Item *next = jellyfin::episode_after(episodes, 1, 2);
        CHECK(next && next->id == "e3");
        // Crossing a season boundary follows season/episode order.
        next = jellyfin::episode_after(episodes, 1, 3);
        CHECK(next && next->id == "e4");
        CHECK(jellyfin::episode_after(episodes, 2, 1) == nullptr); // end of the show
        CHECK(jellyfin::episode_after({}, 1, 1) == nullptr);
}

TEST(jellyfin_autoplay_ignores_server_order_and_duplicate_episode_numbers) {
        std::vector<jellyfin::Item> episodes(7);
        const int seasons[] = {2, 1, 1, 0, 1, 1, 1};
        const int numbers[] = {1, 3, 2, 1, 2, 1, 4};
        for (size_t i = 0; i < episodes.size(); ++i) {
                episodes[i].season = seasons[i];
                episodes[i].episode = numbers[i];
                episodes[i].id = std::to_string(i);
        }
        episodes[5].played = true;
        const auto *first = jellyfin::choose_episode(episodes, -1, -1);
        CHECK(first && first->season == 1 && first->episode == 2);
        const auto *next = jellyfin::episode_after(episodes, 1, 2);
        CHECK(next && next->season == 1 && next->episode == 3);
        next = jellyfin::episode_after(episodes, 1, 4);
        CHECK(next && next->season == 2 && next->episode == 1);
        CHECK(jellyfin::episode_after(episodes, 1, 9) == nullptr);
        CHECK(jellyfin::episode_after(episodes, 2, 1) == nullptr);
}

TEST(jellyfin_choose_source_prefers_direct_and_falls_back_to_hls) {
        using jellyfin::MediaSource;
        MediaSource direct;
        direct.id = "direct";
        direct.direct_url = "http://server/Videos/i1/stream";
        direct.play_method = "DirectPlay";
        direct.video_codec = "hevc";
        direct.audio_codec = "aac";
        MediaSource remux;
        remux.id = "remux";
        remux.direct_url = "http://server/Videos/i1/stream?static=true";
        remux.play_method = "DirectStream";
        remux.video_codec = "h264";
        remux.audio_codec = "aac";
        MediaSource transcode;
        transcode.id = "transcode";
        transcode.transcoding_url = "http://server/videos/i1/master.m3u8";
        transcode.play_method = "Transcode";
        transcode.video_codec = "hevc";
        transcode.audio_codec = "dts";

        std::vector<MediaSource> all{ transcode, remux, direct };
        auto choice = jellyfin::choose_source(all, false);
        CHECK(choice.source != nullptr);
        CHECK(!choice.transcode);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("direct"));

        std::vector<MediaSource> only_remux{ transcode, remux };
        choice = jellyfin::choose_source(only_remux, false);
        CHECK(choice.source != nullptr);
        CHECK(!choice.transcode);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("remux"));

        std::vector<MediaSource> only_transcode{ transcode };
        choice = jellyfin::choose_source(only_transcode, false);
        CHECK(choice.source != nullptr);
        CHECK(choice.transcode);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("transcode"));

        // sceAvPlayer cannot read HLS, so the hardware backend has no route.
        choice = jellyfin::choose_source(only_transcode, true);
        CHECK(choice.source == nullptr);
}

TEST(jellyfin_choose_source_transcodes_av1_and_incompatible_audio) {
        using jellyfin::MediaSource;
        MediaSource av1;
        av1.id = "av1";
        // On the PC the AV1 file is direct play: dav1d decodes it in software.
        av1.play_method = jellyfin::av1_decode_available() ? "DirectPlay" : "UnsupportedAV1";
        av1.direct_url = "http://server/Videos/i1/stream";
        av1.video_codec = "av1";
        av1.audio_codec = "aac";
        av1.transcoding_url = "http://server/videos/i1/master.m3u8";
        std::vector<MediaSource> sources{ av1 };
        auto choice = jellyfin::choose_source(sources, false);
        CHECK(choice.source != nullptr);
        if (jellyfin::av1_decode_available()) CHECK(!choice.transcode); // the file itself
        else CHECK(choice.transcode);                                   // the console's transcode

        MediaSource dts;
        dts.id = "dts";
        dts.direct_url = "http://server/Videos/i2/stream";
        dts.play_method = "DirectPlay";
        dts.video_codec = "h264";
        dts.audio_codec = "dts";
        dts.transcoding_url = "http://server/videos/i2/master.m3u8";
        std::vector<MediaSource> dts_only{ dts };
        choice = jellyfin::choose_source(dts_only, false);
        CHECK(choice.source != nullptr);
        CHECK(!choice.transcode); // FFmpeg decodes DTS
        // AvPlayer cannot open the HLS transcode either, so it has no route.
        choice = jellyfin::choose_source(dts_only, true);
        CHECK(choice.source == nullptr);
}

TEST(jellyfin_never_sends_an_episode_id_as_an_imdb_lookup) {
        fake::reset();
        fake::handler = [](const http::Request &) {
                return fake::json(R"({"Items":[{"Id":"i1","Name":"Dune","Type":"Movie"}]})");
        };
        std::vector<jellyfin::Item> found;
        bool ok = false;
        jellyfin::find_by_imdb(jellyfin_connection(), "tt1234567:1:2",
                        [&](bool done, std::vector<jellyfin::Item> &items, const std::string &) {
                                ok = done;
                                found = items;
                        });
        fake::settle();
        CHECK(ok);
        CHECK(found.empty());
        CHECK(fake::requests.empty()); // no malformed key reached the server
        fake::reset();
}

TEST(jellyfin_fallback_sources_skip_the_failed_copy_and_respect_the_backend) {
        using jellyfin::MediaSource;
        MediaSource direct_h264;
        direct_h264.id = "direct-h264";
        direct_h264.direct_url = "http://server/Videos/i1/stream";
        direct_h264.play_method = "DirectPlay";
        direct_h264.video_codec = "h264";
        direct_h264.audio_codec = "aac";
        MediaSource direct_hevc;
        direct_hevc.id = "direct-hevc";
        direct_hevc.direct_url = "http://server/Videos/i1/stream?copy=hevc";
        direct_hevc.play_method = "DirectPlay";
        direct_hevc.video_codec = "hevc";
        direct_hevc.audio_codec = "aac";
        MediaSource av1_transcode;
        av1_transcode.id = "av1";
        av1_transcode.play_method = "UnsupportedAV1";
        av1_transcode.video_codec = "av1";
        av1_transcode.audio_codec = "aac";
        av1_transcode.transcoding_url = "http://server/videos/i1/master.m3u8";
        std::vector<MediaSource> sources{ direct_h264, direct_hevc, av1_transcode };

        auto software = jellyfin::fallback_sources(sources, false, "direct-h264");
        CHECK_EQ(software.size(), size_t(2));
        if (software.size() == 2) {
                CHECK_EQ(software[0].id, std::string("direct-hevc")); // direct first
                CHECK_EQ(software[1].id, std::string("av1"));        // then the transcode
        }
        // The failed copy is not retried.
        for (const MediaSource &s : software) CHECK(s.id != "direct-h264");

        // sceAvPlayer cannot open HLS, and HEVC is not its direct format.
        auto hardware = jellyfin::fallback_sources(sources, true, "direct-h264");
        CHECK(hardware.empty());
}

TEST(jellyfin_choose_source_prefers_a_reliable_1080p_copy_over_4k) {
        using jellyfin::MediaSource;
        MediaSource uhd;
        uhd.id = "uhd";
        uhd.direct_url = "http://server/Videos/i1/stream?copy=uhd";
        uhd.play_method = "DirectPlay";
        uhd.video_codec = "hevc";
        uhd.audio_codec = "aac";
        uhd.height = 2160;
        uhd.bitrate = 45'000'000;
        MediaSource hd;
        hd.id = "hd";
        hd.direct_url = "http://server/Videos/i1/stream?copy=hd";
        hd.play_method = "DirectStream";
        hd.video_codec = "h264";
        hd.audio_codec = "aac";
        hd.height = 1080;
        hd.bitrate = 8'000'000;

        std::vector<MediaSource> sources{ uhd, hd };
        auto choice = jellyfin::choose_source(sources, false);
        CHECK(choice.source != nullptr);
        CHECK(!choice.transcode);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("hd"));

        // The same rule applies to fallbacks after the first copy fails.
        auto rest = jellyfin::fallback_sources(sources, false, "hd");
#if defined(STREMIO_PS4)
        CHECK(rest.empty()); // never fall back to the raw 4K version on the console
#else
        // 2.0.10: the desktop player decodes 4K, so the raw UHD copy is a valid fallback.
        CHECK_EQ(rest.size(), size_t(1));
        if (!rest.empty()) CHECK_EQ(rest[0].id, std::string("uhd"));
#endif

        // DirectPlay still wins when the copies are otherwise comparable.
        MediaSource play = hd;
        play.id = "play";
        play.play_method = "DirectPlay";
        std::vector<MediaSource> same{ hd, play };
        choice = jellyfin::choose_source(same, false);
        CHECK(choice.source != nullptr);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("play"));
}

TEST(jellyfin_reads_source_or_stream_bitrate) {
        std::vector<jellyfin::MediaSource> sources;
        CHECK(jellyfin::parse_playback(
                        R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true,"DirectStreamUrl":"/v",)"
                        R"("BitRate":12000000,"MediaStreams":[{"Type":"Video","Codec":"h264","Height":1080}]}]})",
                        sources));
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) CHECK_EQ(sources[0].bitrate, int64_t(12000000));
        CHECK(jellyfin::parse_playback(
                        R"({"MediaSources":[{"Id":"s2","SupportsDirectPlay":true,"DirectStreamUrl":"/v2",)"
                        R"("MediaStreams":[{"Type":"Video","Codec":"h264","Height":1080,"BitRate":7000000},)"
                        R"({"Type":"Audio","Codec":"aac","BitRate":192000}]}]})",
                        sources));
        CHECK_EQ(sources.size(), size_t(1));
        if (sources.size() == 1) CHECK_EQ(sources[0].bitrate, int64_t(7192000));
}

TEST(provider_store_renames_without_changing_identity) {
        providers::Store s;
        providers::Connection c = jellyfin_connection();
        c.id.clear();
        c = s.add(c);
        CHECK(s.rename(c.id, "  Family Plex  "));
        const providers::Connection *back = s.find(c.id);
        CHECK(back != nullptr);
        if (back) {
                CHECK_EQ(back->label, std::string("Family Plex"));
                CHECK_EQ(back->base_url, std::string("https://jelly.example"));
                CHECK_EQ(back->token, std::string("secret-token"));
                CHECK(back->kind == providers::Kind::JELLYFIN);
        }
        CHECK(!s.rename(c.id, "   "));
        CHECK(!s.rename("missing", "Name"));
        providers::Store loaded;
        CHECK(loaded.from_json(s.to_json()));
        const providers::Connection *saved = loaded.find(c.id);
        CHECK(saved != nullptr);
        if (saved) CHECK_EQ(saved->label, std::string("Family Plex"));
}

TEST(plex_account_pin_and_server_discovery) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                // The short pin, not a strong one: a strong pin's code is a long
                // opaque string that plex.tv/link refuses.
                // The short pin is asked for explicitly (strong=false): a strong
                // pin's code is one long opaque string that plex.tv/link refuses.
                if (r.url == "https://plex.tv/api/v2/pins?strong=false") {
                        return fake::json(R"({"id":42,"code":"ABCD","authToken":null})");
                }
                if (r.url.find("https://plex.tv/api/v2/pins/42?code=ABCD") == 0) {
                        return fake::json(R"({"id":42,"code":"ABCD","authToken":"account-token"})");
                }
                if (r.url.find("https://plex.tv/api/v2/resources?") == 0) {
                        return fake::json(R"([
                          {"name":"Family Plex","clientIdentifier":"srv1","provides":"server","accessToken":"server-token",
                           "connections":[
                             {"protocol":"http","address":"192.168.1.9","port":32400,"uri":"http://192.168.1.9:32400","local":true,"relay":false},
                             {"protocol":"https","address":"192.168.1.9","port":32400,"uri":"https://192-168-1-9.abc.plex.direct:32400","local":true,"relay":false}
                           ]},
                          {"name":"Not a server","clientIdentifier":"client2","provides":"client",
                           "connections":[{"protocol":"https","address":"10.0.0.2","port":32400,"uri":"https://10.0.0.2:32400"}]}
                        ])");
                }
                return fake::json("not found", 404);
        };

        bool pin_ok = false;
        std::string code;
        plex::create_account_pin("PRISM-PLEX-dev", [&](bool ok, const plex::AccountPin &pin, const std::string &) {
                pin_ok = ok;
                code = pin.code;
        });
        fake::settle();
        CHECK(pin_ok);
        CHECK_EQ(code, std::string("ABCD"));
        CHECK(!fake::requests.empty());
        if (!fake::requests.empty()) {
                CHECK_EQ(fake::requests[0].method, std::string("POST"));
                CHECK(header_contains(fake::requests[0], "X-Plex-Client-Identifier: PRISM-PLEX-dev"));
        }

        std::string token;
        plex::poll_account_pin("PRISM-PLEX-dev", 42, "ABCD", [&](bool ok, const plex::AccountPin &pin, const std::string &) {
                if (ok) token = pin.token;
        });
        fake::settle();
        CHECK_EQ(token, std::string("account-token"));

        std::vector<plex::AccountServer> servers;
        bool servers_ok = false;
        plex::fetch_account_servers(token, "PRISM-PLEX-dev", [&](bool ok, std::vector<plex::AccountServer> &list, const std::string &) {
                servers_ok = ok;
                servers = list;
        });
        fake::settle();
        CHECK(servers_ok);
        CHECK_EQ(servers.size(), size_t(1));
        if (!servers.empty()) {
                CHECK_EQ(servers[0].name, std::string("Family Plex"));
                CHECK_EQ(servers[0].uri, std::string("https://192-168-1-9.abc.plex.direct:32400"));
                CHECK_EQ(servers[0].token, std::string("server-token"));
                CHECK_EQ(servers[0].client_id, std::string("srv1"));
        }
}

TEST(jellyfin_quick_connect_returns_a_session_without_a_password) {
        fake::reset();
        bool started = false, polled = false, authenticated = false;
        fake::handler = [&](const http::Request &r) {
                if (r.url.find("/QuickConnect/Initiate") != std::string::npos) {
                        started = true;
                        CHECK_EQ(r.method, std::string("POST"));
                        return fake::json(R"({"Secret":"qc-secret","Code":"123456","Authenticated":false})");
                }
                if (r.url.find("/QuickConnect/Connect?secret=qc-secret") != std::string::npos) {
                        polled = true;
                        // Jellyfin's poll answer has no Secret; the client must keep the one it has.
                        return fake::json(R"({"Authenticated":true})");
                }
                if (r.url.find("/Users/AuthenticateWithQuickConnect") != std::string::npos) {
                        authenticated = true;
                        CHECK(r.body.find("qc-secret") != std::string::npos);
                        return fake::json(R"({"AccessToken":"qc-token","User":{"Id":"u1","Name":"owner"},"ServerName":"Jellyfin"})");
                }
                return fake::json("not found", 404);
        };
        providers::Connection c = jellyfin_connection();
        c.token.clear();
        jellyfin::QuickConnect state;
        std::string error;
        jellyfin::quick_connect_start(c, [&](bool ok, const jellyfin::QuickConnect &out, const std::string &why) {
                CHECK(ok);
                state = out;
                error = why;
        });
        fake::settle();
        CHECK(started);
        CHECK(error.empty());
        CHECK_EQ(state.secret, std::string("qc-secret"));
        CHECK_EQ(state.code, std::string("123456"));

        jellyfin::quick_connect_poll(c, state.secret, [&](bool ok, const jellyfin::QuickConnect &out, const std::string &) {
                CHECK(ok);
                CHECK(out.authenticated);
                CHECK_EQ(out.secret, std::string("qc-secret"));
        });
        fake::settle();
        CHECK(polled);

        jellyfin::Auth auth;
        jellyfin::quick_connect_authenticate(c, state.secret, [&](bool ok, const jellyfin::Auth &out, const std::string &) {
                CHECK(ok);
                auth = out;
        });
        fake::settle();
        CHECK(authenticated);
        CHECK_EQ(auth.token, std::string("qc-token"));
        CHECK_EQ(auth.user_name, std::string("owner"));
}

TEST(server_discovery_parses_addresses_and_ignores_bad_answers) {
        providers::DiscoveredServer server;
        CHECK(providers::parse_discovery_response(
                        R"({"Address":"http://192.168.1.5:8096","Id":"abc","Name":"Living room Jellyfin"})",
                        server));
        CHECK_EQ(server.address, std::string("http://192.168.1.5:8096"));
        CHECK_EQ(server.name, std::string("Living room Jellyfin"));
        CHECK_EQ(server.id, std::string("abc"));

        // A bare host:port is accepted and normalized; a non-HTTP answer is not.
        CHECK(providers::parse_discovery_response(
                        R"({"Address":"192.168.1.6:8096","Id":"def","Name":""})", server));
        CHECK_EQ(server.address, std::string("http://192.168.1.6:8096"));
        CHECK(!server.name.empty());
        CHECK(!providers::parse_discovery_response("not json", server));
        CHECK(!providers::parse_discovery_response(R"({"Address":"ftp://host"})", server));
}

TEST(jellyfin_remote_quality_preference_sets_bandwidth_and_height) {
        fake::reset();
        std::string sent;
        fake::handler = [&](const http::Request &r) {
                sent = r.body;
                return fake::json(R"({"MediaSources":[{"Id":"s1","SupportsDirectPlay":true}]})");
        };
        jellyfin::fetch_playback(jellyfin_connection(), "i1",
                [](bool, std::vector<jellyfin::MediaSource> &, const std::string &) {}, 720);
        fake::settle();
        const Json body = Json::parse(sent);
        CHECK_EQ(body["MaxStreamingBitrate"].as_int(), int64_t(5000000));
        CHECK_EQ(body["DeviceProfile"]["MaxStreamingBitrate"].as_int(), int64_t(5000000));
        CHECK_EQ(body["DeviceProfile"]["CodecProfiles"][0]["Conditions"][0]["Value"].as_int(), int64_t(720));
}

TEST(jellyfin_low_bandwidth_chooses_transcode_and_keeps_same_copy_fallback) {
        jellyfin::MediaSource source;
        source.id = "same";
        source.direct_url = "https://server/video.mp4";
        source.transcoding_url = "https://server/master.m3u8";
        source.play_method = "DirectPlay";
        source.video_codec = "h264";
        source.audio_codec = "aac";
        source.container = "mp4";
        source.height = 1080;
        source.bitrate = 9000000;
        const std::vector<jellyfin::MediaSource> sources{source};
        auto choice = jellyfin::choose_source(sources, false, 720);
        CHECK(choice.source && choice.transcode);
        choice = jellyfin::choose_source(sources, false, 1080);
        CHECK(choice.source && !choice.transcode);
        auto fallback = jellyfin::fallback_sources(sources, false, source.id, false);
        CHECK_EQ(fallback.size(), size_t(1));
        if (!fallback.empty()) {
                CHECK(fallback[0].direct_url.empty());
                CHECK_EQ(fallback[0].transcoding_url, source.transcoding_url);
                CHECK_EQ(fallback[0].play_method, std::string("Transcode"));
        }
        CHECK(jellyfin::fallback_sources(sources, true, source.id, false).empty());
}


TEST(jellyfin_uhd_only_requires_transcode_even_with_gigabit_bitrate) {
    using jellyfin::MediaSource;
    MediaSource raw;
    raw.id = "uhd";
    raw.width = 3840; raw.height = 1000; // very wide cropped 4K
    raw.bitrate = 2000000;
    raw.video_codec = "h264"; raw.audio_codec = "aac"; raw.container = "mp4";
    raw.direct_url = "https://server/uhd.mp4";
    raw.play_method = "DirectPlay";
    std::vector<MediaSource> sources{raw};
#if defined(STREMIO_PS4)
    for (bool hardware : {false, true}) {
        CHECK(!jellyfin::choose_source(sources, hardware).source);
        CHECK(jellyfin::fallback_sources(sources, hardware, "other").empty());
    }
    sources[0].transcoding_url = "https://server/master.m3u8";
    auto choice = jellyfin::choose_source(sources, false);
    CHECK(choice.source && choice.transcode);
    CHECK(!jellyfin::choose_source(sources, true).source);
    CHECK(jellyfin::fallback_sources(sources, false, "uhd", true).empty());
    auto fallback = jellyfin::fallback_sources(sources, false, "other");
    CHECK(fallback.size() == 1 && fallback[0].direct_url.empty());
#else
    // 2.0.10: on desktop a 4K H.264 copy is direct-playable, not transcoded,
    // even when the server also offers a transcode URL for it.
    sources[0].transcoding_url = "https://server/master.m3u8";
    for (bool hardware : {false, true}) {
        auto choice = jellyfin::choose_source(sources, hardware);
        CHECK(choice.source != nullptr);
        CHECK(!choice.transcode);
        if (choice.source) CHECK_EQ(choice.source->id, std::string("uhd"));
        auto rest = jellyfin::fallback_sources(sources, hardware, "other");
        CHECK(rest.size() >= 1);
    }
#endif
}

TEST(jellyfin_720p_does_not_fall_back_to_1080p_without_permission) {
    jellyfin::MediaSource source;
    source.id = "hd"; source.width = 1920; source.height = 1080;
    source.video_codec = "h264"; source.audio_codec = "aac";
    source.direct_url = "https://server/hd.mp4";
    source.bitrate = 8000000;
    std::vector<jellyfin::MediaSource> sources{source};
    CHECK(!jellyfin::choose_source(sources, false, 720).source);
    CHECK(jellyfin::fallback_sources(sources, false, "other", false, 720).empty());
    CHECK(jellyfin::choose_source(sources, false, 1080).source);
}

TEST(jellyfin_parses_width_and_requests_bounded_width) {
    std::vector<jellyfin::MediaSource> sources;
    CHECK(jellyfin::parse_playback(R"({"MediaSources":[{"Id":"s","SupportsDirectPlay":true,"DirectStreamUrl":"/v","MediaStreams":[{"Type":"Video","Codec":"h264","Width":3840,"Height":1000}]}]})", sources));
    CHECK(sources.size() == 1 && sources[0].width == 3840);
#if defined(STREMIO_PS4)
    CHECK(!sources[0].direct_dimensions_safe());
#else
    CHECK(sources[0].direct_dimensions_safe()); // 2.0.10: 4K is safe on desktop
#endif
    fake::reset();
    fake::handler = [](const http::Request &r) {
        const Json body = Json::parse(r.body);
        const Json &condition = body["DeviceProfile"]["CodecProfiles"][0]["Conditions"][1];
        CHECK_EQ(condition["Property"].as_string(), std::string("Width"));
        CHECK_EQ(condition["Value"].as_int(), int64_t(1280));
        return fake::json(R"({"MediaSources":[{"Id":"s","SupportsDirectPlay":true}]})");
    };
    jellyfin::fetch_playback(jellyfin_connection(), "s", [](bool, std::vector<jellyfin::MediaSource>&, const std::string&) {}, 720);
    fake::settle();
}

TEST(plex_refuses_a_long_link_code_instead_of_showing_it) {
        fake::reset();
        fake::handler = [](const http::Request &r) {
                CHECK_EQ(r.url, std::string("https://plex.tv/api/v2/pins?strong=false"));
                // A strong pin's long code (what the owner saw as a long account id).
                return fake::json(R"({"id":7,"code":"anavekcjf8qyzts86aum60g4p","authToken":null})");
        };
        bool called = false, ok = true;
        std::string error;
        plex::create_account_pin("PRISM-PLEX-dev", [&](bool good, const plex::AccountPin &, const std::string &err) {
                called = true;
                ok = good;
                error = err;
        });
        fake::settle();
        CHECK(called);
        CHECK(!ok);
        CHECK(error.find("4-character") != std::string::npos);
}

TEST(jellyfin_ignores_an_episode_that_belongs_to_another_series) {
        std::vector<jellyfin::Item> episodes(3);
        episodes[0].id = "deck-e1"; episodes[0].series_id = "deck"; episodes[0].season = 1; episodes[0].episode = 1;
        episodes[1].id = "zack-e1"; episodes[1].series_id = "zack"; episodes[1].season = 1; episodes[1].episode = 1;
        episodes[2].id = "zack-e2"; episodes[2].series_id = "zack"; episodes[2].season = 1; episodes[2].episode = 2;
        // The foreign episode comes first and carries the same season/episode
        // numbers: without the ownership check it would be played.
        const std::vector<jellyfin::Item> owned = jellyfin::owned_episodes(episodes, "zack");
        CHECK_EQ(owned.size(), size_t(2));
        const jellyfin::Item *chosen = jellyfin::choose_episode(owned, 1, 1);
        CHECK(chosen && chosen->id == "zack-e1");
        // An answer that names only another series hands back nothing, so the
        // player reports it instead of playing the other show's episode.
        const std::vector<jellyfin::Item> foreign = jellyfin::owned_episodes({ episodes[0] }, "zack");
        CHECK(foreign.empty());
        CHECK(jellyfin::choose_episode(foreign, 1, 1) == nullptr);
        // A server that never sends SeriesId keeps its list as it was, and an
        // episode with no SeriesId beside matched ones is not invented into one.
        std::vector<jellyfin::Item> unnamed(1);
        unnamed[0].id = "only"; unnamed[0].season = 1; unnamed[0].episode = 1;
        CHECK_EQ(jellyfin::owned_episodes(unnamed, "zack").size(), size_t(1));
}

TEST(jellyfin_retries_a_get_once_when_the_server_gave_no_answer) {
        fake::reset();
        int calls = 0;
        fake::handler = [&calls](const http::Request &) {
                calls++;
                if (calls == 1) {
                        http::Response down; // transport fault: no HTTP status at all
                        down.error = "Couldn't connect to server";
                        return down;
                }
                return fake::json(R"({"Items":[{"Id":"lib1","Name":"Shows","CollectionType":"tvshows"}]})");
        };
        bool ok = false;
        std::vector<jellyfin::Library> views;
        jellyfin::fetch_views(jellyfin_connection(), [&](bool good, std::vector<jellyfin::Library> &list, const std::string &) {
                ok = good;
                views = list;
        });
        fake::settle();
        CHECK(ok);
        CHECK_EQ(calls, 2);
        CHECK_EQ(views.size(), size_t(1));
        // An HTTP error is the server's answer: it is reported, never repeated.
        fake::reset();
        calls = 0;
        fake::handler = [&calls](const http::Request &) {
                calls++;
                return fake::json("{}", 500);
        };
        std::string error;
        jellyfin::fetch_views(jellyfin_connection(), [&](bool, std::vector<jellyfin::Library> &, const std::string &err) {
                error = err;
        });
        fake::settle();
        CHECK_EQ(calls, 1);
        CHECK(error.find("internal error") != std::string::npos);
}

TEST(jellyfin_does_not_retry_a_post_when_the_server_gave_no_answer) {
        // A GET may be repeated once after a transport fault; a POST that may
        // have reached the server (a favourite, a watched flag, progress) is not.
        fake::reset();
        int calls = 0;
        fake::handler = [&calls](const http::Request &r) {
                calls++;
                CHECK_EQ(r.method, std::string("POST"));
                http::Response down; // transport fault: no HTTP status at all
                down.error = "Couldn't connect to server";
                return down;
        };
        bool done = false, ok = true;
        std::string error;
        jellyfin::set_favorite(jellyfin_connection(), "m1", true, [&](bool answered, const std::string &err) {
                done = true;
                ok = answered;
                error = err;
        });
        fake::settle();
        CHECK(done);
        CHECK(!ok);
        CHECK_EQ(calls, 1);
        CHECK(!error.empty());
}

TEST(jellyfin_request_ignores_a_trailing_slash_on_the_address) {
        fake::reset();
        providers::Connection c = jellyfin_connection();
        c.base_url = "https://jelly.example/";
        fake::handler = [](const http::Request &r) {
                CHECK_EQ(r.url, std::string("https://jelly.example/Users/user1/Views"));
                return fake::json(R"({"Items":[]})");
        };
        bool ok = false;
        jellyfin::fetch_views(c, [&](bool good, std::vector<jellyfin::Library> &, const std::string &) { ok = good; });
        fake::settle();
        CHECK(ok);
        // A saved server address loses its trailing slashes on load.
        providers::Connection saved = jellyfin_connection();
        saved.base_url = "https://jelly.example///";
        providers::Store store;
        store.add(saved);
        CHECK_EQ(store.all()[0].base_url, std::string("https://jelly.example"));
}
