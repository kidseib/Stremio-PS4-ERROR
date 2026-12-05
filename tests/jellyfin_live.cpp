// Live test of the native Jellyfin client over the real HTTP backend (libcurl
// on desktop, the PS4 network stack on console). Run against tools/mock_jellyfin.py:
//
//   python3 tools/mock_jellyfin.py 8096 &
//   build/jellyfin_live http://127.0.0.1:8096
//
// Pass a second mock URL to cover two independent servers (distinct tokens,
// cross-token refusal, and stable ids when both are called the same):
//
//   python3 tools/mock_jellyfin.py 8097 --token other-token --name "Mock Two" &
//   build/jellyfin_live http://127.0.0.1:8096 http://127.0.0.1:8097
//
// It exercises the same code paths the UI uses: sign-in, libraries, paged
// items, episodes, playback negotiation and progress reports — over HTTP, not
// a fake transport.
#include "../src/net/http.h"
#include "../src/platform/platform.h"
#include "../src/providers/connection_store.h"
#include "../src/providers/jellyfin.h"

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

// Runs the request loop until `done` (with a deadline), like the app's frame
// loop does with http::poll().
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
	const std::string base = argc > 1 ? argv[1] : "http://127.0.0.1:8096";
	http::init(2);

	providers::Connection c;
	c.kind = providers::Kind::JELLYFIN;
	c.base_url = base;
	c.device_id = "PRISM-TEST-DEVICE";
	c.label = "Mock Jellyfin";

	// Sign in.
	bool login_done = false;
	jellyfin::Auth auth;
	std::string login_error;
	jellyfin::login(c, "owner", "prism", [&](bool ok, const jellyfin::Auth &a, const std::string &e) {
		login_done = true;
		auth = a;
		login_error = e;
	});
	check(wait_for([&] { return login_done; }), "sign-in answers");
	check(login_done && !auth.token.empty(), "sign-in returns a token");
	check(login_done && auth.user_id == "user-1", "sign-in returns the account id");
	if (!login_error.empty()) std::printf("     error: %s\n", login_error.c_str());

	c.token = auth.token;
	c.user_id = auth.user_id;
	c.username = auth.user_name;

	// Wrong password is a readable failure, not a crash.
	bool bad_done = false;
	std::string bad_error;
	jellyfin::login(c, "owner", "wrong", [&](bool ok, const jellyfin::Auth &, const std::string &e) {
		bad_done = true;
		check(!ok, "wrong password is rejected");
		bad_error = e;
	});
	check(wait_for([&] { return bad_done; }), "rejected sign-in answers");
	check(bad_error.find("sign-in") != std::string::npos || bad_error.find("rejected") != std::string::npos,
			"rejection says what to check");

	// Libraries.
	bool views_done = false;
	std::vector<jellyfin::Library> views;
	jellyfin::fetch_views(c, [&](bool ok, std::vector<jellyfin::Library> &list, const std::string &) {
		views_done = true;
		if (ok) views = list;
	});
	check(wait_for([&] { return views_done; }), "library list answers");
	check(views.size() == 5, "five libraries, including the mixed one");
	bool mixed_browsable = false;
	for (const jellyfin::Library &library : views) {
		if (library.name == "Movies & Shows") mixed_browsable = library.browsable() && library.is_mixed();
	}
	check(mixed_browsable, "a mixed CollectionType library stays browsable");

	// Movies.
	bool items_done = false;
	std::vector<jellyfin::Item> items;
	jellyfin::fetch_items(c, "lib-movies", 0, 60, [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		items_done = true;
		if (ok) items = list;
	});
	check(wait_for([&] { return items_done; }), "movie page answers");
	check(items.size() > 30, "the Movies library pages far beyond the old thirty-title ceiling");
	check(!items.empty() && !items.front().backdrop_tag.empty(), "browse includes a wide artwork tag");
	bool has_progress = false, movie_has_series = false;
	for (const jellyfin::Item &i : items) {
		has_progress = has_progress || i.progress() > 0;
		movie_has_series = movie_has_series || i.is_series();
	}
	check(has_progress, "resume position is mapped");
	check(!movie_has_series, "a typed library does not leak other item types");

	// The mixed library keeps both films and series, which is the report this
	// release fixes: it used to be fetched and then dropped.
	bool mixed_done = false;
	std::vector<jellyfin::Item> mixed;
	jellyfin::fetch_items(c, "lib-mixed", 0, 60, [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		mixed_done = true;
		if (ok) mixed = list;
	});
	check(wait_for([&] { return mixed_done; }), "mixed library page answers");
	bool mixed_has_series = false;
	for (const jellyfin::Item &i : mixed) mixed_has_series = mixed_has_series || i.is_series();
	check(mixed.size() > 30 && mixed_has_series, "the mixed library lists more than thirty films and series");

	// One title's details: what the details screen shows.
	bool detail_done = false;
	jellyfin::Item detail;
	jellyfin::fetch_item(c, "m1", [&](bool ok, jellyfin::Item &item, const std::string &) {
		detail_done = true;
		if (ok) detail = item;
	});
	check(wait_for([&] { return detail_done; }), "item details answer");
	check(!detail.overview.empty(), "synopsis is mapped");
	check(!detail.backdrop_tag.empty(), "wide artwork tag is mapped");

	// Server-side search (1.8.1 universal search). The server does the
	// matching; the client never pages a whole library to look for a title.
	bool search_done = false;
	std::vector<jellyfin::Item> found;
	jellyfin::search(c, "bear", 20, [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		search_done = true;
		if (ok) found = list;
	});
	check(wait_for([&] { return search_done; }), "search answers");
	check(!found.empty(), "search finds a title by name");
	bool found_series = false;
	for (const jellyfin::Item &i : found) found_series = found_series || i.is_series();
	check(found_series, "search returns the series, not unrelated items");
	check(jellyfin::search_path(c.user_id, "bear", 20).find("SearchTerm=bear") != std::string::npos,
			"search is a server query, not a library walk");

	// Id lookup (unified matching and Watch Later recovery).
	bool lookup_done = false;
	std::vector<jellyfin::Item> matched;
	jellyfin::find_by_imdb(c, "tt15239678", [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		lookup_done = true;
		if (ok) matched = list;
	});
	check(wait_for([&] { return lookup_done; }), "IMDb lookup answers");
	check(matched.size() == 1 && matched[0].id == "m1", "IMDb lookup finds exactly the right film");
	bool id_mapped = !matched.empty() && matched[0].imdb_id == "tt15239678";
	check(id_mapped, "the lookup reply carries the provider ids Prism matches on");
	bool missing_done = false;
	int missing_count = -1;
	jellyfin::find_by_imdb(c, "tt0000000", [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		missing_done = true;
		if (ok) missing_count = (int)list.size();
	});
	check(wait_for([&] { return missing_done; }), "an unknown IMDb id answers");
	check(missing_count == 0, "an unknown IMDb id matches nothing instead of guessing");

	// Episodes.
	bool episodes_done = false;
	std::vector<jellyfin::Item> episodes;
	jellyfin::fetch_episodes(c, "m2", [&](bool ok, std::vector<jellyfin::Item> &list, const std::string &) {
		episodes_done = true;
		if (ok) episodes = list;
	});
	check(wait_for([&] { return episodes_done; }), "episode list answers");
	check(episodes.size() == 2, "two episodes");
	check(episodes.size() == 2 && episodes[1].episode_label().find("S1") == 0, "episode labels include the season");

	// Playback negotiation.
	bool playback_done = false;
	std::vector<jellyfin::MediaSource> sources;
	jellyfin::fetch_playback(c, "m1", [&](bool ok, std::vector<jellyfin::MediaSource> &list, const std::string &) {
		playback_done = true;
		if (ok) sources = list;
	});
	check(wait_for([&] { return playback_done; }), "playback info answers");
	check(!sources.empty() && sources[0].has_direct_url(), "a direct source is offered");
	check(!sources.empty() && sources[0].direct_url.find(base + "/Videos/m1/stream") == 0,
			"the direct URL is absolute and points at the item");

	// The negotiated URL really serves media bytes to this client, with the
	// token in the header, and refuses the same URL without it.
	if (!sources.empty() && sources[0].has_direct_url()) {
		http::Request video;
		video.url = sources[0].direct_url;
		video.headers = jellyfin::auth_headers(c);
		video.max_body = 2 * 1024 * 1024;
		bool video_done = false;
		http::Response video_res;
		http::send(video, [&](http::Response &res) {
			video_done = true;
			video_res = res;
		});
		check(wait_for([&] { return video_done; }), "the stream route answers");
		check(video_res.ok(), "the stream route accepts the session");
		check(video_res.body.size() > 1000, "the stream route returns media bytes");
		check(video_res.body.size() > 8 && video_res.body.compare(4, 4, "ftyp") == 0,
				"the bytes are an MP4 container");

		http::Request denied;
		denied.url = sources[0].direct_url;
		denied.max_body = 4096;
		bool denied_done = false;
		http::Response denied_res;
		http::send(denied, [&](http::Response &res) {
			denied_done = true;
			denied_res = res;
		});
		check(wait_for([&] { return denied_done; }), "a stream request without the token answers");
		check(denied_res.status == 401, "the stream route refuses a request without the token");

		// Jellyfin 12.x no longer reads this legacy header by default; a client
		// that sends only it gets 401 even with a valid token.
		http::Request legacy;
		legacy.url = sources[0].direct_url;
		legacy.headers = { "X-Emby-Token: " + c.token };
		legacy.max_body = 4096;
		bool legacy_done = false;
		http::Response legacy_res;
		http::send(legacy, [&](http::Response &res) {
			legacy_done = true;
			legacy_res = res;
		});
		check(wait_for([&] { return legacy_done; }), "the legacy-header request answers");
		check(legacy_res.status == 401, "the legacy X-Emby-Token header is not accepted");
	}

	// Test connection is what the owner presses in Connected services; it must
	// tell an accepted session from a refused one without opening a library.
	bool tested_done = false;
	jellyfin::test_connection(c, [&](bool ok, const std::string &detail) {
		tested_done = true;
		check(ok, "test connection accepts the saved session");
		check(detail.find("owner") != std::string::npos, "test connection names the account");
	});
	check(wait_for([&] { return tested_done; }), "test connection answers");

	providers::Connection stale = c;
	stale.token = "stale-token";
	bool stale_done = false;
	jellyfin::test_connection(stale, [&](bool ok, const std::string &detail) {
		stale_done = true;
		check(!ok, "test connection refuses a stale token");
		check(jellyfin::session_rejected(detail), "a stale token reads as a refused session");
	});
	check(wait_for([&] { return stale_done; }), "refused test connection answers");

	// Progress reports are accepted (204/200), and a missing token is refused.
	jellyfin::report_progress(c, "m1", sources.empty() ? "" : sources[0].id, 1000, false, "start");
	jellyfin::report_progress(c, "m1", sources.empty() ? "" : sources[0].id, 2000, false, "progress");
	jellyfin::report_progress(c, "m1", sources.empty() ? "" : sources[0].id, 3000, true, "stop");
	wait_for([] { return false; }, 1); // let them drain; failures only log

	providers::Connection no_token = c;
	no_token.token.clear();
	bool unauth_done = false;
	jellyfin::fetch_views(no_token, [&](bool ok, std::vector<jellyfin::Library> &, const std::string &) {
		unauth_done = true;
		check(!ok, "a request without a token is refused");
	});
	check(wait_for([&] { return unauth_done; }), "refused request answers");

	// --- two independent servers -------------------------------------------------
	const std::string base2 = argc > 2 ? argv[2] : "";
	if (!base2.empty()) {
		providers::Connection c2 = c;
		c2.id.clear();
		c2.base_url = base2;
		c2.token.clear();
		c2.user_id.clear();

		bool second_done = false;
		jellyfin::Auth second;
		jellyfin::login(c2, "owner", "prism", [&](bool ok, const jellyfin::Auth &a, const std::string &) {
			second_done = true;
			if (ok) second = a;
		});
		check(wait_for([&] { return second_done; }), "second server answers");
		check(!second.token.empty() && second.token != auth.token,
				"each server issues its own token");
		check(!second.server_name.empty() && second.server_name != auth.server_name,
				"each server identifies itself");

		c2.token = second.token;
		c2.user_id = second.user_id;
		bool views2_done = false;
		std::vector<jellyfin::Library> views2;
		jellyfin::fetch_views(c2, [&](bool ok, std::vector<jellyfin::Library> &list, const std::string &) {
			views2_done = true;
			if (ok) views2 = list;
		});
		check(wait_for([&] { return views2_done; }), "second library list answers");
		check(views2.size() == 5, "second server lists its own libraries");

		// A cross-origin redirect must not forward the token header, while an
		// ordinary header may follow it. The echo route reports what arrived.
		http::Request redirect;
		redirect.url = base + "/redirect?to=" + base2 + "/echo";
		redirect.headers = jellyfin::auth_headers(c);
		redirect.headers.push_back("X-Prism-Test: yes");
		redirect.max_body = 4096;
		http::Response redirect_res = http::perform(redirect);
		check(redirect_res.ok(), "a cross-origin redirect is followed");
		check(redirect_res.body.find("\"authorization\": \"\"") != std::string::npos,
				"the token header is dropped across origins");
		check(redirect_res.body.find("\"test\": \"yes\"") != std::string::npos,
				"ordinary headers still follow the redirect");

		providers::Connection crossed = c2;
		crossed.token = c.token; // the first server's token, used against the second
		bool cross_done = false, cross_ok = true;
		jellyfin::fetch_views(crossed, [&](bool ok, std::vector<jellyfin::Library> &, const std::string &) {
			cross_done = true;
			cross_ok = ok;
		});
		check(wait_for([&] { return cross_done; }), "cross-server request answers");
		check(!cross_ok, "a token from one server is refused by another");

		// Two servers with the same display name are still two connections.
		providers::Store two;
		c.id.clear();
		c2.id.clear();
		c.label = "Mock Jellyfin";
		c2.label = "Mock Jellyfin";
		const providers::Connection stored_a = two.add(c);
		const providers::Connection stored_b = two.add(c2);
		check(stored_a.id != stored_b.id, "same-named servers get distinct ids");
		check(two.find(stored_a.id) && two.find(stored_a.id)->base_url == base,
				"the first id still finds the first server");
		check(two.find(stored_b.id) && two.find(stored_b.id)->base_url == base2,
				"the second id still finds the second server");
		check(two.rail_shortcuts().size() == 2, "both servers have a rail shortcut");
		check(two.remove(stored_a.id) && two.find(stored_b.id) != nullptr,
				"removing one server leaves the other intact");
	}

	std::printf("\n%s (%d failures)\n", failures == 0 ? "PASS" : "FAILED", failures);
	std::fflush(stdout);
	// The HTTP workers are still parked in curl: an app loops forever, a test
	// must exit, so leave without waiting for them.
	_exit(failures == 0 ? 0 : 1);
}
