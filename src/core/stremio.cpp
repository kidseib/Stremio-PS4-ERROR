#include "stremio.h"

#include "access_policy.h"
#if defined(STREMIO_DEV)
#include "profile_board.h"
#endif

#include "profile_controls.h"
#include "diagnostics.h"
#include "system_profile.h"

#include "../net/artwork.h"
#include "../net/http.h"
#include "../net/urls.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <set>
#include <tuple>

namespace {

const char *API_URL = "https://api.strem.io/api/";
const char *LINK_API_URL = "https://link.stremio.com/api/v2/";
const char *LIBRARY_COLLECTION = "libraryItem";
// Posters resolved for library entries that arrived without one.
const char *POSTER_CACHE_FILE = "poster-cache.json";

size_t poster_cache_limit() {
	const int entries = system_profile::values().metadata_entries;
	return entries <= 0 ? (size_t)-1 : (size_t)entries;
}
const size_t CATALOG_PREVIEW_SIZE = 100;
const int NOTIFICATION_ITEMS_COUNT = 100;
const size_t BOARD_ROW_SIZE = 30;
const size_t BOARD_REQUESTS = 3;
const double LINK_POLL_SECONDS = 3.0;
const double LINK_CODE_TTL_SECONDS = 300.0;

std::string session_path() {
	return platform::data_dir() + "session.json";
}

std::string board_cache_path() {
	return platform::data_dir() + "board-cache.json";
}

std::string profile_prefs_path() {
	return platform::data_dir() + "profile-prefs.json";
}

bool save_file(const std::string &destination, const std::string &data) {
	const std::string temporary = destination + ".tmp";
	if (platform::write_file(temporary, data) && platform::replace_file(temporary, destination)) return true;
	platform::remove_file(temporary);
	return false;
}

// Parses JSON on the worker thread (libraries can be several MB).
void parse_on_worker(http::Response &res) {
	if (!res.error.empty()) return;
	std::string err;
	auto json = std::make_shared<Json>(Json::parse(res.body, &err));
	if (!err.empty()) {
		res.error = "invalid JSON (" + err + ")";
		return;
	}
	res.body.clear();
	res.payload = json;
}

std::string capitalize(const std::string &s) {
	if (s.empty()) return s;
	std::string out = s;
	out[0] = (char)toupper((unsigned char)out[0]);
	return out;
}

// Content types in the order they're offered: movie and series first, then A-Z.
void sort_types(std::vector<std::string> &types) {
	auto rank = [](const std::string &t) { return t == "movie" ? 0 : t == "series" ? 1 : 2; };
	std::sort(types.begin(), types.end(), [&](const std::string &a, const std::string &b) {
		return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
	});
}

} // namespace

Stremio &stremio() {
	static Stremio instance;
	return instance;
}

// --- plumbing -------------------------------------------------------------------

void Stremio::fetch_json(const std::string &url, std::function<void(bool, const Json &, const std::string &)> cb, bool stream_request) {
	http::get(
			url,
			[cb, stream_request](http::Response &res) {
				if (stream_request) diagnostics::record(diagnostics::Event::StreamHttp, res.status, !res.error.empty());
				if (res.status && (res.status < 200 || res.status >= 300)) return cb(false, Json(), "HTTP " + std::to_string(res.status));
				if (!res.error.empty()) return cb(false, Json(), res.error);
				auto json = std::static_pointer_cast<Json>(res.payload);
				if (!json) return cb(false, Json(), "HTTP " + std::to_string(res.status));
				cb(true, *json, "");
			},
			parse_on_worker);
}

// APIResult envelope: {"result": ...} or {"error": {message, code}}.
static void unwrap(http::Response &res, const std::function<void(bool, const Json &, const std::string &)> &cb) {
	if (!res.error.empty()) return cb(false, Json(), res.error);
	auto json = std::static_pointer_cast<Json>(res.payload);
	if (!json || !json->is_object()) return cb(false, Json(), "unexpected response (HTTP " + std::to_string(res.status) + ")");
	if (json->has("error")) {
		const Json &e = (*json)["error"];
		return cb(false, Json(), e.is_object() ? e["message"].as_string("unknown error") : e.dump());
	}
	if (res.ok() && json->has("result")) return cb(true, (*json)["result"], "");
	cb(false, Json(), "malformed response");
}

void Stremio::call_api(const std::string &method, const Json &body, ApiCallback cb) {
	http::Request req;
	req.method = "POST";
	req.url = std::string(API_URL) + method;
	req.headers.push_back("Content-Type: application/json");
	req.body = body.dump();
	http::send(req, [cb, method](http::Response &res) {
		using diagnostics::Event;
		const int code = res.payload ? static_cast<int>((*std::static_pointer_cast<Json>(res.payload))["error"]["code"].as_int()) : 0;
		if (method == "getUser") diagnostics::record(Event::UserHttp, res.status, !res.error.empty(), code);
		if (method == "addonCollectionGet") diagnostics::record(Event::AddonsHttp, res.status, !res.error.empty(), code);
		if (method == "premiumPrefs/authenticateProfile") diagnostics::record(Event::ProfileHttp, res.status, !res.error.empty(), code);
		unwrap(res, cb);
	}, parse_on_worker);
}

void Stremio::call_link_api(const std::string &method, const std::string &query, ApiCallback cb) {
	http::get(std::string(LINK_API_URL) + method + "?" + query, [cb](http::Response &res) { unwrap(res, cb); },
			parse_on_worker);
}

// --- session ----------------------------------------------------------------------

void Stremio::init() {
	load_poster_cache();
	std::string text;
	if (platform::read_file(session_path(), text)) {
		Json s = Json::parse(text);
		if (s["authKey"].is_string()) {
			auth_key_ = s["authKey"].as_string();
			user_ = s["user"];
			master_key_ = s["masterKey"].as_string();
			master_id_ = s["masterId"].as_string();
			profile_roster_ = s["profiles"];
		}
	}
	if (logged_in() && platform::read_file(board_cache_path(), text)) {
		Json cache = Json::parse(text);
		if (!user_["_id"].as_string().empty() && cache["profile"].as_string() == user_["_id"].as_string()) {
			board_cache_ = cache;
			board_status_.last_success = cache["time"].as_int();
		}
	}
	load_profile_prefs();
	platform::log("session: %s", logged_in() ? "signed in" : "signed out");
}

void Stremio::load_profile_prefs() {
	remember_profile_ = false;
	remembered_profile_.clear();
	std::string text;
	if (!platform::read_file(profile_prefs_path(), text)) return;
	const Json prefs = Json::parse(text);
	remember_profile_ = prefs["remember"].as_int() != 0;
	remembered_profile_ = prefs["profile"].as_string();
}

void Stremio::save_profile_prefs() {
	if (demo_) return;
	Json prefs = Json::object();
	prefs.set("remember", remember_profile_).set("profile", remembered_profile_);
	if (!save_file(profile_prefs_path(), prefs.dump())) platform::log("couldn't save profile preferences");
}

void Stremio::set_remember_profile(bool on) {
	remember_profile_ = on;
	if (on && remembered_profile_.empty()) remembered_profile_ = profile_id();
	save_profile_prefs();
}

#if defined(STREMIO_DEV)
// Development builds: a sample session that never talks to an account.
void Stremio::start_demo() {
	demo_ = true;
	auth_key_ = "demo";
	user_ = Json::object();
	user_.set("email", "demo@example.com");
	// A stable demo profile id so per-profile controls (and their screenshots)
	// have a profile to belong to without a real account.
	user_.set("_id", "demo-owner");
	auth_rev++;
	platform::log("demo mode (no account)");
}
#endif

void Stremio::save_session() {
	if (demo_) return;
	Json s = Json::object();
	s.set("authKey", auth_key_).set("user", user_).set("masterKey", master_key_)
			.set("masterId", master_id_).set("profiles", profile_roster_);
	if (!save_file(session_path(), s.dump())) platform::log("couldn't save session");
}

void Stremio::apply_auth(const Json &result) {
	reset_account_data();
	auth_key_ = result["authKey"].as_string();
	user_ = result["user"];
	if (user_["parent_id"].as_string().empty()) {
		master_id_ = user_["_id"].as_string();
		profile_roster_ = user_["premiumPrefs"]["userProfiles"];
	}
	save_session();
	auth_rev++;
}

std::string Stremio::profile_label() const {
	const auto &name = profile_roster_[user_["_id"].as_string()]["name"].as_string();
	if (!name.empty()) return name;
	return user_["parent_id"].as_string().empty() ? "Account owner" : "Member profile";
}

void Stremio::request_startup_profile() {
	startup_profile_pending_ = !demo_;
#if defined(STREMIO_DEV)
	if (demo_profiles_) startup_profile_pending_ = true; // the layout fixture still shows the picker
#endif
}

#if defined(STREMIO_DEV)
void Stremio::start_demo_profiles() {
	demo_profiles_ = true;
	startup_profile_pending_ = true;
	demo_active_profile_ = "demo-owner";
	master_id_ = "demo-owner";
	profile_roster_ = Json::object();
	profile_roster_.set("demo-owner", Json::object().set("name", "Account owner"));
	profile_roster_.set("demo-alex", Json::object().set("name", "Alex"));
	profile_roster_.set("demo-kids", Json::object().set("name", "Kids").set("hasPin", true));
}
#endif

std::vector<AccountProfile> Stremio::profiles() const {
#if defined(STREMIO_DEV)
	if (demo_profiles_) {
		const std::string current = user_["_id"].as_string("demo-owner");
		return { { "demo-owner", "Account owner", false, current == "demo-owner" },
			{ "demo-alex", "Alex", false, current == "demo-alex" },
			{ "demo-kids", "Kids", true, current == "demo-kids" } };
	}
#endif
	std::vector<AccountProfile> result;
	const auto &current = user_["_id"].as_string();
	for (const auto &entry : profile_roster_.items()) {
		const Json &profile = entry.second;
		result.push_back({ entry.first, profile["name"].as_string(entry.first == master_id_ ? "Account owner" : "Member profile"),
			profile["hasPin"].as_bool() || profile["locked"].as_bool(), entry.first == current });
	}
	if (!master_id_.empty() && !profile_roster_.has(master_id_)) {
		result.insert(result.begin(), { master_id_, "Account owner", false, current == master_id_ });
	}
	return result;
}

void Stremio::switch_profile(const std::string &id, const std::string &pin) {
#if defined(STREMIO_DEV)
	if (demo_profiles_) {
		// A demo switch must actually change what Home shows, otherwise the
		// layout fixture hides a broken switcher. The demo PIN is documented in
		// docs/QA.md; Kids Mode still fails closed on a wrong or missing PIN.
		if (switching_profile_) return;
		const auto choices = profiles();
		if (std::none_of(choices.begin(), choices.end(), [&](const AccountProfile &p) { return p.id == id; })) return;
		if (id == user_["_id"].as_string()) return;
		if (id == "demo-kids" && pin != "1234") {
			profile_error_ = pin.empty() ? "That profile needs a PIN" : "Wrong PIN";
			return;
		}
		profile_error_.clear();
		demo_active_profile_ = id;
		user_.set("_id", id);
		reset_account_data();
		profile_switch_rev++;
		startup_profile_pending_ = false;
		remembered_profile_ = id;
		auth_rev++;
		refresh();
		return;
	}
#endif
	if (!logged_in() || demo_ || switching_profile_ || id == user_["_id"].as_string()) return;
	const auto choices = profiles();
	if (std::none_of(choices.begin(), choices.end(), [&](const AccountProfile &p) { return p.id == id; })) return;
	const std::string key = master_key_.empty() && user_["parent_id"].as_string().empty() ? auth_key_ : master_key_;
	if (key.empty()) {
		profile_error_ = "Sign in as the account owner to switch profiles";
		return;
	}
	profile_error_.clear();
	switching_profile_ = true;
	const int gen = gen_;
	Json body = Json::object();
	body.set("type", "AuthenticateProfile").set("authKey", key).set("profileId", id).set("pin", pin);
	call_api("premiumPrefs/authenticateProfile", body, [this, gen, id, key](bool ok, const Json &result, const std::string &) {
		if (gen != gen_) return;
		switching_profile_ = false;
		if (!ok || result["authKey"].as_string().empty() || result["user"]["_id"].as_string() != id) {
			profile_error_ = "Profile authentication failed. Check the PIN or reconnect.";
			return;
		}
		master_key_ = id == master_id_ ? "" : key;
		profile_switch_rev++;
		startup_profile_pending_ = false;
		remembered_profile_ = id;
		save_profile_prefs();
		apply_auth(result);
	});
}

void Stremio::reset_account_data() {
	gen_++;
	library_syncing_ = false;
	pending_board_syncs_ = 0;
	user_sync_ok_ = false;
	profile_mismatch_ = false;
	switching_profile_ = false;
	profile_error_.clear();
	library_.clear();
	library_loaded_ = false;
	library_error_.clear();
	addons_.clear();
	addons_loaded_ = false;
	addons_error_.clear();
	notifications_.clear();
	certification_requests_.clear();
	board_.clear();
	board_generation_++;
	board_error_.clear();
	next_board_row_ = 0;
	board_cache_ = Json();
	board_status_ = BoardSyncStatus();
	search_.clear();
	search_query_.clear();
	search_gen_++;
	discover_gen_++;
	player_active_ = false;
	discover_ = Discover();
	discover_opened_ = false;
	discover_sources_.clear();
	if (!demo_) {
		platform::remove_file(board_cache_path());
		platform::remove_file(board_cache_path() + ".tmp");
	}
	diagnostics::clear();
	library_rev++;
	board_rev++;
}

void Stremio::logout() {
	// Keep parental restrictions in force after the session ends: the local
	// profile inherits the active profile's stricter rules before the id is
	// cleared. This also covers a revoked key, not only the visible buttons.
	profile_controls::preserve_active_for_local();
	stop_link_login();
	if (logged_in() && !demo_) {
		Json body = Json::object(); // best effort: invalidate the key server-side
		body.set("type", "Logout").set("authKey", auth_key_);
		call_api("logout", body, [](bool, const Json &, const std::string &) {});
	}
	reset_account_data();
	auth_key_.clear();
	user_ = Json();
	master_key_.clear();
	master_id_.clear();
	profile_roster_ = Json();
	if (!demo_) {
		platform::remove_file(session_path());
		platform::remove_file(session_path() + ".tmp");
		remembered_profile_.clear();
		save_profile_prefs();
	}
	demo_ = false;
	auth_rev++;
}

// --- link (QR) login ----------------------------------------------------------------

void Stremio::start_link_login() {
	stop_link_login();
	const int gen = link_gen_;
	link_.active = true;
	link_.status = "Getting a code\xE2\x80\xA6";
	link_polling_ = true; // request in flight: update() must not restart it
	call_link_api("create", "type=Create", [this, gen](bool ok, const Json &result, const std::string &error) {
		if (gen != link_gen_) return;
		link_polling_ = false;
		platform::log("link create: %s", ok ? "ok" : "failed");
		if (!ok || !result["code"].is_string()) {
			link_.status = ok ? "Unexpected link response" : error;
			link_.error = true;
			link_poll_in_ = 5; // retry
			link_.code.clear();
			return;
		}
		link_.code = result["code"].as_string();
		link_.link = result["link"].as_string("");
		link_.qr_url = result["qrcode"].as_string("");
		link_.status = "Waiting for you to approve the sign-in\xE2\x80\xA6";
		link_.error = false;
		link_age_ = 0;
		link_poll_in_ = LINK_POLL_SECONDS;
	});
}

void Stremio::stop_link_login() {
	link_gen_++;
	link_ = LinkLogin();
	link_polling_ = false;
}

void Stremio::update(double dt) {
	if (catalogs_suspended_ || !link_.active) return;
	link_age_ += dt;
	link_poll_in_ -= dt;
	if (link_poll_in_ > 0 || link_polling_) return;
	if (link_.code.empty() || link_age_ > LINK_CODE_TTL_SECONDS) {
		start_link_login(); // first code failed, or this one expired
		return;
	}
	poll_link();
}

void Stremio::poll_link() {
	const int gen = link_gen_;
	link_polling_ = true;
	call_link_api("read", "type=Read&code=" + uri_encode(link_.code), [this, gen](bool ok, const Json &result, const std::string &) {
		if (gen != link_gen_) return;
		link_polling_ = false;
		link_poll_in_ = LINK_POLL_SECONDS;
		// Until the code is approved, `read` answers with an error: keep polling.
		if (!ok || !result["authKey"].is_string()) return;
		const std::string token = result["authKey"].as_string();
		stop_link_login();
		link_.status = "Signing in\xE2\x80\xA6";
		Json body = Json::object();
		body.set("type", "LoginWithToken").set("token", token);
		call_api("loginWithToken", body, [this](bool ok2, const Json &auth, const std::string &error) {
			if (!ok2 || !auth["authKey"].is_string()) {
				platform::log("loginWithToken failed: %s", error.c_str());
				start_link_login();
				link_.status = "Sign-in failed: " + error;
				link_.error = true;
				return;
			}
			apply_auth(auth);
			platform::log("signed in");
		});
	});
}

// --- data ---------------------------------------------------------------------------

#if defined(STREMIO_DEV)
// Sample library for demo mode: in-progress items and a series watched long
// ago (so the real Cinemeta add-on reports new episodes for it).
static const char *DEMO_LIBRARY = R"([
 {"_id":"tt0903747","name":"Breaking Bad","type":"series","poster":"https://images.metahub.space/poster/medium/tt0903747/img","removed":false,"temp":false,"_mtime":"2026-10-05T20:00:00.000Z","state":{"video_id":"tt0903747:2:5","timeOffset":1200000,"duration":2820000,"lastWatched":"2026-10-05T20:00:00.000Z"}},
 {"_id":"tt15239678","name":"Dune: Part Two","type":"movie","poster":"https://images.metahub.space/poster/medium/tt15239678/img","removed":false,"temp":false,"_mtime":"2026-10-04T20:00:00.000Z","state":{"video_id":"tt15239678","timeOffset":5400000,"duration":9960000,"lastWatched":"2026-10-04T20:00:00.000Z"}},
 {"_id":"tt14452776","name":"The Bear","type":"series","poster":"https://images.metahub.space/poster/medium/tt14452776/img","removed":false,"temp":false,"_mtime":"2026-10-03T20:00:00.000Z","state":{"video_id":"tt14452776:2:3","timeOffset":0,"duration":0,"lastWatched":"2023-07-01T00:00:00.000Z"}}
])";
#endif

void Stremio::refresh() {
	if (!logged_in()) return;
#if defined(STREMIO_DEV)
	if (demo_) {
		if (catalog_syncing()) return;
		pending_board_syncs_ = 1;
		library_.clear();
		const Json demo = Json::parse(DEMO_LIBRARY); // keep alive for the loop
		for (const Json &d : demo.elements()) {
			LibraryItem item = LibraryItem::from_json(d);
			library_[item.id] = item;
		}
		library_loaded_ = true;
		library_rev++;
		addons_.clear();
		add_extra_addons({ "https://v3-cinemeta.strem.io/manifest.json" }, [this] {
			addons_loaded_ = true;
			discover_rebuild();
			after_sync(true);
		});
		return;
	}
#endif
	if (!library_syncing_) {
		library_syncing_ = true;
		sync_library();
	}
	refresh_catalogs();
}

void Stremio::refresh_catalogs() {
	if (!logged_in() || demo_ || catalog_syncing() || switching_profile_) return;
	pending_board_syncs_ = 2;
	user_sync_ok_ = false;
	profile_mismatch_ = false;
	board_error_.clear();
	board_status_.message = "Refreshing account and add-on data";
	board_rev++;
	sync_addons();
	sync_user();
}

void Stremio::sync_user() {
	const int gen = gen_;
	Json body = Json::object();
	body.set("type", "GetUser").set("authKey", auth_key_);
	call_api("getUser", body, [this, gen](bool ok, const Json &result, const std::string &error) {
		if (gen != gen_) return;
		const std::string &id = result["_id"].as_string();
		if (ok && !id.empty()) {
			if (!user_["_id"].as_string().empty() && id != user_["_id"].as_string()) {
				profile_mismatch_ = true;
				board_status_.message = "Profile identity changed. Sign out and sign in again.";
				user_sync_ok_ = false;
				board_error_ = board_status_.message;
				after_sync(true);
				return;
			}
			user_ = result;
			if (user_["parent_id"].as_string().empty()) {
				master_id_ = id;
				profile_roster_ = user_["premiumPrefs"]["userProfiles"];
			}
			user_sync_ok_ = true;
			board_error_.clear();
			save_session();
		} else {
			user_sync_ok_ = false;
			board_error_ = ok ? "Unexpected user response" : "Account preferences request failed";
		}
		after_sync(true);
	});
}

void Stremio::sync_library() {
	const int gen = gen_;
	Json body = Json::object();
	body.set("authKey", auth_key_).set("collection", LIBRARY_COLLECTION).set("ids", Json::array()).set("all", true);
	call_api("datastoreGet", body, [this, gen](bool ok, const Json &result, const std::string &error) {
		if (gen != gen_) return;
		if (!ok) {
			library_error_ = error;
			platform::log("library sync failed");
			// The API answers a revoked key with "Session does not exist".
			std::string e = error;
			for (char &c : e) c = (char)tolower((unsigned char)c);
			if (e.find("session") != std::string::npos || e.find("authkey") != std::string::npos) {
				logout(); // the key was revoked
				return;
			}
		} else {
			// Rebuild into a fresh map but keep every certification already learned
			// for an item: the API's library entry usually has none, and dropping it
			// here would hide the title again on the next refresh while the
			// per-session request set refuses to ask a second time.
			std::map<std::string, LibraryItem> next;
			for (const Json &d : result.elements()) {
				if (!d.is_object()) continue;
				LibraryItem item = LibraryItem::from_json(d);
				if (item.certification.empty()) {
					const auto old = library_.find(item.id);
					if (old != library_.end()) item.certification = old->second.certification;
				}
				if (item.certification.empty()) item.certification = access_policy::cached_certification(item.id);
				next[item.id] = item;
			}
			library_.swap(next);
			library_error_.clear();
			platform::log("library: %zu items", library_.size());
			resolve_missing_posters();
		}
		library_loaded_ = true;
		library_rev++;
		after_sync(false);
	});
}

void Stremio::load_poster_cache() {
	std::string text;
	if (!platform::read_file(platform::data_dir() + POSTER_CACHE_FILE, text)) return;
	const Json cached = Json::parse(text);
	const size_t limit = poster_cache_limit();
	for (const auto &kv : cached.items()) {
		if (poster_cache_.size() >= limit) break;
		if (kv.second.is_string()) poster_cache_[kv.first] = kv.second.as_string();
	}
}

void Stremio::save_poster_cache() {
	Json out = Json::object();
	for (const auto &kv : poster_cache_) out.set(kv.first, kv.second);
	platform::write_file(platform::data_dir() + POSTER_CACHE_FILE, out.dump());
}

std::string Stremio::poster_for(const std::string &id) const {
	const auto item = library_.find(id);
	if (item != library_.end() && !item->second.poster.empty()) return item->second.poster;
	const auto cached = poster_cache_.find(id);
	return cached == poster_cache_.end() ? std::string() : cached->second;
}

// A library entry can arrive without a poster (a YouTube item, or an add-on
// that omits the field). The point is not to show a letter tile for that: ask
// the meta add-ons once, remember the answer on disk, and only keep the letter
// when the answer has no poster at all.
void Stremio::resolve_missing_posters() {
	for (auto &kv : library_) {
		LibraryItem &item = kv.second;
		if (!item.poster.empty()) continue;
		const auto cached = poster_cache_.find(item.id);
		if (cached != poster_cache_.end()) {
			if (!cached->second.empty()) item.poster = cached->second;
			continue;
		}
		if (!poster_requests_.insert(item.id).second) continue;
		const std::string type = item.type.empty() ? "movie" : item.type;
		const std::string id = item.id;
		request_meta(type, id, [this, id](bool ok, const MetaItem &meta, const std::string &) {
			const std::string url = ok ? meta.poster : std::string();
			if (ok) {
				artwork::remember(artwork::Item{ meta.id, meta.type, meta.name, meta.poster_images(),
						meta.landscape_images(), meta.logo_images() });
			}
			// The start-up profile bounds this metadata cache; an entry already
			// known is updated, a new one only fits while there is room.
			if (poster_cache_.count(id) || poster_cache_.size() < poster_cache_limit()) poster_cache_[id] = url;
			save_poster_cache();
			if (url.empty()) return;
			auto it = library_.find(id);
			if (it != library_.end() && it->second.poster.empty()) {
				it->second.poster = url;
				library_rev++;
			}
		});
	}
}

void Stremio::sync_addons() {
	const int gen = gen_;
	Json body = Json::object();
	body.set("type", "AddonCollectionGet").set("authKey", auth_key_).set("update", true);
	call_api("addonCollectionGet", body, [this, gen](bool ok, const Json &result, const std::string &error) {
		if (gen != gen_) return;
		if (!ok || !result["addons"].is_array()) {
			addons_error_ = ok ? "Unexpected add-on collection" : error;
			platform::log("add-ons sync failed");
		} else {
			addons_.clear();
			std::set<std::string> seen_urls;
			for (const Json &d : result["addons"].elements()) {
				const auto &url = d["transportUrl"].as_string();
				if (!url.empty() && d["manifest"].is_object() && seen_urls.insert(url).second) {
					addons_.push_back(Addon::from_json(d));
				}
			}
			addons_error_.clear();
			platform::log("add-ons: %zu", addons_.size());
		}
		auto done = [this, gen] {
			if (gen != gen_) return;
			addons_loaded_ = true;
			discover_rebuild();
			after_sync(true);
		};
#if defined(STREMIO_DEV)
		add_extra_addons({}, done);
#else
		done();
#endif
	});
}

#if defined(STREMIO_DEV)
// Fetches `urls` plus the add-ons in STREMIO_PS4_DEMO_ADDONS (comma-separated
// manifest URLs), used on top of the account's but never saved to it, and
// appends them to addons_ in that order, then calls `done`.
void Stremio::add_extra_addons(std::vector<std::string> urls, std::function<void()> done) {
	if (const char *env = getenv("STREMIO_PS4_DEMO_ADDONS")) {
		const std::string list = env;
		for (size_t start = 0; start < list.size();) {
			size_t end = list.find(',', start);
			if (end == std::string::npos) end = list.size();
			std::string u = list.substr(start, end - start);
			u.erase(0, u.find_first_not_of(' '));
			u.erase(u.find_last_not_of(' ') + 1);
			if (!u.empty()) urls.push_back(u);
			start = end + 1;
		}
	}
	if (urls.empty()) {
		done();
		return;
	}
	auto remaining = std::make_shared<int>((int)urls.size());
	auto loaded = std::make_shared<std::vector<std::pair<size_t, Addon>>>();
	for (size_t i = 0; i < urls.size(); i++) {
		const std::string url = urls[i];
		fetch_json(url, [this, url, i, remaining, loaded, done](bool ok, const Json &manifest, const std::string &error) {
			if (ok) {
				Json d = Json::object();
				d.set("transportUrl", url).set("manifest", manifest);
				loaded->push_back({ i, Addon::from_json(d) });
				platform::log("extra add-on: %s", urls::for_log(url).c_str());
			} else {
				platform::log("extra add-on %s failed: %s", urls::for_log(url).c_str(), error.c_str());
				if (demo_) addons_error_ = error;
			}
			if (--*remaining > 0) return;
			std::sort(loaded->begin(), loaded->end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			for (auto &entry : *loaded) addons_.push_back(entry.second);
			done();
		});
	}
}
#endif

void Stremio::after_sync(bool board_dependency) {
	if (board_dependency) {
		if (--pending_board_syncs_ != 0) return;
		load_board();
	} else {
		library_syncing_ = false;
	}
	if (addons_loaded_ && library_loaded_ && !library_syncing_ && !catalog_syncing()) {
		pull_notifications();
		fetch_certifications();
	}
}

// --- Continue watching ----------------------------------------------------------------

int Stremio::notification_count(const std::string &meta_id) const {
	auto it = notifications_.find(meta_id);
	return it == notifications_.end() ? 0 : it->second.count;
}

int64_t Stremio::cw_time(const LibraryItem &item) const {
	auto it = notifications_.find(item.id);
	return (it != notifications_.end() && it->second.count > 0) ? it->second.newest : item.mtime;
}

std::vector<const LibraryItem *> Stremio::continue_watching() const {
	std::vector<const LibraryItem *> items;
	for (const auto &kv : library_) {
		const LibraryItem &item = kv.second;
		if (!item.is_live() && (item.is_in_continue_watching() || notification_count(item.id) > 0)) {
			items.push_back(&item);
		}
	}
	std::sort(items.begin(), items.end(), [this](const LibraryItem *a, const LibraryItem *b) { return cw_time(*a) > cw_time(*b); });
	if (items.size() > CATALOG_PREVIEW_SIZE) items.resize(CATALOG_PREVIEW_SIZE);
	return items;
}

// --- Notifications: port of models/ctx/update_notifications.rs -------------------------

void Stremio::pull_notifications() {
	std::vector<const LibraryItem *> pull;
	for (const auto &kv : library_) {
		if (kv.second.should_pull_notifications()) pull.push_back(&kv.second);
	}
	std::sort(pull.begin(), pull.end(), [](const LibraryItem *a, const LibraryItem *b) { return a->mtime > b->mtime; });
	if (pull.empty()) return;

	// AggrRequest::CatalogsFiltered over `lastVideosIds` catalogs.
	auto results = std::make_shared<std::map<std::string, MetaItem>>();
	auto remaining = std::make_shared<int>(0);
	std::vector<std::string> urls;
	for (const Addon &addon : addons_) {
		for (const Catalog &cat : addon.catalogs) {
			if (!cat.are_extra_names_supported({ "lastVideosIds" })) continue;
			std::vector<std::string> ids;
			for (const LibraryItem *item : pull) {
				if (cat.type == item->type && addon.catalog_resource_supports(item->id, item->type) &&
						addon.manifest_supports(item->id, item->type)) {
					ids.push_back(item->id);
				}
			}
			if (ids.empty()) continue;
			const ExtraProp *prop = cat.extra_prop("lastVideosIds");
			const size_t limit = (size_t)std::min(prop ? prop->options_limit : 1, NOTIFICATION_ITEMS_COUNT);
			if (ids.size() > limit) ids.resize(limit);
			std::sort(ids.begin(), ids.end()); // stable order improves add-on caching
			std::string joined;
			for (size_t i = 0; i < ids.size(); i++) joined += (i ? "," : "") + ids[i];
			const std::string url = addon.resource_url("catalog", cat.type, cat.id, { { "lastVideosIds", joined } });
			if (!url.empty()) urls.push_back(url);
		}
	}
	*remaining = (int)urls.size();
	const int gen = gen_;
	for (const std::string &url : urls) {
		fetch_json(url, [this, gen, results, remaining](bool ok, const Json &json, const std::string &) {
			if (gen != gen_) return;
			std::vector<MetaItem> metas;
			if (ok && metas_from_response(json, metas)) {
				for (MetaItem &m : metas) {
					if (!m.videos.empty() && !results->count(m.id)) (*results)[m.id] = m;
				}
			}
			if (--*remaining > 0) return;
			// Videos released after the item was last watched (and not in the future).
			const int64_t now = platform::unix_time();
			notifications_.clear();
			for (const auto &kv : library_) {
				const LibraryItem &item = kv.second;
				auto it = results->find(item.id);
				if (!item.should_pull_notifications() || it == results->end() || item.last_watched == 0) continue;
				Notif n;
				std::vector<std::string> seen;
				for (const Video &v : it->second.videos) {
					if (v.released > 0 && item.last_watched < v.released && v.released <= now &&
							std::find(seen.begin(), seen.end(), v.id) == seen.end()) {
						seen.push_back(v.id);
						n.count++;
						n.newest = std::max(n.newest, v.released);
					}
				}
				if (n.count > 0) notifications_[item.id] = n;
			}
			platform::log("notifications: %zu items with new episodes", notifications_.size());
			notifications_rev++;
		});
	}
}

// --- Board: port of models/catalogs_with_extra.rs with no extra --------------------------

namespace {

struct BoardCatalog {
	size_t report;
	std::string url;
	size_t position;
};

int weight_id(const Json &weight) {
	if (weight.is_array() && (weight.size() != 2 || !weight[1].is_string())) return 0;
	const double id = (weight.is_array() ? weight[0] : weight).as_number();
	if (!std::isfinite(id) || std::trunc(id) != id || id < -INT32_MAX || id > INT32_MAX) return 0;
	return static_cast<int>(id);
}

bool complete_weights(const Json &weights, size_t count) {
	if (!weights.is_array() || weights.size() != count) return false;
	std::vector<bool> seen(count);
	for (const Json &weight : weights.elements()) {
		const size_t id = static_cast<size_t>(std::abs(weight_id(weight)));
		if (id == 0 || id > count || seen[id - 1]) return false;
		seen[id - 1] = true;
	}
	return true;
}

} // namespace

void Stremio::load_board() {
	board_.clear();
	board_generation_++;
	next_board_row_ = 0;
	board_rev++;
	board_status_.catalogs.clear();
	board_status_.invalid_weights = 0;
	board_status_.weights_origin = "none";
	board_status_.server_weights = "unknown";
	board_status_.installed_addons = addons_.size();

	std::vector<BoardCatalog> catalogs;
	std::vector<size_t> legacy;
	std::set<std::tuple<std::string, std::string, std::string>> seen;
	Json inventory = Json::array();
	const size_t missing = static_cast<size_t>(-1);
	size_t duplicates = 0;
	for (const Addon &addon : addons_) {
		const auto &resources = addon.resources.elements();
		const bool has_resource = std::any_of(resources.begin(), resources.end(), [](const Json &entry) {
			const auto &name = (entry.is_string() ? entry : entry["name"]).as_string();
			return name == "catalog" || name == "meta";
		});
		for (const Catalog &cat : addon.catalogs) {
			CatalogStatus status;
			status.addon = addon.name;
			status.id = cat.id;
			status.type = cat.type;
			status.name = cat.name.empty() ? cat.id : cat.name;
			status.title = status.name + " - " + capitalize(cat.type);
			status.mapping = "Outside Board";
			const size_t index = board_status_.catalogs.size();
			board_status_.catalogs.push_back(std::move(status));
			auto &report = board_status_.catalogs.back();
			if (!seen.emplace(addon.transport_url, cat.type, cat.id).second) {
				report.mapping = "Duplicate ignored (first manifest entry used)";
				duplicates++;
				continue;
			}
			if (!has_resource || cat.extra_prop("lastVideosIds") || cat.extra_prop("calendarVideosIds")) continue;
			const auto *search = cat.extra_prop("search");
			if (search && search->is_required) continue;
			const bool eligible = !cat.has_required_extra;
			legacy.push_back(eligible ? catalogs.size() : missing);
			inventory.push(Json::Array{ addon.transport_url, cat.type, cat.id, eligible });
			if (eligible) catalogs.push_back({ index, addon.resource_url("catalog", cat.type, cat.id), catalogs.size() });
		}
	}

	const bool same_inventory = board_cache_["inventory"].is_array() &&
			inventory.dump() == board_cache_["inventory"].dump();
	const Json account_live = user_["premiumPrefs"]["catalogWeights"]["board"];
#if defined(STREMIO_DEV)
	// Demo profiles have their own Board data; a real account always uses the
	// server's weights. Keeping this pure helper separate is what makes the
	// ordering and hidden-row rules testable without a session. None of these
	// fixture strings may reach the release build (CI greps the eboot).
	const Json demo_live = demo_profiles_ ? profile_board::demo_weights(catalogs.size(), demo_active_profile_) : Json();
	const Json &live = demo_profiles_ ? demo_live : account_live;
#else
	const Json &live = account_live;
#endif
	const Json &saved = board_cache_["weights"];
	const Json *weights = nullptr;
	const bool session_matches = !user_["_id"].as_string().empty() &&
			user_["_id"].as_string() == board_cache_["profile"].as_string();
	const bool stale = user_sync_ok_ && session_matches && !same_inventory && live.is_array() &&
			!live.elements().empty() && live.dump() == saved.dump();
	const bool current_complete = complete_weights(live, catalogs.size());
	const bool legacy_complete = legacy.size() != catalogs.size() && complete_weights(live, legacy.size());
	bool malformed = !live.is_array() && !live.is_null();
	if (user_sync_ok_ && live.is_array()) {
		std::set<size_t> ids;
		for (const auto &weight : live.elements()) {
			const size_t id = static_cast<size_t>(std::abs(weight_id(weight)));
			if (id == 0 || id > (legacy_complete ? legacy.size() : catalogs.size()) || !ids.insert(id).second) {
				board_status_.invalid_weights++;
			}
		}
		malformed |= board_status_.invalid_weights > 0;
	}
	if (malformed && board_status_.invalid_weights == 0) board_status_.invalid_weights = 1;

	board_status_.source = "Fallback";
	std::string reason = board_error_;
	const bool available = (user_sync_ok_ || demo_) && live.is_array() && !live.elements().empty() && !malformed;
	const bool same_profile = !profile_mismatch_;
	bool hold = !addons_error_.empty() || !same_profile || stale || malformed || (!user_sync_ok_ && !demo_);
	if (!addons_error_.empty()) {
		reason = "Installed add-ons request failed";
	} else if (!same_profile) {
		reason = "Account returned a different profile. Sign in again.";
	} else if (stale) {
		reason = "Add-on order changed but the server returned the previous Board weights";
	} else if (malformed) {
		reason = "Account returned incompatible Board weights";
	} else if (available) {
		weights = &live;
		board_status_.source = "Live account";
		reason = current_complete || legacy_complete ? "" : "Partial Board preferences. Unmatched rows use manifest order.";
	} else if (user_sync_ok_ || demo_) {
		reason = demo_ ? "Demo add-ons" : "No Board preferences returned for this profile. Showing add-on defaults.";
	}
	const bool live_defaults = user_sync_ok_ && !malformed && (live.is_null() || live.size() == 0);
	if (live_defaults && session_matches && addons_error_.empty()) {
		board_cache_ = Json();
		platform::remove_file(board_cache_path());
		board_status_.last_success = 0;
	}
	if (!live_defaults && !weights && addons_error_.empty() && same_profile && session_matches && same_inventory &&
			(complete_weights(saved, catalogs.size()) || complete_weights(saved, legacy.size()))) {
		weights = &saved;
		hold = false;
		board_status_.source = "Cache";
		reason = "Using last verified Board preferences. " + reason;
	}

	if (weights) {
		const bool use_legacy = legacy.size() != catalogs.size() && complete_weights(*weights, legacy.size());
		for (size_t position = 0; position < weights->size(); position++) {
			const Json &weight = (*weights)[position];
			const int signed_id = weight_id(weight);
			const size_t id = static_cast<size_t>(std::abs(signed_id));
			const size_t index = use_legacy ? legacy[id - 1] : id - 1;
			if (index == missing) continue;
			BoardCatalog &entry = catalogs[index];
			auto &report = board_status_.catalogs[entry.report];
			entry.position = position;
			report.weight = signed_id;
			report.hidden = signed_id < 0;
			report.mapping = use_legacy ? "Legacy ordinal" : "Manifest ordinal";
			if (weight.is_array() && !weight[1].as_string().empty()) report.title = weight[1].as_string();
		}
		std::stable_sort(catalogs.begin(), catalogs.end(), [](const auto &a, const auto &b) {
			return a.position < b.position;
		});
	}

	for (size_t i = 0; i < catalogs.size(); i++) {
		const BoardCatalog &entry = catalogs[i];
		auto &report = board_status_.catalogs[entry.report];
		report.order = i + 1;
		report.unmatched = report.weight == 0;
		if (report.unmatched) report.mapping = hold ? "Mapping withheld" : "Manifest default";
		if (hold || report.hidden) continue;
		report.visible = true;
		if (entry.url.empty()) {
			report.failed = true;
			continue;
		}
		BoardRow row;
		row.url = entry.url;
		row.title = report.title;
		row.revision = board_rev;
		row.status_index = entry.report;
		board_.push_back(std::move(row));
	}
	if (!demo_ && weights == &live && (current_complete || legacy_complete)) {
		const auto time = platform::unix_time();
		Json cache = Json::object();
		cache.set("profile", user_["_id"]).set("time", time).set("weights", live).set("inventory", inventory);
		board_cache_ = cache;
		board_status_.last_success = time;
		if (!save_file(board_cache_path(), cache.dump())) reason = "Live preferences applied. Could not save catalog cache.";
	}
	board_status_.message = reason.empty() ? "Board preferences applied" : reason;
	if (duplicates > 0) board_status_.message += " | Duplicate manifest rows ignored: " + std::to_string(duplicates);
	board_error_ = demo_ ? "" : reason;
	int hidden = 0;
	for (const CatalogStatus &c : board_status_.catalogs) hidden += c.hidden ? 1 : 0;
	// Which response actually supplied order/names/visibility, without ids or
	// URLs: server = the profile's catalogWeights, cache = the last verified
	// copy, manifest = add-on defaults. server_shape separates a server that
	// returned nothing (missing/empty) from a malformed answer.
	board_status_.weights_origin = weights == &live ? "server" : weights == &saved ? "cache" : "manifest";
	board_status_.server_weights = live.is_array() ? (live.elements().empty() ? "empty" : "array")
			: live.is_null() ? "missing" : "invalid";
	platform::log("board: profile %s rev %d catalogues %zu rows %zu hidden %d source %s weights %s server %s",
			profile_fingerprint(user_["_id"].as_string()).c_str(), board_rev, board_status_.catalogs.size(), board_.size(),
			hidden, board_status_.source.c_str(), board_status_.weights_origin.c_str(), board_status_.server_weights.c_str());
	diagnostics::record(diagnostics::Event::Board, static_cast<int>(catalogs.size()),
			static_cast<int>(board_.size()), static_cast<int>(board_status_.invalid_weights));
	if (!hold) fetch_board_rows();
}

bool Stremio::clear_catalog_cache() {
	std::string existing;
	const std::string path = board_cache_path();
	if (platform::read_file(path, existing) && !platform::remove_file(path)) return false;
	platform::remove_file(path + ".tmp");
	board_cache_ = Json();
	board_.clear();
	board_generation_++;
	next_board_row_ = 0;
	board_rev++;
	board_status_ = BoardSyncStatus();
	board_status_.source = "Fallback";
	board_status_.message = board_error_ = "Catalog cache cleared. Refresh to load account preferences.";
	return true;
}

bool Stremio::export_diagnostics() const {
	std::string out = "Prism " APP_VERSION "\n";
	out += "Board source: " + board_status_.source + "\nBoard result: " + board_status_.message + "\n";
	out += "Board weights: " + board_status_.weights_origin + " | Server weights: " + board_status_.server_weights + "\n";
	out += "Last complete live sync (UTC epoch): " + std::to_string(board_status_.last_success) + "\n";
	out += "Installed add-ons: " + std::to_string(board_status_.installed_addons) +
			" | Invalid weights: " + std::to_string(board_status_.invalid_weights) + "\n";
	out += "Rows: inventory index, signed weight, configured order, visible, hidden, unmatched, failed\n";
	for (size_t i = 0; i < board_status_.catalogs.size(); ++i) {
		const auto &entry = board_status_.catalogs[i];
		out += std::to_string(i + 1) + " " + std::to_string(entry.weight) + " " +
				std::to_string(entry.order) + " " + std::to_string(entry.visible) + " " +
				std::to_string(entry.hidden) + " " + std::to_string(entry.unmatched) + " " + std::to_string(entry.failed) + "\n";
	}
	out += "Events (UTC epoch, event, three numeric fields)\n" + diagnostics::snapshot();
	return save_file(platform::data_dir() + "diagnostics.txt", out);
}

void Stremio::suspend_catalogs(bool suspend) {
	catalogs_suspended_ = suspend;
	if (!suspend) fetch_board_rows();
}

void Stremio::fetch_board_rows() {
	if (catalogs_suspended_ || player_active_) return;
	const int generation = board_generation_;
	while (board_requests_ < BOARD_REQUESTS && next_board_row_ < board_.size()) {
		const size_t index = next_board_row_++;
		board_requests_++;
		http::get(board_[index].url, [this, generation, index](http::Response &res) {
			board_requests_--;
			if (generation == board_generation_) {
				BoardRow &row = board_[index];
				row.loading = false;
				if (auto items = std::static_pointer_cast<std::vector<MetaItem>>(res.payload)) {
					row.items = std::move(*items);
				} else {
					row.error = res.error;
					board_status_.catalogs[row.status_index].failed = true;
				}
				row.revision = ++board_rev;
			}
			fetch_board_rows();
		}, [](http::Response &res) {
			if (!res.ok()) {
				if (res.error.empty()) res.error = "HTTP " + std::to_string(res.status);
				return;
			}
			parse_on_worker(res);
			if (!res.error.empty()) return;
			auto items = std::make_shared<std::vector<MetaItem>>();
			if (metas_from_response(*std::static_pointer_cast<Json>(res.payload), *items, BOARD_ROW_SIZE)) {
				res.payload = std::move(items);
			} else {
				res.payload.reset();
				res.error = "Unexpected catalog response";
			}
		});
	}
}

void Stremio::fetch_rows(std::vector<BoardRow> &rows, int &rev, std::function<bool()> current) {
	for (size_t i = 0; i < rows.size(); i++) {
		fetch_json(rows[i].url, [&rows, &rev, current, i](bool ok, const Json &json, const std::string &error) {
			if (!current() || i >= rows.size()) return;
			BoardRow &row = rows[i];
			row.loading = false;
			std::vector<MetaItem> metas;
			if (ok && metas_from_response(json, metas)) {
				if (metas.size() > BOARD_ROW_SIZE) metas.resize(BOARD_ROW_SIZE);
				row.items = std::move(metas);
			} else {
				row.error = ok ? "unexpected catalog response" : error;
			}
			rev++;
		});
	}
}

// --- Search (models/catalogs_with_extra.rs) ---------------------------------------------

void Stremio::search(const std::string &query) {
	search_query_ = query;
	search_.clear();
	const int gen = ++search_gen_;
	search_rev++;
	if (query.empty()) return;
	for (const Addon &addon : addons_) {
		for (const Catalog &cat : addon.catalogs) {
			if (!cat.are_extra_names_supported({ "search" })) continue;
			const std::string url = addon.resource_url("catalog", cat.type, cat.id, { { "search", query } });
			if (url.empty()) continue;
			BoardRow row;
			// Search rows are grouped by the add-on that answered, not by that
			// add-on's catalog name (which reads like a Home board row).
			row.title = addon.name.empty() ? "Search results" : addon.name;
			if (!cat.type.empty()) row.title += "  \xC2\xB7  " + capitalize(cat.type);
			row.url = url;
			search_.push_back(row);
		}
	}
	fetch_rows(search_, search_rev, [this, gen] { return gen == search_gen_; });
}

// --- Discover (models/catalog_with_filters.rs) ------------------------------------------

namespace {

const size_t DISCOVER_MAX_ITEMS = 1000;

// Discover can show a catalog when each extra it requires has options to
// pick from (stremio-core: the catalog supports its default required extra).
bool discoverable(const Addon &addon, const Catalog &cat) {
	for (const ExtraProp &e : cat.extra) {
		if (e.is_required && e.options.empty()) return false;
	}
	return !addon.resource_url("catalog", cat.type, cat.id).empty();
}

// The extra offered as Discover's filter row: the first one with options.
const ExtraProp *discover_filter(const Catalog &cat) {
	for (const ExtraProp &e : cat.extra) {
		if (!e.options.empty()) return &e;
	}
	return nullptr;
}

} // namespace

void Stremio::discover_open() {
	if (discover_opened_) return;
	discover_opened_ = true;
	discover_rebuild();
}

std::string Stremio::discover_catalog_key() const {
	if (discover_.catalog >= (int)discover_sources_.size()) return "";
	const auto &src = discover_sources_[discover_.catalog];
	if (src.first >= addons_.size() || src.second >= addons_[src.first].catalogs.size()) return "";
	const Addon &addon = addons_[src.first];
	const Catalog &cat = addon.catalogs[src.second];
	return addon.transport_url + " " + cat.type + " " + cat.id;
}

// The type's catalogs (the one matching `catalog_key` selected, if any) and
// the selected catalog's filter options.
void Stremio::discover_lists(const std::string &catalog_key) {
	Discover &d = discover_;
	discover_sources_.clear();
	std::vector<std::string> names;
	for (size_t a = 0; a < addons_.size(); a++) {
		for (size_t c = 0; c < addons_[a].catalogs.size(); c++) {
			const Catalog &cat = addons_[a].catalogs[c];
			if (cat.type != d.type || !discoverable(addons_[a], cat)) continue;
			discover_sources_.push_back({ a, c });
			names.push_back(cat.name.empty() ? cat.id : cat.name);
		}
	}
	// Two add-ons' "Popular": name the add-on.
	d.catalogs.clear();
	for (size_t i = 0; i < names.size(); i++) {
		const bool shared = std::count(names.begin(), names.end(), names[i]) > 1;
		d.catalogs.push_back(shared ? names[i] + " (" + addons_[discover_sources_[i].first].name + ")" : names[i]);
	}
	d.catalog = std::clamp(d.catalog, 0, std::max(0, (int)d.catalogs.size() - 1));
	for (int i = 0; i < (int)discover_sources_.size(); i++) {
		const Addon &addon = addons_[discover_sources_[i].first];
		const Catalog &cat = addon.catalogs[discover_sources_[i].second];
		if (addon.transport_url + " " + cat.type + " " + cat.id == catalog_key) d.catalog = i;
	}

	// "All" (unless the filter is required), then the options.
	d.filter_options.clear();
	if (!discover_sources_.empty()) {
		const Catalog &cat = addons_[discover_sources_[d.catalog].first].catalogs[discover_sources_[d.catalog].second];
		if (const ExtraProp *f = discover_filter(cat)) {
			if (!f->is_required) d.filter_options.push_back("");
			d.filter_options.insert(d.filter_options.end(), f->options.begin(), f->options.end());
		}
	}
	if (std::find(d.filter_options.begin(), d.filter_options.end(), d.filter) == d.filter_options.end()) {
		d.filter = d.filter_options.empty() ? "" : d.filter_options[0];
	}
}

// After an add-on sync: the lists again, reloading only if the selected
// catalog or filter is gone.
void Stremio::discover_rebuild() {
	if (!discover_opened_) return;
	Discover &d = discover_;
	const std::string key = discover_catalog_key(), filter = d.filter;
	d.types.clear();
	for (const Addon &addon : addons_) {
		for (const Catalog &cat : addon.catalogs) {
			if (discoverable(addon, cat) && std::find(d.types.begin(), d.types.end(), cat.type) == d.types.end()) {
				d.types.push_back(cat.type);
			}
		}
	}
	sort_types(d.types);
	if (std::find(d.types.begin(), d.types.end(), d.type) == d.types.end()) {
		d.type = d.types.empty() ? "" : d.types[0];
	}
	discover_lists(key);
	if (discover_catalog_key() != key || d.filter != filter || (d.items.empty() && !d.loading)) {
		d.items.clear();
		discover_fetch(false);
	}
	discover_rev++;
}

void Stremio::discover_select(const std::string &type, int catalog, const std::string &filter) {
	Discover &d = discover_;
	d.type = type;
	d.catalog = catalog;
	d.filter = filter;
	discover_lists("");
	d.items.clear();
	discover_fetch(false);
}

void Stremio::discover_load_more() {
	if (!discover_.loading && discover_.has_more) discover_fetch(true);
}

void Stremio::discover_fetch(bool next_page) {
	Discover &d = discover_;
	const int gen = ++discover_gen_, session = gen_;
	d.error.clear();
	d.has_more = false;
	d.loading = false;
	discover_rev++;
	const std::string key = discover_catalog_key();
	if (key.empty()) return; // no catalogs (yet)
	const Addon &addon = addons_[discover_sources_[d.catalog].first];
	const Catalog &cat = addon.catalogs[discover_sources_[d.catalog].second];
	const ExtraProp *filter = discover_filter(cat);
	std::vector<std::pair<std::string, std::string>> extra;
	for (const ExtraProp &e : cat.extra) {
		if (filter && e.name == filter->name) {
			if (!d.filter.empty()) extra.push_back({ e.name, d.filter });
		} else if (e.is_required) {
			extra.push_back({ e.name, e.options[0] });
		}
	}
	if (next_page) extra.push_back({ "skip", std::to_string(d.items.size()) });
	const bool pages = cat.extra_prop("skip") != nullptr;
	d.loading = true;
	fetch_json(addon.resource_url("catalog", cat.type, cat.id, extra),
			[this, gen, session, pages](bool ok, const Json &json, const std::string &error) {
				if (gen != discover_gen_ || session != gen_) return;
				Discover &d = discover_;
				d.loading = false;
				std::vector<MetaItem> metas;
				if (ok && metas_from_response(json, metas)) {
					size_t added = 0;
					for (MetaItem &m : metas) { // pages can repeat titles
						if (d.items.size() >= DISCOVER_MAX_ITEMS) break;
						if (std::any_of(d.items.begin(), d.items.end(), [&](const MetaItem &i) { return i.id == m.id; })) continue;
						d.items.push_back(std::move(m));
						added++;
					}
					d.has_more = pages && added > 0 && d.items.size() < DISCOVER_MAX_ITEMS;
				} else {
					d.error = ok ? "unexpected catalog response" : error;
				}
				discover_rev++;
			});
}

// --- Meta details & streams (models/meta_details.rs) -----------------------------------

const LibraryItem *Stremio::library_item(const std::string &id) const {
	auto it = library_.find(id);
	return it == library_.end() ? nullptr : &it->second;
}

std::vector<const LibraryItem *> Stremio::library(const std::string &type, LibrarySort sort) const {
	std::vector<const LibraryItem *> items;
	for (const auto &kv : library_) {
		if (!kv.second.removed && (type.empty() || kv.second.type == type)) items.push_back(&kv.second);
	}
	auto lower = [](std::string s) {
		for (char &c : s) c = (char)tolower((unsigned char)c);
		return s;
	};
	std::map<const LibraryItem *, std::string> names; // sort keys, lowercased once
	for (const LibraryItem *item : items) names[item] = lower(item->name);
	std::stable_sort(items.begin(), items.end(), [&](const LibraryItem *a, const LibraryItem *b) {
		switch (sort) {
		case LibrarySort::LAST_WATCHED:
			if (a->last_watched != b->last_watched) return a->last_watched > b->last_watched;
			break;
		case LibrarySort::TIMES_WATCHED:
			if (a->times_watched != b->times_watched) return a->times_watched > b->times_watched;
			break;
		case LibrarySort::NAME:
			break;
		}
		return names[a] < names[b];
	});
	return items;
}

std::vector<std::string> Stremio::library_types() const {
	std::vector<std::string> types;
	for (const auto &kv : library_) {
		const LibraryItem &item = kv.second;
		if (!item.removed && !item.type.empty() && std::find(types.begin(), types.end(), item.type) == types.end()) {
			types.push_back(item.type);
		}
	}
	sort_types(types);
	return types;
}

bool Stremio::in_library(const std::string &id) const {
	const LibraryItem *item = library_item(id);
	return item && !item->removed;
}

void Stremio::add_to_library(const MetaItem &meta) {
	LibraryItem item;
	if (const LibraryItem *existing = library_item(meta.id)) { // LibraryItem::from((meta, item)): keeps the state
		item = *existing;
		if (!meta.name.empty()) item.name = meta.name;
		if (!meta.type.empty()) item.type = meta.type;
		if (!meta.poster.empty()) item.poster = meta.poster;
	} else {
		item = LibraryItem::from_meta(meta, platform::unix_time());
	}
	item.removed = false;
	item.temp = false;
	push_library_item(item);
}

void Stremio::remove_from_library(const std::string &id) {
	const LibraryItem *existing = library_item(id);
	if (!existing || existing->removed) return;
	LibraryItem item = *existing;
	item.removed = true;
	push_library_item(item);
}

void Stremio::fetch_certifications() {
	// Prewarm these ratings even before a profile has an age limit: enabling
	// Kids Mode later must not leave unrated titles hidden until another
	// library sync. The per-session request set bounds the work either way.
	if (demo_ || addons_.empty()) return;
	// Bound the work per sync: a large library must not turn one refresh into
	// hundreds of metadata requests. Each id is asked about once per session.
	constexpr size_t MAX_PER_SYNC = 24;
	std::vector<std::pair<std::string, std::string>> need; // id, type
	for (const auto &kv : library_) {
		const LibraryItem &item = kv.second;
		if (item.removed || !item.certification.empty()) continue;
		if (certification_requests_.insert(item.id).second) need.push_back({ item.id, item.type });
		if (need.size() >= MAX_PER_SYNC) break;
	}
	const int gen = gen_;
	for (const auto &entry : need) {
		const std::string &id = entry.first;
		const std::string &type = entry.second;
		request_meta(type, id, [this, gen, id](bool ok, const MetaItem &meta, const std::string &) {
			if (gen != gen_) return;
			auto it = library_.find(id);
			if (it == library_.end()) return;
			std::string certification = meta.certification;
			if (certification.empty()) certification = access_policy::cached_certification(id);
			if (!ok) {
				// A transport failure may be transient; allow the next sync to retry.
				certification_requests_.erase(id);
				return;
			}
			if (certification.empty()) {
				// No certification is the answer, not a failure: remember the
				// negative so every refresh does not ask again. The item stays
				// unknown and a restricted profile keeps failing closed on it.
				return;
			}
			access_policy::remember_certification(id, certification);
			if (it->second.certification == certification) return;
			it->second.certification = certification;
			library_rev++;
		});
	}
}

void Stremio::request_meta(const std::string &type, const std::string &id, MetaCallback cb) {
	auto candidates = std::make_shared<std::vector<std::string>>();
	for (const Addon &addon : addons_) {
		if (addon.is_resource_supported("meta", type, id)) {
			const std::string url = addon.resource_url("meta", type, id);
			if (!url.empty()) candidates->push_back(url);
		}
	}
	// Try add-ons in order until one answers with a meta. The function holds
	// only a weak reference to itself; each pending request keeps it alive
	// until its reply arrives, so there is no reference cycle.
	auto attempt = std::make_shared<std::function<void(size_t, std::string)>>();
	std::weak_ptr<std::function<void(size_t, std::string)>> weak = attempt;
	const int gen = gen_;
	*attempt = [this, candidates, weak, cb, gen](size_t i, std::string last_error) {
		if (i >= candidates->size()) {
			cb(false, MetaItem(), last_error.empty() ? "No add-on can show details for this title" : last_error);
			return;
		}
		fetch_json((*candidates)[i], [this, candidates, weak, cb, gen, i, keeper = weak.lock()](bool ok, const Json &json,
					const std::string &error) {
			if (gen != gen_) return;
			if (ok && json["meta"].is_object()) {
				const MetaItem meta = MetaItem::from_json(json["meta"]);
				// File this answer by id: a title whose own add-on has no poster
				// can then use what another add-on said about the same id.
				artwork::remember(artwork::Item{ meta.id, meta.type, meta.name, meta.poster_images(),
						meta.landscape_images(), meta.logo_images() });
				cb(true, meta, "");
			} else if (keeper) {
				(*keeper)(i + 1, ok ? "unexpected meta response" : error);
			}
		});
	};
	(*attempt)(0, "");
}

void Stremio::request_streams(const std::string &type, const std::string &video_id, StreamsCallback on_addon,
		std::function<void()> on_done) {
	std::vector<const Addon *> pending;
	for (const Addon &addon : addons_) {
		if (addon.is_resource_supported("stream", type, video_id) && !addon.resource_url("stream", type, video_id).empty()) {
			pending.push_back(&addon);
		}
	}
	if (pending.empty()) {
		on_done();
		return;
	}
	auto remaining = std::make_shared<int>((int)pending.size());
	const int gen = gen_;
	for (const Addon *addon : pending) {
		const std::string name = addon->name;
		fetch_json(addon->resource_url("stream", type, video_id), [this, gen, name, remaining, on_addon, on_done](bool ok, const Json &json, const std::string &error) {
			if (gen != gen_) return;
			std::vector<StreamItem> streams;
			std::string err = error;
			if (ok && json["streams"].is_array()) {
				for (const Json &st : json["streams"].elements()) {
					if (st.is_object()) streams.push_back(StreamItem::from_json(st, name));
				}
			} else if (ok) {
				err = "unexpected streams response";
			}
			int direct = 0, with_headers = 0;
			for (const auto &stream : streams) {
				direct += stream.source == StreamItem::URL;
				with_headers += !stream.request_headers.empty();
			}
			diagnostics::record(diagnostics::Event::StreamResult, static_cast<int>(streams.size()), direct, with_headers);
			on_addon(name, streams, err);
			if (--*remaining == 0) on_done();
		}, true);
	}
}

void Stremio::request_subtitles(const std::string &type, const std::string &video_id, const StreamItem *stream,
		SubtitlesCallback on_addon) {
	std::vector<std::pair<std::string, std::string>> extra;
	if (stream) {
		if (!stream->filename.empty()) extra.push_back({ "filename", stream->filename });
		if (stream->video_size > 0) extra.push_back({ "videoSize", std::to_string(stream->video_size) });
		if (!stream->video_hash.empty()) extra.push_back({ "videoHash", stream->video_hash });
	}
	const int gen = gen_;
	for (const Addon &addon : addons_) {
		if (!addon.is_resource_supported("subtitles", type, video_id)) continue;
		const std::string url = addon.resource_url("subtitles", type, video_id, extra);
		if (url.empty()) continue;
		const std::string name = addon.name;
		fetch_json(url, [this, gen, name, on_addon](bool ok, const Json &json, const std::string &) {
			if (gen != gen_ || !ok || !json["subtitles"].is_array()) return;
			std::vector<SubtitleItem> subs;
			for (const Json &j : json["subtitles"].elements()) {
				if (j.is_object() && j["url"].is_string()) subs.push_back(SubtitleItem::from_json(j, name));
			}
			on_addon(subs);
		});
	}
}

// --- Player session: library parts of models/player.rs ----------------------------------

namespace {
const double PUSH_TO_LIBRARY_EVERY_SECONDS = 90.0; // PUSH_TO_LIBRARY_EVERY
const double WATCHED_THRESHOLD_COEF = 0.7;
const double CREDITS_THRESHOLD_COEF = 0.9;
} // namespace

int64_t Stremio::player_start(const std::string &meta_id, const std::string &video_id, const MetaItem *meta) {
	const LibraryItem *existing = library_item(meta_id);
	if (existing) {
		player_item_ = *existing;
	} else if (meta) {
		player_item_ = LibraryItem::from_meta(*meta, platform::unix_time());
	} else {
		player_active_ = false;
		return 0;
	}
	player_active_ = true;
	player_video_id_ = video_id;
	player_has_meta_ = meta != nullptr;
	if (meta) player_meta_ = *meta;
	player_last_push_ = platform::now();
	return (player_item_.video_id == video_id && player_item_.time_offset > 0) ? player_item_.time_offset : 0;
}

// ActionPlayer::TimeChanged
void Stremio::player_time_changed(int64_t time_ms, int64_t duration_ms) {
	if (!player_active_) return;
	LibraryItem &item = player_item_;
	const std::string video_id = item.is_live() ? item.id : player_video_id_;
	item.last_watched = platform::unix_time();
	if (item.video_id != video_id) {
		// A different video (e.g. the next episode) restarts the per-video counters.
		item.video_id = video_id;
		item.overall_time_watched += item.time_watched;
		item.time_watched = 0;
		item.flagged_watched = 0;
	} else {
		const int64_t watched = std::max<int64_t>(0, time_ms - item.time_offset);
		item.time_watched += watched;
		item.overall_time_watched += watched;
	}
	if (time_ms > item.time_offset) {
		item.time_offset = time_ms;
		item.duration = duration_ms;
	}
	if (!item.is_live() && item.flagged_watched == 0 && item.duration > 0 &&
			item.time_watched > item.duration * WATCHED_THRESHOLD_COEF) {
		item.flagged_watched = 1;
		item.times_watched++;
	}
	if (item.temp && item.times_watched == 0) item.removed = true;
	if (item.removed) item.temp = true;
	player_push_throttled();
}

// ActionPlayer::Seek: moves the offset but doesn't count as watching.
void Stremio::player_seeked(int64_t time_ms, int64_t duration_ms) {
	if (!player_active_) return;
	player_item_.last_watched = platform::unix_time();
	player_item_.time_offset = time_ms;
	player_item_.duration = duration_ms;
	player_push_throttled();
}

// Action::Unload: final state, including moving past the credits to the next
// episode (item_state_update), always pushed.
void Stremio::player_stop() {
	if (!player_active_) return;
	LibraryItem &item = player_item_;
	if (item.is_live()) {
		item.time_offset = 0;
		item.video_id = item.id;
	} else if (item.duration > 0 && item.time_offset > item.duration * CREDITS_THRESHOLD_COEF) {
		item.time_offset = 0;
		const Video *next = player_has_meta_ ? player_meta_.next_video(player_video_id_, platform::unix_time()) : nullptr;
		if (next) { // LibraryItem::advance_to_video
			item.video_id = next->id;
			item.overall_time_watched += item.time_watched;
			item.time_watched = 0;
			item.flagged_watched = 0;
			item.time_offset = 1;
		}
	}
	push_library_item(item);
	player_active_ = false;
	fetch_board_rows();
}

void Stremio::player_push_throttled() {
	if (platform::now() - player_last_push_ >= PUSH_TO_LIBRARY_EVERY_SECONDS) {
		player_last_push_ = platform::now();
		push_library_item(player_item_);
	}
}

// Internal::UpdateLibraryItem + push_items_to_api (DatastoreCommand::Put).
void Stremio::push_library_item(LibraryItem item) {
	item.mtime = platform::unix_time();
	library_[item.id] = item;
	library_rev++;
	if (demo_ || !logged_in()) return; // demo mode never writes to an account
	Json changes = Json::array();
	changes.push(item.to_json());
	Json body = Json::object();
	body.set("authKey", auth_key_).set("collection", LIBRARY_COLLECTION).set("changes", changes);
	call_api("datastorePut", body, [](bool ok, const Json &, const std::string &error) {
		if (!ok) platform::log("couldn't save watch progress: %s", error.c_str());
	});
}
