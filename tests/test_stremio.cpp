// The Stremio facade end to end against a fake API and fake add-ons: session,
// library and add-on sync, the board, new-episode notifications, Continue
// watching, search, and the player's watch-progress rules (stremio-core's
// player.rs: watched at 70%, past the credits at 90%, saved every 90 s).
#include "../src/core/stremio.h"
#include "../src/core/access_policy.h"
#include "../src/core/profile_board.h"
#include "fakes.h"
#include "test.h"

#include <algorithm>
#include <memory>

namespace {

const char *API = "https://api.strem.io/api/";

// "2026-10-14T00:00:00Z": "now" for these tests.
const int64_t NOW = 1791936000;

const char *LIBRARY = R"([
 {"_id":"tt1375666","name":"Inception","type":"movie","removed":false,"temp":false,"_mtime":"2026-10-03T00:00:00.000Z",
  "state":{"video_id":"tt1375666","timeOffset":1800000,"duration":8880000,"lastWatched":"2026-10-03T00:00:00.000Z"}},
 {"_id":"tt0903747","name":"Breaking Bad","type":"series","removed":false,"temp":false,"_mtime":"2026-10-01T00:00:00.000Z",
  "state":{"video_id":"tt0903747:2:5","timeOffset":0,"duration":0,"lastWatched":"2026-10-01T00:00:00.000Z"}},
 {"_id":"tt0000001","name":"Removed","type":"movie","removed":true,"temp":false,"_mtime":"2026-10-02T00:00:00.000Z",
  "state":{"video_id":"tt0000001","timeOffset":5000,"duration":10000}}
])";

const char *ADDONS = R"({"addons":[
 {"transportUrl":"https://meta.example/manifest.json","manifest":{"id":"meta","name":"Meta","types":["movie","series"],
  "idPrefixes":["tt"],"resources":["catalog","meta"],"catalogs":[
   {"type":"movie","id":"top","name":"Popular","extra":[{"name":"search"}]},
   {"type":"series","id":"top","name":"Popular","extra":[{"name":"search"}]},
   {"type":"series","id":"last-videos","extra":[{"name":"lastVideosIds","isRequired":true,"optionsLimit":100}]}]}},
 {"transportUrl":"https://streams.example/manifest.json","manifest":{"id":"streams","name":"Streams",
  "types":["movie","series"],"resources":["stream"],"catalogs":[]}}
]})";

const char *LAST_VIDEOS = R"({"metasDetailed":[{"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
 {"id":"tt0903747:2:5","season":2,"episode":5,"released":"2009-04-12T00:00:00Z"},
 {"id":"tt0903747:5:1","season":5,"episode":1,"released":"2026-10-05T00:00:00Z"},
 {"id":"tt0903747:5:2","season":5,"episode":2,"released":"2026-10-08T00:00:00Z"},
 {"id":"tt0903747:5:3","season":5,"episode":3,"released":"2027-01-01T00:00:00Z"}]}]})";

bool ends_with(const std::string &s, const std::string &tail) {
	return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// A metas response with one item per name.
std::string metas(const std::vector<std::string> &ids) {
	std::string out = "{\"metas\":[";
	for (size_t i = 0; i < ids.size(); i++) {
		out += (i ? "," : "") + std::string("{\"id\":\"") + ids[i] + "\",\"type\":\"movie\",\"name\":\"" + ids[i] + "\"}";
	}
	return out + "]}";
}

http::Response answer(const http::Request &r) {
	if (r.url == std::string(API) + "getUser") return fake::api_result(R"({"_id":"me","email":"me@example.com"})");
	if (r.url == std::string(API) + "datastoreGet") return fake::api_result(LIBRARY);
	if (r.url == std::string(API) + "addonCollectionGet") return fake::api_result(ADDONS);
	if (r.url == std::string(API) + "datastorePut") return fake::api_result(R"({"success":true})");
	if (ends_with(r.url, "/catalog/movie/top.json")) return fake::json(metas({ "m1", "m2", "m3" }));
	if (ends_with(r.url, "/catalog/series/top.json")) return fake::json(metas({ "s1" }));
	if (r.url.find("/catalog/series/last-videos/lastVideosIds=") != std::string::npos) return fake::json(LAST_VIDEOS);
	const size_t search = r.url.find("/search=");
	if (search != std::string::npos) {
		const std::string q = r.url.substr(search + 8, r.url.size() - search - 8 - 5); // minus ".json"
		return fake::json(metas({ "result-" + q }));
	}
	return fake::json("not found", 404);
}

// A signed-in Stremio with the library and add-ons synced.
void signed_in(Stremio &s) {
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = answer;
	s.init();
	s.refresh();
	fake::settle();
}

int count_puts() {
	return (int)std::count_if(fake::requests.begin(), fake::requests.end(),
			[](const http::Request &r) { return ends_with(r.url, "/datastorePut"); });
}

Json last_put_item() {
	for (auto it = fake::requests.rbegin(); it != fake::requests.rend(); ++it) {
		if (ends_with(it->url, "/datastorePut")) return Json::parse(it->body)["changes"][0];
	}
	return Json();
}

} // namespace

TEST(stremio_session_sync_and_board) {
	Stremio s;
	signed_in(s);
	CHECK(s.logged_in());
	CHECK_EQ(s.user_email(), "me@example.com");
	CHECK(s.library_loaded());
	CHECK_EQ(s.library_error(), "");
	CHECK_EQ(s.addons_error(), "");
	// Board: catalogs that need no extra (not last-videos), in add-on order.
	CHECK_EQ(s.board().size(), (size_t)2);
	CHECK_EQ(s.board()[0].title, "Popular - Movie");
	CHECK_EQ(s.board()[0].items.size(), (size_t)3);
	CHECK(!s.board()[0].loading);
	CHECK_EQ(s.board()[1].title, "Popular - Series");
	// The API calls carry the auth key.
	CHECK(fake::requests[0].body.find("\"authKey\":\"key\"") != std::string::npos);
}

namespace {

void board_session(const std::string &key = "key") {
	fake::files["/fake/session.json"] = Json(Json::Object{ { "authKey", key } }).dump();
}

std::string board_user(const Json &board, const std::string &id = "me") {
	return Json(Json::Object{
		{ "_id", id }, { "email", id + "@example.com" },
		{ "features", Json::Object{ { "catalog_weights", true } } },
		{ "premiumPrefs", Json::Object{ { "catalogWeights", Json::Object{
			{ "board", board }, { "search", Json::array() }, { "streams", Json::array() }
		} } } }
	}).dump();
}

std::string numbered_addons(int count) {
	Json collection = Json::parse(ADDONS);
	Json descriptor = collection["addons"][0];
	Json manifest = descriptor["manifest"];
	Json catalogs = Json::array();
	for (int i = 1; i <= count; i++) {
		catalogs.push(Json::Object{
			{ "id", std::to_string(i) }, { "type", "movie" }, { "name", "Duplicate" }
		});
	}
	manifest.set("catalogs", catalogs);
	descriptor.set("manifest", manifest);
	return Json(Json::Object{ { "addons", Json::Array{ descriptor } } }).dump();
}

size_t board_requests() {
	return std::count_if(fake::requests.begin(), fake::requests.end(), [](const auto &request) {
		return request.url.find("/catalog/movie/") != std::string::npos;
	});
}

} // namespace

TEST(stremio_board_scales_and_skips_hidden_requests) {
	for (int count : {16, 32, 64, 108}) {
		for (bool mixed : {false, true}) {
			fake::reset();
			board_session();
			Json weights = Json::array();
			std::vector<std::string> expected;
			for (int id = count; id >= 1; id--) {
				const bool hidden = mixed && id % 3 == 0;
				const int weight = hidden ? -id : id;
				weights.push(id % 2 == 0 ? Json(Json::Array{ weight, "Custom" }) : Json(weight));
				if (!hidden) expected.push_back("https://meta.example/catalog/movie/" + std::to_string(id) + ".json");
			}
			const std::string addons = numbered_addons(count);
			const std::string user = board_user(weights);
			fake::handler = [&](const http::Request &request) {
				if (ends_with(request.url, "/getUser")) return fake::api_result(user);
				if (ends_with(request.url, "/addonCollectionGet")) return fake::api_result(addons);
				if (request.url.find("/catalog/movie/") != std::string::npos) {
					return fake::json(metas({ "item" }));
				}
				return answer(request);
			};
			Stremio s;
			s.init();
			s.refresh();
			s.refresh();
			CHECK_EQ(fake::requests.size(), size_t(3));
			CHECK_EQ(board_requests(), size_t(0));
			http::poll();
			CHECK_EQ(s.board().size(), expected.size());
			CHECK_EQ(board_requests(), size_t(3));
			http::poll();
			CHECK_EQ(board_requests(), size_t(6));
			CHECK(!s.board().at(0).loading);
			CHECK(s.board().at(3).loading);
			fake::settle();
			CHECK_EQ(board_requests(), expected.size());
			for (size_t i = 0; i < s.board().size() && i < expected.size(); i++) {
				const auto &row = s.board()[i];
				CHECK_EQ(row.url, expected[i]);
				const char last_digit = expected[i][expected[i].size() - 6];
				CHECK_EQ(row.title, (last_digit - '0') % 2 == 0 ? "Custom" : "Duplicate - Movie");
				CHECK_EQ(row.items.size(), size_t(1));
			}
			for (const auto &request : fake::requests) {
				if (request.url.find("/catalog/movie/") != std::string::npos) {
					CHECK(std::find(expected.begin(), expected.end(), request.url) != expected.end());
				}
			}
		}
	}
}

TEST(stremio_board_restart_failures_and_account_isolation) {
	fake::reset();
	board_session();
	bool user_available = true;
	bool first_row_available = false;
	bool changed_inventory = false;
	fake::handler = [&](const http::Request &request) {
		if (ends_with(request.url, "/getUser")) {
			if (!user_available) return fake::json("unavailable", 503);
			const bool other = Json::parse(request.body)["authKey"].as_string() == "other-key";
			return fake::api_result(other ? board_user(Json::Array{ 1, -2 }, "other")
										  : board_user(Json::Array{ -1, Json::Array{ 2, "Series picks" } }));
		}
		if (ends_with(request.url, "/addonCollectionGet") && changed_inventory) {
			return fake::api_result(numbered_addons(3));
		}
		if (ends_with(request.url, "/catalog/series/top.json") && !first_row_available) {
			return fake::json(R"({"metas":[]})", 503);
		}
		return answer(request);
	};
	{
		Stremio s;
		s.init();
		s.refresh();
		fake::settle();
		CHECK_EQ(s.board().size(), size_t(1));
		CHECK_EQ(s.board().at(0).title, "Series picks");
		CHECK_EQ(s.board().at(0).error, "HTTP 503");
	}

	user_available = false;
	first_row_available = true;
	Stremio restarted;
	restarted.init();
	restarted.refresh();
	fake::settle();
	CHECK(!restarted.board_error().empty());
	CHECK_EQ(restarted.board().size(), size_t(1));
	CHECK_EQ(restarted.board().at(0).title, "Series picks");
	CHECK_EQ(restarted.board().at(0).items.size(), size_t(1));
	CHECK_EQ(board_requests(), size_t(0));
	CHECK(restarted.library_loaded());
	changed_inventory = true;
	restarted.refresh();
	fake::settle();
	CHECK(restarted.board().empty());
	CHECK_EQ(board_requests(), size_t(0));
	restarted.logout();
	CHECK(!fake::files.count("/fake/session.json"));
	fake::settle();

	board_session("other-key");
	user_available = first_row_available = true;
	changed_inventory = false;
	Stremio other;
	other.init();
	other.refresh();
	fake::settle();
	CHECK_EQ(other.user_email(), "other@example.com");
	CHECK_EQ(other.board().size(), size_t(1));
	CHECK_EQ(other.board().at(0).title, "Popular - Movie");
	CHECK_EQ(board_requests(), size_t(1));
}

TEST(stremio_board_live_reset_discards_old_hidden_rows) {
	fake::reset();
	board_session();
	bool reset = false;
	fake::handler = [&](const http::Request &request) {
		if (ends_with(request.url, "/getUser"))
			return fake::api_result(board_user(reset ? Json::array() : Json(Json::Array{ -1, 2 })));
		return answer(request);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), size_t(1));
	reset = true;
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), size_t(2));
	CHECK(!fake::files.count("/fake/board-cache.json"));
}

TEST(stremio_board_maps_legacy_required_extra_weights) {
	fake::reset();
	board_session();
	fake::handler = [](const http::Request &request) {
		if (ends_with(request.url, "/getUser")) {
			return fake::api_result(board_user(Json::Array{ Json::Array{ 3, "Series picks" }, -1, 2 }));
		}
		if (ends_with(request.url, "/addonCollectionGet")) {
			Json collection = Json::parse(ADDONS);
			Json descriptor = collection["addons"][0];
			Json manifest = descriptor["manifest"];
			const Json original = manifest["catalogs"];
			const Json requires_genre = Json::parse(R"({"type":"movie","id":"genre","extra":[{"name":"genre","isRequired":true,"options":["Drama"]}]})");
			manifest.set("catalogs", Json::Array{ original[0], requires_genre, original[1], original[2] });
			descriptor.set("manifest", manifest);
			return fake::api_result(Json(Json::Object{ { "addons", Json::Array{ descriptor } } }).dump());
		}
		return answer(request);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), size_t(1));
	CHECK_EQ(s.board().at(0).title, "Series picks");
	CHECK_EQ(board_requests(), size_t(0));
}

TEST(stremio_board_drops_queued_work_at_logout) {
	fake::reset();
	board_session();
	const std::string addons = numbered_addons(16);
	fake::handler = [&](const http::Request &request) {
		if (ends_with(request.url, "/addonCollectionGet")) return fake::api_result(addons);
		if (request.url.find("/catalog/movie/") != std::string::npos) return fake::json(metas({ "item" }));
		return answer(request);
	};
	Stremio s;
	s.init();
	s.refresh();
	http::poll();
	CHECK_EQ(s.board().size(), size_t(16));
	CHECK_EQ(board_requests(), size_t(3));
	s.suspend_catalogs(true);
	s.suspend_catalogs(true); // successor constructed before predecessor is destroyed
	fake::settle();
	CHECK_EQ(board_requests(), size_t(3));
	s.suspend_catalogs(false);
	CHECK_EQ(board_requests(), size_t(3));
	s.suspend_catalogs(false);
	CHECK_EQ(board_requests(), size_t(6));
	s.logout();
	fake::settle();
	CHECK(s.board().empty());
	CHECK(s.library("", Stremio::LibrarySort::LAST_WATCHED).empty());
	CHECK_EQ(board_requests(), size_t(6));
}

TEST(stremio_notifications_and_continue_watching) {
	Stremio s;
	signed_in(s);
	// Only series are pulled, and only for lastVideosIds catalogs.
	bool pulled = false;
	for (const http::Request &r : fake::requests) {
		if (r.url.find("lastVideosIds=") == std::string::npos) continue;
		pulled = true;
		CHECK(r.url.find("tt0903747") != std::string::npos);
		CHECK(r.url.find("tt1375666") == std::string::npos);
	}
	CHECK(pulled);
	// Released after it was last watched and not in the future: 5x01, 5x02.
	CHECK_EQ(s.notification_count("tt0903747"), 2);
	CHECK_EQ(s.notification_count("tt1375666"), 0);

	// In progress + new episodes, newest first (new episode 2026-10-08 beats
	// the movie watched 2026-10-03); removed items are left out.
	const std::vector<const LibraryItem *> cw = s.continue_watching();
	CHECK_EQ(cw.size(), (size_t)2);
	if (cw.size() == 2) {
		CHECK_EQ(cw[0]->id, "tt0903747");
		CHECK_EQ(cw[1]->id, "tt1375666");
	}
}

TEST(stremio_revoked_session_signs_out) {
	Stremio s;
	fake::reset();
	fake::files["/fake/session.json"] = R"({"authKey":"old","user":{"email":"me@example.com"}})";
	fake::handler = [](const http::Request &r) {
		// The API's real answer for a revoked key.
		if (ends_with(r.url, "/datastoreGet")) return fake::json(R"({"error":{"code":1,"message":"Session does not exist"}})");
		return answer(r);
	};
	s.init();
	CHECK(s.logged_in());
	s.refresh();
	fake::settle();
	CHECK(!s.logged_in());
	CHECK(!fake::files.count("/fake/session.json"));
}

TEST(stremio_player_resume_watched_and_credits) {
	Stremio s;
	signed_in(s);
	const int64_t D = 8880000;
	CHECK_EQ(s.player_start("tt1375666", "tt1375666", nullptr), (int64_t)1800000); // resume

	// Progress is saved at most every 90 s.
	const int puts = count_puts();
	s.player_time_changed(1801000, D);
	CHECK_EQ(count_puts(), puts);
	fake::now += 91;
	s.player_time_changed(1802000, D);
	CHECK_EQ(count_puts(), puts + 1);
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)1802000);

	// Watching past 70% of the duration marks it watched (once).
	for (int64_t t = 1802000; t <= 8100000; t += 60000) s.player_time_changed(t, D);
	s.player_time_changed(8150000, D);
	// Stopping past 90% (the credits) resets the position.
	s.player_stop();
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->times_watched, 1);
		CHECK_EQ(item->flagged_watched, 1);
		CHECK_EQ(item->time_offset, (int64_t)0);
		CHECK(!item->is_in_continue_watching());
	}
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)0); // always pushed on stop
}

TEST(stremio_player_seek_isnt_watching) {
	Stremio s;
	signed_in(s);
	const int64_t D = 8880000;
	s.player_start("tt1375666", "tt1375666", nullptr);
	s.player_seeked(7000000, D); // jumping ahead...
	s.player_time_changed(7001000, D);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->time_watched, (int64_t)1000); // ...doesn't count as watched time
		CHECK_EQ(item->times_watched, 0);
		CHECK_EQ(item->time_offset, (int64_t)7001000);
	}
}

TEST(stremio_player_credits_advance_to_next_episode) {
	Stremio s;
	signed_in(s);
	const MetaItem meta = MetaItem::from_json(Json::parse(R"({"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
		{"id":"tt0903747:2:5","season":2,"episode":5,"released":"2009-04-12T00:00:00Z"},
		{"id":"tt0903747:2:6","season":2,"episode":6,"released":"2009-04-19T00:00:00Z"}]})"));
	CHECK_EQ(s.player_start("tt0903747", "tt0903747:2:5", &meta), (int64_t)0);
	s.player_time_changed(2600000, 2700000);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt0903747");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->video_id, "tt0903747:2:6");
		CHECK_EQ(item->time_offset, (int64_t)1); // shows in Continue watching on the next episode
		CHECK_EQ(item->time_watched, (int64_t)0);
	}
}

TEST(stremio_player_new_title_is_temporary) {
	Stremio s;
	signed_in(s);
	const MetaItem meta = MetaItem::from_json(Json::parse(R"({"id":"tt7777777","type":"movie","name":"New"})"));
	CHECK_EQ(s.player_start("tt7777777", "tt7777777", &meta), (int64_t)0);
	s.player_time_changed(60000, 6000000);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt7777777");
	CHECK(item != nullptr);
	if (item) {
		CHECK(item->temp);
		CHECK(item->is_in_continue_watching()); // temporary items still show there
	}
	CHECK_EQ(last_put_item()["_id"].as_string(""), "tt7777777");
}

TEST(stremio_search_drops_stale_answers) {
	Stremio s;
	signed_in(s);
	s.search("du"); // typing...
	s.search("dune");
	fake::settle(); // both answers arrive now; only the latest search's count
	CHECK_EQ(s.search_query(), "dune");
	CHECK_EQ(s.search_results().size(), (size_t)2); // the two searchable catalogs
	for (const BoardRow &row : s.search_results()) {
		CHECK(!row.loading);
		CHECK_EQ(row.items.size(), (size_t)1);
		if (!row.items.empty()) CHECK_EQ(row.items[0].id, "result-dune");
	}
	s.search("");
	CHECK(s.search_results().empty());
}

namespace {
std::vector<std::string> ids(const std::vector<const LibraryItem *> &items) {
	std::vector<std::string> out;
	for (const LibraryItem *item : items) out.push_back(item->id);
	return out;
}
} // namespace

TEST(stremio_library_filters_and_sorts) {
	Stremio s;
	signed_in(s);
	using Sort = Stremio::LibrarySort;
	// Removed items aren't in the library page.
	CHECK(ids(s.library("", Sort::LAST_WATCHED)) == std::vector<std::string>({ "tt1375666", "tt0903747" }));
	CHECK(ids(s.library("", Sort::NAME)) == std::vector<std::string>({ "tt0903747", "tt1375666" }));
	CHECK(ids(s.library("series", Sort::LAST_WATCHED)) == std::vector<std::string>({ "tt0903747" }));
	CHECK(s.library("channel", Sort::NAME).empty());
	CHECK(s.library_types() == std::vector<std::string>({ "movie", "series" }));
	CHECK(s.in_library("tt1375666"));
	CHECK(!s.in_library("tt0000001"));
	CHECK(!s.in_library("tt9999999"));
}

TEST(stremio_add_and_remove_from_library) {
	Stremio s;
	signed_in(s);
	const int puts = count_puts();
	const MetaItem meta = MetaItem::from_json(Json::parse(
			R"({"id":"tt7777777","type":"movie","name":"New","poster":"https://img.example/new.jpg"})"));
	s.add_to_library(meta);
	CHECK(s.in_library("tt7777777"));
	CHECK_EQ(count_puts(), puts + 1);
	Json put = last_put_item();
	CHECK_EQ(put["_id"].as_string(), "tt7777777");
	CHECK(!put["removed"].as_bool(true));
	CHECK(!put["temp"].as_bool(true));
	CHECK_EQ(put["poster"].as_string(), "https://img.example/new.jpg");
	// Just added counts as watched now: first in "Recent".
	CHECK_EQ(s.library("", Stremio::LibrarySort::LAST_WATCHED)[0]->id, "tt7777777");

	// Removing hides it from the library and Continue watching but keeps the
	// watch state, which re-adding brings back.
	s.remove_from_library("tt1375666");
	CHECK(!s.in_library("tt1375666"));
	CHECK(last_put_item()["removed"].as_bool(false));
	for (const LibraryItem *item : s.continue_watching()) CHECK(item->id != "tt1375666");
	s.add_to_library(MetaItem::from_json(Json::parse(R"({"id":"tt1375666","type":"movie","name":"Inception"})")));
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item && !item->removed && item->time_offset == 1800000);
	// Removing something that isn't in the library sends nothing.
	const int before = count_puts();
	s.remove_from_library("tt0000001");
	CHECK_EQ(count_puts(), before);
}

TEST(stremio_board_mixed_manifest_order_and_absent_capability_flag) {
	fake::reset();
	board_session();
	fake::handler = [](const http::Request &r) {
		if (ends_with(r.url, "/getUser")) {
			return fake::api_result(R"({"_id":"me","premiumPrefs":{"catalogWeights":{"board":[[3,"Weekend"],-2,1]}}})");
		}
		if (ends_with(r.url, "/addonCollectionGet")) {
			return fake::api_result(R"({"addons":[
				{"transportUrl":"https://meta.example/manifest.json","manifest":{"name":"First","resources":["catalog"],"catalogs":[
					{"id":"top","type":"movie","name":"Popular"},
					{"id":"needs-genre","type":"movie","extraRequired":["genre"]},
					{"id":"hidden","type":"movie","name":"Popular"}]}},
				{"transportUrl":"https://other.example/manifest.json?key=PRIVATE","manifest":{"name":"Second","resources":[{"name":"meta"}],"catalogs":[
					{"id":"calendar","type":"series","extra":[{"name":"calendarVideosIds"}]},
					{"id":"top","type":"series","name":"Popular"}]}}]})");
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), size_t(2));
	CHECK_EQ(s.board().at(0).title, "Weekend");
	CHECK_EQ(s.board().at(1).title, "Popular - Movie");
	CHECK_EQ(s.board_status().source, "Live account");
	CHECK_EQ(s.board_status().weights_origin, "server");
	CHECK_EQ(s.board_status().server_weights, "array");
	CHECK_EQ(s.board_status().catalogs.size(), size_t(5));
	CHECK(s.board_status().catalogs.at(2).hidden);
	CHECK_EQ(s.board_status().catalogs.at(2).weight, -2);
	CHECK_EQ(s.board_status().catalogs.at(4).order, size_t(1));
	CHECK_EQ(board_requests(), size_t(1));
	CHECK(s.export_diagnostics());
	const auto &report = fake::files.at("/fake/diagnostics.txt");
	CHECK(report.compare(0, 6, "Prism ") == 0);
	CHECK(report.find("PRIVATE") == std::string::npos);
	CHECK(report.find("meta.example") == std::string::npos);
	CHECK(report.find("Weekend") == std::string::npos);
	CHECK(report.find("Board weights: server | Server weights: array") != std::string::npos);
	CHECK(s.clear_catalog_cache());
	CHECK(!fake::files.count("/fake/board-cache.json"));
	CHECK(fake::files.count("/fake/session.json"));
	CHECK(s.logged_in());
}

TEST(stremio_board_rejects_invalid_weights_and_detects_stale_reorder) {
	fake::reset();
	board_session();
	bool reordered = false;
	bool invalid = true;
	fake::handler = [&](const http::Request &r) {
		if (ends_with(r.url, "/getUser")) {
			return fake::api_result(board_user(invalid ? Json::Array{ -1, -9, Json::Array{ 2, false }, 2, 2 }
					: Json::Array{ -1, 2 }));
		}
		if (ends_with(r.url, "/addonCollectionGet") && reordered) {
			Json collection = Json::parse(ADDONS);
			Json descriptor = collection["addons"][0];
			Json manifest = descriptor["manifest"];
			const Json catalogs = manifest["catalogs"];
			manifest.set("catalogs", Json::Array{ catalogs[1], catalogs[0], catalogs[2] });
			descriptor.set("manifest", manifest);
			collection.set("addons", Json::Array{ descriptor });
			return fake::api_result(collection.dump());
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh_catalogs();
	fake::settle();
	CHECK(s.board().empty());
	CHECK_EQ(s.board_status().invalid_weights, size_t(3));
	CHECK(!s.board_error().empty());
	CHECK_EQ(s.board_status().last_success, int64_t(0));

	invalid = false;
	s.refresh_catalogs();
	fake::settle();
	CHECK_EQ(s.board_status().source, "Live account");
	CHECK_EQ(s.board().size(), size_t(1));

	reordered = true;
	s.refresh_catalogs();
	fake::settle();
	CHECK_EQ(s.board_status().source, "Fallback");
	CHECK(s.board_error().find("order changed") != std::string::npos);
	CHECK(s.board().empty());
}

TEST(board_diagnostic_separates_a_server_default_from_manifest_fallback) {
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = answer; // the user response has no premiumPrefs.catalogWeights
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board_status().source, "Fallback");
	CHECK_EQ(s.board_status().weights_origin, "manifest");
	CHECK_EQ(s.board_status().server_weights, "missing");
	CHECK(s.export_diagnostics());
	const auto &report = fake::files.at("/fake/diagnostics.txt");
	CHECK(report.find("Board weights: manifest | Server weights: missing") != std::string::npos);
	CHECK(report.find("@example.com") == std::string::npos);
}

TEST(stremio_profile_switch_uses_child_auth_and_checks_pin_response) {
	fake::reset();
	board_session();
	bool reject = true;
	bool profile_requested = false;
	bool child_library_requested = false;
	fake::handler = [&](const http::Request &r) {
		const Json body = Json::parse(r.body);
		if (ends_with(r.url, "/authenticateProfile")) {
			profile_requested = body["authKey"].as_string() == "key" && body["profileId"].as_string() == "child" &&
					body["pin"].as_string() == "1234";
			if (reject) return fake::json(R"({"error":{"code":21}})");
			return fake::api_result(R"({"authKey":"child-key","user":{"_id":"child","parent_id":"me"}})");
		}
		const bool child = body["authKey"].as_string() == "child-key";
		if (ends_with(r.url, "/getUser")) {
			return fake::api_result(child ?
					R"({"_id":"child","parent_id":"me","premiumPrefs":{"catalogWeights":{"board":[-1,2]}}})" :
					R"({"_id":"me","premiumPrefs":{"userProfiles":{"child":{"name":"Child","hasPin":true}},"catalogWeights":{"board":[1,-2]}}})");
		}
		if (ends_with(r.url, "/datastoreGet") && child) {
			child_library_requested = true;
			return fake::api_result("[]");
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.profiles().size(), size_t(2));
	CHECK_EQ(s.board().at(0).title, "Popular - Movie");
	s.switch_profile("child", "1234");
	fake::settle();
	CHECK(profile_requested);
	CHECK(!s.profile_error().empty());
	CHECK_EQ(s.board().at(0).title, "Popular - Movie");
	reject = false;
	s.switch_profile("child", "1234");
	fake::settle();
	CHECK(s.board().empty());
	s.refresh();
	fake::settle();
	CHECK(child_library_requested);
	CHECK_EQ(s.profile_label(), "Child");
	CHECK_EQ(s.board().at(0).title, "Popular - Series");
	CHECK(s.library("", Stremio::LibrarySort::LAST_WATCHED).empty());
	CHECK(fake::files.at("/fake/session.json").find("1234") == std::string::npos);
}

TEST(stremio_unrated_library_items_get_a_bounded_certification_fetch) {
	fake::reset();
	fake::unix_time = NOW;
	board_session();
	int meta_requests = 0;
	fake::handler = [&](const http::Request &r) {
		if (r.url.find("/meta/movie/tt1375666.json") != std::string::npos) {
			meta_requests++;
			return fake::json(R"({"meta":{"id":"tt1375666","type":"movie","name":"Inception","certification":"PG-13"}})");
		}
		if (r.url.find("/meta/series/tt0903747.json") != std::string::npos) {
			meta_requests++;
			return fake::json(R"({"meta":{"id":"tt0903747","type":"series","name":"Breaking Bad"}})");
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	profile_controls::Settings rules;
	rules.age_limit = true;
	rules.max_age = 13;
	s.refresh();
	fake::settle();
	// Removed items are never fetched; each unrated title is asked about once.
	CHECK_EQ(meta_requests, 2);
	const LibraryItem *movie = s.library_item("tt1375666");
	CHECK(movie && movie->certification == "PG-13");
	const LibraryItem *series = s.library_item("tt0903747");
	CHECK(series && series->certification.empty());
	CHECK(access_policy::rating_allowed(rules, movie->certification)); // rated copy is now visible
	CHECK(!access_policy::rating_allowed(rules, series->certification)); // unknown still fails closed
	s.refresh();
	fake::settle();
	CHECK_EQ(meta_requests, 2);
	// A library refresh rebuilds every item from the API's unrated entry; the
	// certification learned from meta must survive that rebuild.
	movie = s.library_item("tt1375666");
	CHECK(movie && movie->certification == "PG-13");
}

TEST(stremio_certification_fetch_reaches_items_beyond_the_first_batch) {
	fake::reset();
	fake::unix_time = NOW;
	board_session();
	Json library = Json::array();
	for (int i = 1; i <= 30; i++) {
		const std::string id = "tt9" + std::string(i < 10 ? "00000" : "0000") + std::to_string(i);
		library.push(Json::Object{ { "_id", id }, { "name", "Title " + std::to_string(i) }, { "type", "movie" },
				{ "removed", false }, { "temp", false }, { "_mtime", "2026-10-01T00:00:00.000Z" } });
	}
	const std::string collection = library.dump();
	int meta_requests = 0;
	fake::handler = [&](const http::Request &r) {
		if (ends_with(r.url, "/datastoreGet")) return fake::api_result(collection);
		if (r.url.find("/meta/movie/") != std::string::npos) {
			meta_requests++;
			const size_t slash = r.url.rfind('/');
			const std::string rest = r.url.substr(slash + 1);
			const int number = atoi(rest.c_str() + 2) - 9000000; // tt9 + padded NN
			if (number <= 24) return fake::json(R"({"meta":{"type":"movie","name":"No rating"}})");
			return fake::json(R"({"meta":{"type":"movie","name":"All ages","certification":"G"}})");
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	// The first pass can only ask about 24 ids and none of them has a rating.
	CHECK_EQ(meta_requests, 24);
	CHECK(s.library_item("tt9000001") && s.library_item("tt9000001")->certification.empty());
	CHECK(s.library_item("tt9000025") && s.library_item("tt9000025")->certification.empty());
	s.refresh();
	fake::settle();
	// A later pass reaches the remaining ids even though the first 24 never
	// returned a rating; the all-ages one becomes visible and unknown stays out.
	CHECK_EQ(meta_requests, 30);
	CHECK_EQ(s.library_item("tt9000025")->certification, "G");
	CHECK(s.library_item("tt9000001")->certification.empty());
	profile_controls::Settings kid;
	kid.age_limit = true;
	kid.max_age = 13;
	CHECK(access_policy::rating_allowed(kid, "G"));
	CHECK(!access_policy::rating_allowed(kid, ""));
}

TEST(stremio_profile_switch_a_b_a_restores_each_board_and_survives_restart) {
	fake::reset();
	fake::unix_time = NOW;
	board_session();
	int switches = 0;
	fake::handler = [&](const http::Request &r) {
		const Json body = Json::parse(r.body);
		if (ends_with(r.url, "/authenticateProfile")) {
			switches++;
			const std::string id = body["profileId"].as_string();
			if (id == "child") {
				return fake::api_result(R"({"authKey":"child-key","user":{"_id":"child","parent_id":"me","premiumPrefs":{"catalogWeights":{"board":[-1,2]}}}})");
			}
			return fake::api_result(R"({"authKey":"key","user":{"_id":"me","premiumPrefs":{"userProfiles":{"child":{"name":"Child","hasPin":true}},"catalogWeights":{"board":[1,-2]}}}})");
		}
		const bool child = body["authKey"].as_string() == "child-key";
		if (ends_with(r.url, "/getUser")) {
			return fake::api_result(child ? R"({"_id":"child","parent_id":"me","premiumPrefs":{"catalogWeights":{"board":[-1,2]}}})"
										 : R"({"_id":"me","premiumPrefs":{"userProfiles":{"child":{"name":"Child","hasPin":true}},"catalogWeights":{"board":[1,-2]}}})");
		}
		if (ends_with(r.url, "/datastoreGet")) return fake::api_result(LIBRARY);
		if (ends_with(r.url, "/addonCollectionGet")) return fake::api_result(ADDONS);
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), (size_t)1);
	CHECK_EQ(s.board()[0].title, "Popular - Movie");

	s.switch_profile("child", "1234");
	fake::settle();
	CHECK_EQ(switches, 1);
	CHECK_EQ(s.profile_label(), "Child");
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().size(), (size_t)1);
	CHECK_EQ(s.board()[0].title, "Popular - Series");
	CHECK_EQ(s.library("", Stremio::LibrarySort::LAST_WATCHED).size(), (size_t)2);

	// A restart must come back as the child, not as the owner's cached Board.
	Stremio restarted;
	restarted.init();
	CHECK_EQ(restarted.profile_label(), "Child");
	CHECK_EQ(restarted.profile_id(), "child");
	restarted.refresh();
	fake::settle();
	CHECK_EQ(restarted.board().at(0).title, "Popular - Series");

	s.switch_profile("me", "");
	fake::settle();
	CHECK_EQ(switches, 2);
	CHECK_EQ(s.profile_label(), "Account owner");
	s.refresh();
	fake::settle();
	CHECK_EQ(s.board().at(0).title, "Popular - Movie");
}

TEST(stremio_delayed_profile_response_after_logout_is_dropped) {
	fake::reset();
	fake::unix_time = NOW;
	board_session();
	fake::handler = [](const http::Request &r) {
		const Json body = Json::parse(r.body);
		if (ends_with(r.url, "/authenticateProfile"))
			return fake::api_result(R"({"authKey":"child-key","user":{"_id":"child","parent_id":"me"}})");
		if (ends_with(r.url, "/getUser"))
			return fake::api_result(R"({"_id":"me","premiumPrefs":{"userProfiles":{"child":{"name":"Child"}},"catalogWeights":{"board":[1,-2]}}})");
		if (ends_with(r.url, "/addonCollectionGet")) return fake::api_result(ADDONS);
		if (ends_with(r.url, "/datastoreGet")) return fake::api_result(LIBRARY);
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh();
	fake::settle();
	s.switch_profile("child", "1234");
	// The authenticate answer is still in flight when the session ends.
	s.logout();
	fake::settle();
	CHECK(!s.logged_in());
	CHECK_EQ(s.profile_id(), "");
	CHECK(s.board().empty());
	CHECK(fake::files.find("/fake/session.json") == fake::files.end());
}

TEST(demo_profiles_have_distinct_board_order_visibility_and_names) {
	const Json owner = profile_board::demo_weights(3, "demo-owner");
	CHECK_EQ(owner.size(), (size_t)3);
	CHECK_EQ(owner[0].as_int(), int64_t(1));
	CHECK_EQ(owner[2].as_int(), int64_t(3));
	const Json alex = profile_board::demo_weights(3, "demo-alex");
	CHECK_EQ(alex.size(), (size_t)3);
	// Reverse order, the manifest's first catalog hidden, the last renamed.
	CHECK_EQ(alex[0][0].as_int(), int64_t(3));
	CHECK_EQ(alex[0][1].as_string(), "Alex Picks");
	CHECK_EQ(alex[1].as_int(), int64_t(2));
	CHECK_EQ(alex[2].as_int(), int64_t(-1));
	const Json kids = profile_board::demo_weights(3, "demo-kids");
	CHECK_EQ(kids[0].as_int(), int64_t(1));
	CHECK_EQ(kids[1].as_int(), int64_t(-2));
	CHECK_EQ(kids[2].as_int(), int64_t(-3));
	CHECK(profile_board::demo_weights(0, "demo-alex").elements().empty());
}

TEST(stremio_board_duplicate_id_uses_first_manifest_declaration) {
	fake::reset();
	board_session();
	fake::handler = [](const http::Request &r) {
		if (ends_with(r.url, "/getUser")) return fake::api_result(board_user(Json::Array{ -1, 2 }));
		if (ends_with(r.url, "/addonCollectionGet")) {
			Json collection = Json::parse(ADDONS);
			Json descriptor = collection["addons"][0];
			Json manifest = descriptor["manifest"];
			const Json catalogs = manifest["catalogs"];
			Json duplicate = catalogs[0];
			duplicate.set("name", "Alias");
			manifest.set("catalogs", Json::Array{ catalogs[0], duplicate, catalogs[1] });
			descriptor.set("manifest", manifest);
			collection.set("addons", Json::Array{ descriptor, descriptor });
			return fake::api_result(collection.dump());
		}
		return answer(r);
	};
	Stremio s;
	s.init();
	s.refresh_catalogs();
	fake::settle();
	CHECK_EQ(s.board_status().installed_addons, size_t(1));
	CHECK_EQ(s.board_status().catalogs.size(), size_t(3));
	CHECK(s.board_status().catalogs[0].hidden);
	CHECK(s.board_status().catalogs[1].mapping.find("Duplicate ignored") != std::string::npos);
	CHECK_EQ(s.board().size(), size_t(1));
	CHECK_EQ(s.board().at(0).title, "Popular - Series");
	CHECK_EQ(board_requests(), size_t(0));
}

TEST(stremio_meta_and_stream_requests_wait_for_a_new_profiles_addons) {
        fake::reset();
        fake::unix_time = NOW;
        fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
        fake::handler = [](const http::Request &r) {
                if (ends_with(r.url, "/meta/series/tt0903747.json")) {
                        return fake::json(R"({"meta":{"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
                                {"id":"tt0903747:2:5","season":2,"episode":5,"title":"Breakage"}]}})");
                }
                if (r.url.find("/stream/series/") != std::string::npos) {
                        return fake::json(R"({"streams":[{"name":"Source","url":"https://cdn.example/e2.mp4"}]})");
                }
                return answer(r);
        };
        Stremio s;
        s.init();
        s.refresh();
        // A profile switch clears addons_ until the collection arrives. Opening a
        // series in that window must not fail permanently.
        bool meta_ok = false, streams_ok = false, done = false;
        auto token = std::make_shared<int>(1);
        std::weak_ptr<int> weak = token;
        s.request_meta("series", "tt0903747", [&, token](bool ok, const MetaItem &meta, const std::string &) {
                meta_ok = ok && meta.name == "Breaking Bad" && meta.videos.size() == 1;
        });
        token.reset();
        s.request_streams("series", "tt0903747:2:5",
                        [&](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
                                streams_ok = streams_ok || !streams.empty();
                        },
                        [&] { done = true; });
        CHECK(!meta_ok);
        CHECK(!streams_ok);
        fake::settle();
        CHECK(meta_ok);
        CHECK(streams_ok);
        CHECK(done);
        CHECK(weak.expired());
}

TEST(stremio_switching_episodes_clears_previous_seek_offset) {
	Stremio s;
	signed_in(s);
	const MetaItem meta = MetaItem::from_json(Json::parse(R"({"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
		{"id":"tt0903747:2:5","season":2,"episode":5},
		{"id":"tt0903747:2:6","season":2,"episode":6}]})"));
	s.player_start("tt0903747", "tt0903747:2:5", &meta);
	s.player_time_changed(900000, 2700000);
	s.player_stop();
	CHECK_EQ(s.player_start("tt0903747", "tt0903747:2:6", &meta), (int64_t)0);
	s.player_time_changed(2000, 2600000);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt0903747");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->video_id, std::string("tt0903747:2:6"));
		CHECK_EQ(item->time_offset, (int64_t)2000);
		CHECK_EQ(item->duration, (int64_t)2600000);
	}
}

TEST(stremio_autoplay_requests_only_exact_previous_addon_transport) {
	Stremio s;
	fake::reset();
	board_session();
	Json collection = Json::parse(ADDONS);
	Json duplicate = collection["addons"][1];
	duplicate.set("transportUrl", "https://other.example/manifest.json");
	Json addons = collection["addons"];
	addons.push(duplicate);
	collection.set("addons", addons);
	fake::handler = [&](const http::Request &r) {
		if (ends_with(r.url, "/addonCollectionGet")) return fake::api_result(collection.dump());
		if (r.url.find("/stream/series/") != std::string::npos)
			return fake::json(R"({"streams":[{"url":"https://video.example/next.mp4","name":"1080p"}]})");
		return answer(r);
	};
	s.init();
	s.refresh();
	fake::settle();
	fake::requests.clear();
	int results = 0, done = 0;
	s.request_streams("series", "tt0903747:2:6",
		[&](const std::string &, std::vector<StreamItem> &streams, const std::string &) {
			for (const auto &stream : streams) {
				++results;
				CHECK_EQ(stream.addon_transport, "https://streams.example/manifest.json");
			}
		}, [&] { ++done; }, "https://streams.example/manifest.json");
	fake::settle();
	CHECK_EQ(results, 1);
	CHECK_EQ(done, 1);
	CHECK_EQ(fake::requests.size(), size_t(1));
	CHECK(fake::requests[0].url.find("https://streams.example/stream/series/") == 0);
	CHECK(fake::requests[0].url.find("2:6") != std::string::npos || fake::requests[0].url.find("2%3A6") != std::string::npos);
	s.request_streams("series", "tt0903747:2:7",
		[&](const std::string &, std::vector<StreamItem> &, const std::string &) { ++results; },
		[&] { ++done; }, "https://missing.example/manifest.json");
	fake::settle();
	CHECK_EQ(results, 1);
	CHECK_EQ(done, 2);
	CHECK_EQ(fake::requests.size(), size_t(1));
}
