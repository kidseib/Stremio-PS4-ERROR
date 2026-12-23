#include "jellyfin.h"
#include "../video/playback_limits.h"
#include "plex.h"

#include "../net/urls.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <memory>

namespace jellyfin {

// Defined with the other error helpers below; the request plumbing above uses
// it to tell a refused session from a wrong password.
std::string request_error_for(const http::Response &response, const std::string &fallback);

namespace {

std::string format(const char *fmt, ...) {
	char buffer[512];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);
	return buffer;
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
	y -= m <= 2;
	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = (unsigned)(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int64_t)doe - 719468;
}

std::string ticks_to_mmss(int64_t ticks) {
	const int64_t seconds = ticks / 10000000;
	return format("%lld:%02lld", (long long)(seconds / 60), (long long)(seconds % 60));
}

// A value safe to place inside the MediaBrowser scheme's quoted fields: no
// quote can end the value early and no CR/LF can split the header.
std::string quoted(const std::string &value) {
	std::string out;
	out.reserve(value.size());
	for (char c : value) {
		if (c == '"' || c == '\\' || c == '\r' || c == '\n') continue;
		out += c;
	}
	return out;
}

// The request path without its query string, for one safe log line.

std::string path_for_log(const std::string &path) {
	const size_t query = path.find('?');
	return query == std::string::npos ? path : path.substr(0, query);
}

// DirectStream changes the container but can still carry the original AV1 video.
std::string folded(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
}

bool has_av1_video(const Json &source) {
        for (const Json &stream : source["MediaStreams"].elements()) {
                if (stream["Type"].as_string() != "Video" || stream["IsExternal"].as_bool() ||
                                stream["IsAttachedPic"].as_bool()) continue;
                const std::string codec = folded(stream["Codec"].as_string());
                if (codec == "av1" || codec == "av01") return true;
        }
        return false;
}

// The first real video stream: not an external file, not cover art.
bool first_video_stream(const Json &source, std::string &codec, int &height, int &width) {
        for (const Json &stream : source["MediaStreams"].elements()) {
                if (stream["Type"].as_string() != "Video" || stream["IsExternal"].as_bool() ||
                                stream["IsAttachedPic"].as_bool()) continue;
                codec = folded(stream["Codec"].as_string());
                height = (int)stream["Height"].as_int(0);
                width = (int)stream["Width"].as_int(0);
                return true;
        }
        return false;
}

// Some servers put BitRate on the source, others only on its streams. A zero
// stays unknown; it is never treated as "small enough".
int64_t source_bitrate(const Json &source) {
        int64_t total = source["BitRate"].as_int(0);
        if (total > 0) return total;
        for (const Json &stream : source["MediaStreams"].elements()) {
                if (stream["IsExternal"].as_bool() || stream["IsAttachedPic"].as_bool()) continue;
                const int64_t rate = stream["BitRate"].as_int(0);
                if (rate > 0) total += rate;
        }
        return total;
}

// The default audio stream when the server names one, otherwise the first
// non-external audio stream. An attached commentary track is never chosen.
bool first_audio_stream(const Json &source, std::string &codec, int &channels) {
        const int64_t preferred = source["DefaultAudioStreamIndex"].as_int(-1);
        const Json *fallback = nullptr;
        for (const Json &stream : source["MediaStreams"].elements()) {
                if (stream["Type"].as_string() != "Audio" || stream["IsExternal"].as_bool()) continue;
                if (preferred >= 0 && stream["Index"].is_number() && stream["Index"].as_int(-1) == preferred) {
                        codec = folded(stream["Codec"].as_string());
                        channels = (int)stream["Channels"].as_int(0);
                        return true;
                }
                if (!fallback) fallback = &stream;
        }
        if (!fallback) return false;
        codec = folded((*fallback)["Codec"].as_string());
        channels = (int)(*fallback)["Channels"].as_int(0);
        return true;
}

// Reads one item from the API's JSON shape.
Item item_from(const Json &j) {
	Item item;
	item.id = j["Id"].as_string();
	item.name = j["Name"].as_string();
	item.type = j["Type"].as_string();
	item.overview = j["Overview"].as_string();
	item.official_rating = j["OfficialRating"].as_string();
	item.library_id = j["ParentId"].as_string();
	item.series_id = j["SeriesId"].as_string();
	item.series_name = j["SeriesName"].as_string();
	item.imdb_id = j["ProviderIds"]["Imdb"].as_string();
	item.tmdb_id = j["ProviderIds"]["Tmdb"].as_string();
	item.tvdb_id = j["ProviderIds"]["Tvdb"].as_string();
	item.series_imdb_id = j["SeriesProviderIds"]["Imdb"].as_string();
	item.series_tmdb_id = j["SeriesProviderIds"]["Tmdb"].as_string();
	item.series_tvdb_id = j["SeriesProviderIds"]["Tvdb"].as_string();
	item.year = (int)j["ProductionYear"].as_int(0);
	item.date_created = parse_created(j["DateCreated"].as_string());
	item.season = j["ParentIndexNumber"].is_number() ? (int)j["ParentIndexNumber"].as_int() : -1;
	item.episode = j["IndexNumber"].is_number() ? (int)j["IndexNumber"].as_int() : -1;
	item.runtime_ticks = j["RunTimeTicks"].as_int(0);
	item.image_tag = j["ImageTags"]["Primary"].as_string();
	if (j["BackdropImageTags"].is_array() && j["BackdropImageTags"].size() > 0) {
		item.backdrop_tag = j["BackdropImageTags"][(size_t)0].as_string();
	}
	const Json &user = j["UserData"];
	item.position_ticks = user["PlaybackPositionTicks"].as_int(0);
	item.played = user["Played"].as_bool(false);
	return item;
}

// A connection address saved before normalization (or written by hand) may end
// in a slash; every Jellyfin route already starts with one.
std::string server_base(const std::string &base_url) {
	std::string out = base_url;
	while (out.size() > 7 && out.back() == '/') out.pop_back();
	return out;
}

void send_once(const Connection &c, const std::string &method, const std::string &path, const std::string &body,
		const std::function<void(bool, const http::Response &, const std::string &)> &done,
		const std::string &logged_path, double started, std::shared_ptr<int> attempt);

void finish_request(const std::function<void(bool, const http::Response &, const std::string &)> &done,
		const std::string &method, const http::Response &res, const std::string &logged_path, double started) {
	const long ms = (long)((platform::now() - started) * 1000.0 + 0.5);
	// Path, outcome and time only: no token, no query string, no body.
	const std::string outcome = res.ok() || res.error.empty() ? std::to_string(res.status) : res.error;
	platform::log("jellyfin: %s %s -> %s (%ld ms)", method.c_str(), logged_path.c_str(), outcome.c_str(), ms);
	done(res.ok(), res, res.ok() ? std::string() : request_error_for(res, "The server did not answer"));
}

void send_once(const Connection &c, const std::string &method, const std::string &path, const std::string &body,
		const std::function<void(bool, const http::Response &, const std::string &)> &done,
		const std::string &logged_path, double started, std::shared_ptr<int> attempt) {
	http::Request r;
	r.method = method;
	r.url = server_base(c.base_url) + path;
	r.headers = auth_headers(c);
	if (!body.empty()) {
		r.body = body;
		r.headers.push_back("Content-Type: application/json");
	}
	r.max_body = 16 * 1024 * 1024;
	http::send(r, [c, method, path, body, done, logged_path, started, attempt](http::Response &res) {
		// An HTTP status is the server's answer, even an error status. Only a
		// request that got no answer at all can be a transient transport fault
		// (a dropped connection, a DNS hiccup, or a socket the console woke up
		// with), and only a GET is safe to repeat on its own.
		if (!res.ok() && res.status == 0 && method == "GET" && *attempt == 0) {
			(*attempt)++;
			platform::log("jellyfin: GET %s got no answer (%s); retrying once", logged_path.c_str(),
					res.error.empty() ? "no status" : res.error.c_str());
			send_once(c, method, path, body, done, logged_path, started, attempt);
			return;
		}
		finish_request(done, method, res, logged_path, started);
	});
}

// The common request/response plumbing: one GET or POST, callback only with a
// parsed answer or a readable error. Every request carries the connection's
// Authorization header and nothing that identifies the token in the URL.
void request(const Connection &c, const std::string &method, const std::string &path, const std::string &body,
		std::function<void(bool, const http::Response &, const std::string &)> done) {
	send_once(c, method, path, body, done, path_for_log(path), platform::now(), std::make_shared<int>(0));
}

} // namespace

// --- pure helpers -----------------------------------------------------------------

int64_t parse_created(const std::string &iso) {
	int y = 0, m = 0, d = 0, h = 0, mi = 0, s = 0;
	if (sscanf(iso.c_str(), "%d-%d-%dT%d:%d:%d", &y, &m, &d, &h, &mi, &s) < 3) return 0;
	if (y < 1900 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 ||
			s < 0 || s > 60)
		return 0;
	return days_from_civil(y, (unsigned)m, (unsigned)d) * 86400 + h * 3600 + mi * 60 + s;
}

std::string login_authorization(const std::string &device_id, const std::string &version) {
	return authorization_header(device_id, version, std::string());
}

std::string authorization_header(const std::string &device_id, const std::string &version, const std::string &token) {
	std::string header = "Authorization: MediaBrowser Client=\"Prism\", Device=\"PlayStation 4\", DeviceId=\"" +
			quoted(device_id) + "\", Version=\"" + quoted(version) + "\"";
	// The token is present only after a successful sign-in. Current Jellyfin
	// reads it here; X-Emby-Token is legacy from 10.11 and off by default in 12.
	if (!token.empty()) header += ", Token=\"" + quoted(token) + "\"";
	return header;
}

std::string emby_authorization_header(const std::string &device_id, const std::string &version,
		const std::string &token) {
	std::string header = "X-Emby-Authorization: Emby Client=\"Prism\", Device=\"PlayStation 4\", DeviceId=\"" +
			quoted(device_id) + "\", Version=\"" + quoted(version) + "\"";
	if (!token.empty()) header += ", Token=\"" + quoted(token) + "\"";
	return header;
}

std::vector<std::string> auth_headers(const Connection &connection) {
	if (connection.kind == providers::Kind::PLEX) return { "X-Plex-Token: " + connection.token };
	if (connection.kind == providers::Kind::EMBY) {
		return { emby_authorization_header(connection.device_id, APP_VERSION, connection.token),
			"X-Emby-Token: " + connection.token };
	}
	return { authorization_header(connection.device_id, APP_VERSION, connection.token) };
}

const char *SESSION_REJECTED_MESSAGE = "The server rejected this session's token. Sign in again to renew it.";

bool session_rejected(const std::string &message) {
	return message == SESSION_REJECTED_MESSAGE;
}

bool parse_auth(const std::string &body, Auth &out, std::string &error) {
	error.clear();
	Json j = Json::parse(body);
	if (j.is_null() || !j.is_object()) {
		error = "The server's answer was not readable";
		return false;
	}
	out.token = j["AccessToken"].as_string();
	out.user_id = j["User"]["Id"].as_string();
	out.user_name = j["User"]["Name"].as_string();
	out.server_name = j["ServerName"].as_string();
	out.server_version = j["ServerVersion"].as_string();
	if (out.token.empty() || out.user_id.empty()) {
		error = "The server did not return a session. Check the username and password.";
		return false;
	}
	return true;
}

bool parse_views(const std::string &body, std::vector<Library> &out) {
	Json j = Json::parse(body);
	if (j.is_null() || !j["Items"].is_array()) return false;
	out.clear();
	for (const Json &v : j["Items"].elements()) {
		Library lib;
		lib.id = v["Id"].as_string();
		lib.name = v["Name"].as_string();
		lib.type = v["CollectionType"].as_string();
		// A mixed Movies+Shows library has no CollectionType. It is the library
		// type a household is most likely to create, and 1.6.3 dropped it here,
		// so a server appeared to have only its first category.
		if (lib.type.empty() && !lib.name.empty()) lib.type = "mixed";
		if (lib.id.empty() || lib.type == "playlists") continue; // folders of folders
		out.push_back(std::move(lib));
	}
	return true;
}

bool parse_items(const std::string &body, std::vector<Item> &out) {
	Json j = Json::parse(body);
	if (j.is_null() || !j["Items"].is_array()) return false;
	out.clear();
	for (const Json &v : j["Items"].elements()) {
		Item item = item_from(v);
		if (!item.id.empty()) out.push_back(std::move(item));
	}
	return true;
}

bool parse_item(const std::string &body, Item &out) {
	Json j = Json::parse(body);
	if (j.is_null() || !j.is_object() || j["Id"].as_string().empty()) return false;
	out = item_from(j);
	return true;
}

bool parse_playback(const std::string &body, std::vector<MediaSource> &out) {
	Json j = Json::parse(body);
	if (j.is_null() || !j["MediaSources"].is_array()) return false;
	out.clear();
	for (const Json &s : j["MediaSources"].elements()) {
		MediaSource m;
		m.id = s["Id"].as_string();
		m.name = s["Name"].as_string();
		m.container = s["Container"].as_string();
		m.direct_url = s["DirectStreamUrl"].as_string();
		m.transcoding_url = s["TranscodingUrl"].as_string();
		m.bitrate = source_bitrate(s);
		m.runtime_ticks = s["RunTimeTicks"].as_int(0);
		m.supports_direct_play = s["SupportsDirectPlay"].as_bool(false);
		m.supports_direct_stream = s["SupportsDirectStream"].as_bool(false);
		first_video_stream(s, m.video_codec, m.height, m.width);
		first_audio_stream(s, m.audio_codec, m.audio_channels);
		// DirectPlay is untouched bytes; DirectStream is the server remuxing the
		// container/protocol (still ordinary HTTP bytes, still seekable). A
		// Transcode URL is HLS, which the byte reader cannot read, so it is
		// labelled honestly rather than treated as a playable route.
		if (has_av1_video(s) && !av1_decode_available()) {
			m.play_method = "UnsupportedAV1";
			m.direct_url.clear();
			m.supports_direct_play = false;
			m.supports_direct_stream = false;
		} else if (m.supports_direct_play) m.play_method = "DirectPlay";
		else if (m.supports_direct_stream) m.play_method = "DirectStream";
		else m.play_method = "Transcode";
		if (m.play_method == "Transcode") m.direct_url.clear();
		// A source is only usable when it says how to reach the bytes.
		out.push_back(std::move(m));
	}
	return true;
}

std::string views_path(const std::string &user_id) { return "/Users/" + user_id + "/Views"; }

std::string items_path_typed(const std::string &user_id, const std::string &library_id, int start, int limit,
		const std::string &item_type) {
	return "/Users/" + user_id + "/Items?Recursive=true&IncludeItemTypes=" +
			(item_type == "Movie" || item_type == "Series" ? item_type : std::string("Movie,Series")) +
			"&Fields=ProductionYear,Overview,OfficialRating,DateCreated,"
			"RunTimeTicks,PrimaryImageAspectRatio,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&"
			"ImageTypeLimit=2&EnableImageTypes=Primary,Backdrop&CollapseBoxSetItems=false&SortBy=SortName&SortOrder=Ascending&StartIndex=" +
			std::to_string(std::max(0, start)) + "&Limit=" + std::to_string(std::max(1, limit)) +
			(library_id.empty() ? std::string() : "&ParentId=" + library_id);
}

std::string items_path(const std::string &user_id, const std::string &library_id, int start, int limit) {
	return items_path_typed(user_id, library_id, start, limit, std::string());
}

std::string latest_path(const std::string &user_id, const std::string &library_id, int limit) {
	return latest_path(user_id, library_id, 0, limit);
}

std::string latest_path(const std::string &user_id, const std::string &library_id, int start, int limit) {
	return "/Users/" + user_id + "/Items?Recursive=true&IncludeItemTypes=Movie,Series&Fields=ProductionYear,Overview,OfficialRating,DateCreated,"
			"RunTimeTicks,PrimaryImageAspectRatio,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&"
			"ImageTypeLimit=2&EnableImageTypes=Primary,Backdrop&CollapseBoxSetItems=false&SortBy=DateCreated&SortOrder=Descending" +
			(library_id.empty() ? std::string() : "&ParentId=" + library_id) +
			"&StartIndex=" + std::to_string(std::max(0, start)) +
			"&Limit=" + std::to_string(std::max(1, limit));
}

std::string resume_path(const std::string &user_id, int limit) {
	return "/Users/" + user_id + "/Items/Resume?MediaTypes=Video&Fields=ProductionYear,Overview,OfficialRating,"
			"RunTimeTicks,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&ImageTypeLimit=2&"
			"EnableImageTypes=Primary,Backdrop&Limit=" + std::to_string(std::max(1, limit));
}

std::string episodes_path(const std::string &user_id, const std::string &series_id) {
	return "/Shows/" + series_id + "/Episodes?UserId=" + user_id +
			"&Fields=ProductionYear,Overview,OfficialRating,RunTimeTicks,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&"
			"EnableImageTypes=Primary,Backdrop&SortBy=ParentIndexNumber,IndexNumber&SortOrder=Ascending";
}

std::string item_path(const std::string &user_id, const std::string &item_id) {
	return "/Users/" + user_id + "/Items/" + item_id + "?Fields=ProductionYear,Overview,OfficialRating,RunTimeTicks,SeriesId,"
			"IndexNumber,ParentIndexNumber,ProviderIds,SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&EnableImageTypes=Primary,Backdrop";
}

std::string search_path(const std::string &user_id, const std::string &term, int limit) {
	// The first request is bounded so a query never pulls a whole library in
	// one answer; Search continues from its cursor when the owner asks for more.
	return search_page_path(user_id, term, 0, std::min(std::max(1, limit), 60));
}

std::string search_page_path(const std::string &user_id, const std::string &term, int start, int limit) {
	// Server-side SearchTerm; the same fields the grids ask for, so a result
	// card is built from the answer without a second request. The cursor is the
	// server's own StartIndex, never an offset into a locally downloaded list.
	return "/Users/" + user_id + "/Items?Recursive=true&IncludeItemTypes=Movie,Series&Fields=ProductionYear,"
			"Overview,OfficialRating,RunTimeTicks,PrimaryImageAspectRatio,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,"
			"SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&ImageTypeLimit=2&EnableImageTypes=Primary,Backdrop&CollapseBoxSetItems=false&"
			"SortBy=SortName&SortOrder=Ascending&SearchTerm=" + urls::encode_unreserved(term) +
			"&StartIndex=" + std::to_string(std::max(0, start)) +
			"&Limit=" + std::to_string(std::min(std::max(1, limit), 200));
}

std::string provider_lookup_path(const std::string &user_id, const std::string &provider, const std::string &id, int limit) {
	return "/Users/" + user_id + "/Items?Recursive=true&IncludeItemTypes=Movie,Series&Fields=ProductionYear,"
			"Overview,RunTimeTicks,PrimaryImageAspectRatio,SeriesId,IndexNumber,ParentIndexNumber,ProviderIds,"
			"SeriesProviderIds,ParentBackdropItemId,ParentBackdropImageTags&ImageTypeLimit=2&EnableImageTypes=Primary,Backdrop&CollapseBoxSetItems=false&"
			"AnyProviderIdEquals=" + urls::encode_unreserved(provider + "." + id) +
			"&Limit=" + std::to_string(std::min(std::max(1, limit), 20));
}

std::string image_path(const std::string &item_id, const std::string &tag, int max_width, bool backdrop) {
	if (plex::is_artwork_path(tag)) return tag;
	std::string path = "/Items/" + item_id + "/Images/" + (backdrop ? "Backdrop/0" : "Primary") + "?maxWidth=" +
			std::to_string(max_width) + "&quality=90";
	if (!tag.empty()) path += "&tag=" + tag;
	return path;
}

std::string artwork_url(const std::string &base_url, const std::string &item_id, const std::string &tag,
		int max_width, bool backdrop, const std::string &scope) {
	if (plex::is_artwork_path(tag)) return plex::artwork_url(base_url, tag, scope);
	std::string url = base_url + image_path(item_id, tag, max_width, backdrop);
	url += url.find('?') == std::string::npos ? "?" : "&";
	url += "prism=" + scope;
	return url;
}

std::string artwork_backdrop(const std::string &base_url, const Item &item, int max_width,
                const std::string &scope) {
        if (!item.backdrop_tag.empty())
                return artwork_url(base_url, item.id, item.backdrop_tag, max_width, true, scope);
        if (!item.parent_backdrop_tag.empty() && !item.parent_backdrop_item_id.empty())
                return artwork_url(base_url, item.parent_backdrop_item_id, item.parent_backdrop_tag, max_width, true, scope);
        // A poster is not a backdrop, but a cropped one gives the hero an image
        // instead of a flat panel on servers that publish only primary art.
        if (!item.image_tag.empty()) return artwork_url(base_url, item.id, item.image_tag, max_width, false, scope);
        return std::string();
}

std::string progress_body(const std::string &item_id, const std::string &media_source_id, int64_t position_ticks,
		bool paused, const std::string &play_method) {
	Json j = Json::object();
	j.set("ItemId", item_id);
	if (!media_source_id.empty()) j.set("MediaSourceId", media_source_id);
	j.set("PositionTicks", position_ticks);
	j.set("IsPaused", paused);
	j.set("IsMuted", false);
	j.set("PlayMethod", play_method.empty() ? "DirectPlay" : play_method);
	j.set("CanSeek", true);
	return j.dump();
}

// A 401 on an authenticated request is not a wrong password: the sign-in
// already succeeded, so the token itself was refused (revoked device, a
// restored server, or a server that dropped legacy token headers). Keep the
// two cases distinguishable in the UI.
std::string request_error_for(const http::Response &response, const std::string &fallback) {
	if (response.error.empty() && response.status == 401) return SESSION_REJECTED_MESSAGE;
	return error_for(response, fallback);
}

std::string error_for(const http::Response &response, const std::string &fallback) {
	if (!response.error.empty()) {
		const std::string e = response.error;
		if (e.find("resolve") != std::string::npos || e.find("Could not resolve") != std::string::npos) {
			return "Couldn't find that server. Check the address.";
		}
		if (e.find("timed out") != std::string::npos || e.find("timeout") != std::string::npos) {
			return "The server took too long to answer. Check that it is on and reachable.";
		}
		if (e.find("SSL") != std::string::npos || e.find("certificate") != std::string::npos ||
				e.find("TLS") != std::string::npos) {
			return "The server's certificate could not be verified. Use a trusted HTTPS certificate.";
		}
		if (e.find("connect") != std::string::npos) {
			return "Couldn't reach the server. Check the address and port.";
		}
		return fallback + " (" + e + ")";
	}
	switch (response.status) {
		case 401: return "The server rejected this sign-in. Check the username and password.";
		case 403: return "This account is not allowed to open that on this server.";
		case 404: return "The server does not have that (check the address and base path).";
		case 429: return "The server is asking us to slow down. Try again shortly.";
		default:
			if (response.status >= 500) return "The server had an internal error. Try again shortly.";
			if (response.status >= 400) return "The server refused the request (" + std::to_string(response.status) + ").";
			return fallback;
	}
}

std::string server_label(const std::string &base_url) {
	std::string s = base_url;
	const size_t scheme = s.find("://");
	if (scheme != std::string::npos) s.erase(0, scheme + 3);
	const size_t slash = s.find('/');
	if (slash != std::string::npos) s.erase(slash);
	return s.empty() ? "Jellyfin" : s;
}

// --- Item helpers -----------------------------------------------------------------

std::string Item::episode_label() const {
	std::string label;
	if (season >= 0 && episode > 0) label = "S" + std::to_string(season) + " \xC2\xB7 E" + std::to_string(episode);
	else if (episode > 0) label = "E" + std::to_string(episode);
	if (runtime_ticks > 0) {
		label += label.empty() ? "" : "  \xC2\xB7  ";
		label += ticks_to_mmss(runtime_ticks);
	}
	return label;
}

double Item::progress() const {
	if (runtime_ticks <= 0 || position_ticks <= 0) return 0.0;
	return std::min(1.0, (double)position_ticks / (double)runtime_ticks);
}

int Item::minutes_left() const {
	if (runtime_ticks <= 0) return 0;
	const int64_t left = std::max<int64_t>(0, runtime_ticks - position_ticks);
	return (int)(left / 10000000 / 60);
}

// --- Async API --------------------------------------------------------------------

void login(const Connection &connection, const std::string &username, const std::string &password, AuthDone done) {
	if (connection.kind == providers::Kind::PLEX) {
		Auth none;
		done(false, none, "Plex uses a server token. Add the server with its X-Plex-Token instead of a password.");
		return;
	}
	Json body = Json::object();
	body.set("Username", username);
	body.set("Pw", password);
	http::Request r;
	r.method = "POST";
	r.url = connection.base_url + "/Users/AuthenticateByName";
	r.headers.push_back(connection.kind == providers::Kind::EMBY
			? emby_authorization_header(connection.device_id, APP_VERSION, std::string())
			: login_authorization(connection.device_id, APP_VERSION));
	r.headers.push_back("Content-Type: application/json");
	r.body = body.dump();
	r.max_body = 1024 * 1024;
	http::send(r, [done](http::Response &res) {
		if (!res.ok()) {
			Auth none;
			done(false, none, error_for(res, "Could not sign in"));
			return;
		}
		Auth auth;
		std::string error;
		if (!parse_auth(res.body, auth, error)) {
			done(false, auth, error);
			return;
		}
		done(true, auth, std::string());
	});
}

bool parse_quick_connect(const std::string &body, QuickConnect &out, std::string &error, bool require_secret = true) {
        error.clear();
        Json j = Json::parse(body);
        if (j.is_null() || !j.is_object()) {
                error = "The server's Quick Connect answer was not readable";
                return false;
        }
        out.secret = j["Secret"].as_string();
        if (out.secret.empty()) out.secret = j["secret"].as_string();
        out.code = j["Code"].as_string();
        if (out.code.empty()) out.code = j["code"].as_string();
        out.authenticated = j["Authenticated"].as_bool(false) || j["authenticated"].as_bool(false);
        if (require_secret && out.secret.empty()) {
                error = "The server did not return a Quick Connect secret";
                return false;
        }
        return true;
}

void quick_connect_start(const Connection &connection, QuickConnectDone done) {
        if (connection.kind != providers::Kind::JELLYFIN) {
                QuickConnect none;
                done(false, none, "Quick Connect is a Jellyfin feature. Use the password sign-in for this server.");
                return;
        }
        request(connection, "POST", "/QuickConnect/Initiate", std::string(),
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                QuickConnect state;
                                if (!ok) {
                                        done(false, state, error);
                                        return;
                                }
                                std::string parse_error;
                                if (!parse_quick_connect(res.body, state, parse_error)) {
                                        done(false, state, parse_error);
                                        return;
                                }
                                done(true, state, std::string());
                        });
}

void quick_connect_poll(const Connection &connection, const std::string &secret, QuickConnectDone done) {
        if (connection.kind != providers::Kind::JELLYFIN || secret.empty()) {
                QuickConnect none;
                done(false, none, "This server does not offer Quick Connect.");
                return;
        }
        const std::string path = "/QuickConnect/Connect?secret=" + urls::encode_component(secret);
        request(connection, "GET", path, std::string(),
                        [done, secret](bool ok, const http::Response &res, const std::string &error) {
                                QuickConnect state;
                                if (!ok) {
                                        done(false, state, error);
                                        return;
                                }
                                std::string parse_error;
                                if (!parse_quick_connect(res.body, state, parse_error, false)) {
                                        done(false, state, parse_error);
                                        return;
                                }
                                state.secret = secret;
                                done(true, state, std::string());
                        });
}

void quick_connect_authenticate(const Connection &connection, const std::string &secret, AuthDone done) {
        if (connection.kind != providers::Kind::JELLYFIN || secret.empty()) {
                Auth none;
                done(false, none, "This server does not offer Quick Connect.");
                return;
        }
        Json body = Json::object();
        body.set("Secret", secret);
        request(connection, "POST", "/Users/AuthenticateWithQuickConnect", body.dump(),
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                Auth auth;
                                if (!ok) {
                                        done(false, auth, error);
                                        return;
                                }
                                std::string parse_error;
                                if (!parse_auth(res.body, auth, parse_error)) {
                                        done(false, auth, parse_error);
                                        return;
                                }
                                done(true, auth, std::string());
                        });
}

void fetch_views(const Connection &connection, ViewsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_views(connection, done); return; }
	request(connection, "GET", views_path(connection.user_id), std::string(),
			[connection, done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Library> views;
				if (!ok) {
					done(false, views, error);
					return;
				}
				if (!parse_views(res.body, views)) {
					done(false, views, "The server's library list was not readable");
					return;
				}
				done(true, views, std::string());
			});
}

void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_items(connection, library_id, start, limit, done); return; }
	request(connection, "GET", items_path(connection.user_id, library_id, start, limit), std::string(),
			[done, library_id](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's item list was not readable");
					return;
				}
				for (Item &item : items) item.library_id = library_id;
				done(true, items, std::string());
			});
}

void fetch_items_typed(const Connection &connection, const std::string &library_id,
		const std::string &item_type, int start, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_items_typed(connection, library_id, item_type, start, limit, done); return; }
	// Items from a typed library request belong to that library by construction.
	request(connection, "GET", items_path_typed(connection.user_id, library_id, start, limit, item_type), std::string(),
			[done, library_id](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's item list was not readable");
					return;
				}
				for (Item &item : items) item.library_id = library_id;
				done(true, items, std::string());
			});
}

void fetch_latest(const Connection &connection, const std::string &library_id, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_latest(connection, library_id, limit, done); return; }
	fetch_latest_page(connection, library_id, 0, limit, std::move(done));
}

void fetch_latest_page(const Connection &connection, const std::string &library_id, int start, int limit,
		ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_latest_page(connection, library_id, start, limit, done); return; }
	request(connection, "GET", latest_path(connection.user_id, library_id, start, limit), std::string(),
			[done, library_id](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's recent titles were not readable");
					return;
				}
				for (Item &item : items) item.library_id = library_id;
				done(true, items, std::string());
			});
}

void fetch_resume(const Connection &connection, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_resume(connection, limit, done); return; }
	request(connection, "GET", resume_path(connection.user_id, limit), std::string(),
			[done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's resume list was not readable");
					return;
				}
				done(true, items, std::string());
			});
}

void search(const Connection &connection, const std::string &term, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::search(connection, term, limit, done); return; }
	search_page(connection, term, 0, limit, std::move(done));
}

void search_page(const Connection &connection, const std::string &term, int start, int limit, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::search_page(connection, term, start, limit, done); return; }
	if (term.empty()) {
		std::vector<Item> empty;
		done(true, empty, std::string());
		return;
	}
	request(connection, "GET", search_page_path(connection.user_id, term, start, limit), std::string(),
			[done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's search answer was not readable");
					return;
				}
				done(true, items, std::string());
			});
}

void find_by_imdb(const Connection &connection, const std::string &imdb_id, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::find_by_imdb(connection, imdb_id, done); return; }
	std::vector<Item> none;
	// Only a bare IMDb id is a lookup key. An episode meta id such as
	// "tt1234567:1:2" contains "tt" but is not an id the server knows.
	bool valid = imdb_id.size() >= 9 && imdb_id.size() <= 12 && imdb_id[0] == 't' && imdb_id[1] == 't';
	for (size_t i = 2; valid && i < imdb_id.size(); i++) valid = std::isdigit((unsigned char)imdb_id[i]) != 0;
	if (!valid) {
		done(true, none, std::string());
		return;
	}
	request(connection, "GET", provider_lookup_path(connection.user_id, "Imdb", imdb_id, 5), std::string(),
			[done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's identifier lookup was not readable");
					return;
				}
				done(true, items, std::string());
			});
}

void fetch_episodes(const Connection &connection, const std::string &series_id, ItemsDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_episodes(connection, series_id, done); return; }
	request(connection, "GET", episodes_path(connection.user_id, series_id), std::string(),
			[done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<Item> items;
				if (!ok) {
					done(false, items, error);
					return;
				}
				if (!parse_items(res.body, items)) {
					done(false, items, "The server's episode list was not readable");
					return;
				}
				done(true, items, std::string());
			});
}

void fetch_item(const Connection &connection, const std::string &item_id, ItemDone done) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_item(connection, item_id, done); return; }
	request(connection, "GET", item_path(connection.user_id, item_id), std::string(),
			[done](bool ok, const http::Response &res, const std::string &error) {
				Item item;
				if (!ok) {
					done(false, item, error);
					return;
				}
				if (!parse_item(res.body, item)) {
					done(false, item, "The server's item was not readable");
					return;
				}
				done(true, item, std::string());
			});
}

void fetch_playback(const Connection &connection, const std::string &item_id, PlaybackDone done, int preferred_height) {
	if (connection.kind == providers::Kind::PLEX) { plex::fetch_playback(connection, item_id, done, preferred_height); return; }
	Json body = Json::object();
	body.set("UserId", connection.user_id);
	body.set("StartTimeTicks", 0);
	body.set("IsPlayback", true);
	body.set("AutoOpenLiveStream", true);
	// Ask for the file itself before a transcode. Without these the server answers
	// with "VideoCodecNotSupported" and a re-encode for files this PC can read.
	body.set("EnableDirectPlay", true);
	body.set("EnableDirectStream", true);
	body.set("EnableTranscoding", true);
	// Never ask the server to burn a subtitle into the picture: burn-in forces a
	// full re-encode of the video, and this server's re-encode of 10-bit sources
	// stops after one frame. Prism draws its own subtitles instead.
	body.set("SubtitleStreamIndex", -1);
	body.set("SubtitleMethod", "External");
	// Switchfin's PS4 profile is the closest published evidence for what a
	// console can sustain: 1080p and 8 Mbps. Prism keeps a little more headroom
	// for high-quality 1080p copies, but never advertises 4K as a preferred
	// target. The server then offers a 1080p transcode instead of a 4K direct
	// copy that software decode cannot sustain.
	body.set("MaxStreamingBitrate", video::streaming_bitrate(preferred_height));
	// Advertise the codecs built into the PS4 player that we accept for direct playback.
	Json direct = Json::object();
	direct.set("Type", "Video");
	direct.set("Container", "mp4,m4v,mov,mkv,webm,avi,ts,m2ts,mpegts,flv,ogg");
	direct.set("VideoCodec", av1_decode_available()
			? "h264,hevc,mpeg4,mpeg2video,vp8,vp9,av1"
			: "h264,hevc,mpeg4,mpeg2video,vp8,vp9");
	direct.set("AudioCodec", "aac,aac_latm,ac3,eac3,mp3,mp2,opus,vorbis,flac,dts,truehd,alac,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le");
	Json profile = Json::object();
	// HLS/H.264/AAC is the only transcode target the console can read. Without
	// this profile Jellyfin has no target and may offer an unusable route.
	Json transcode = Json::object();
	transcode.set("Type", "Video");
	transcode.set("Container", "ts");
	transcode.set("Protocol", "hls");
	transcode.set("Context", "Streaming");
	transcode.set("VideoCodec", "h264");
	transcode.set("AudioCodec", "aac");
	transcode.set("MaxAudioChannels", "2");
	transcode.set("MinSegments", 1);
	transcode.set("BreakOnNonKeyFrames", true);
	// A hard height cap makes the server choose a transcoded 1080p route for a
	// 4K-only copy instead of offering an unplayable direct stream.
	Json height = Json::object();
	height.set("Condition", "LessThanEqual");
	height.set("Property", "Height");
	height.set("Value", video::streaming_height(preferred_height));
	height.set("IsRequired", false);
	Json width = height;
	width.set("Property", "Width");
	width.set("Value", video::streaming_width(preferred_height));
	Json codec_profile = Json::object();
	codec_profile.set("Type", "Video");
	// The PC decodes 10-bit HEVC and AV1 in software (dav1d for AV1), so those
	// files are direct play there; the console keeps the old list and the cap.
	codec_profile.set("Codec", av1_decode_available()
			? "h264,hevc,mpeg4,mpeg2video,vp8,vp9,av1"
			: "h264,hevc,mpeg4,mpeg2video,vp8,vp9");
	Json bit_depth = Json::object();
	bit_depth.set("Condition", "LessThanEqual");
	bit_depth.set("Property", "VideoBitDepth");
	bit_depth.set("Value", "10");
	bit_depth.set("IsRequired", false);
	codec_profile.set("Conditions", av1_decode_available()
			? Json::Array{height, width, bit_depth}
			: Json::Array{height, width});
	profile.set("Name", "Prism PS4");
	profile.set("MaxStreamingBitrate", video::streaming_bitrate(preferred_height));
	profile.set("DirectPlayProfiles", Json::Array{direct});
	profile.set("TranscodingProfiles", Json::Array{transcode});
	profile.set("CodecProfiles", Json::Array{codec_profile});
	// Subtitles: list the text formats the desktop player can draw itself as
	// sidecar files, so PlaybackInfo reports them as External. Both platforms send
	// SubtitleStreamIndex=-1 (no subtitle selected, so no burn-in); this block
	// only restores the profile shape c006a0a intended for the PC and leaves the
	// console build as it was.
	if (av1_decode_available()) {
		std::vector<Json> subtitles;
		for (const char *format : {"srt", "subrip", "ass", "ssa", "webvtt", "mov_text", "ttml"}) {
			Json one = Json::object();
			one.set("Format", format);
			one.set("Method", "External");
			subtitles.push_back(one);
		}
		profile.set("SubtitleProfiles", Json::Array(std::move(subtitles)));
	}
	body.set("DeviceProfile", profile);
	request(connection, "POST", "/Items/" + item_id + "/PlaybackInfo?UserId=" + connection.user_id, body.dump(),
			[connection, item_id, done](bool ok, const http::Response &res, const std::string &error) {
				std::vector<MediaSource> sources;
				if (!ok) {
					done(false, sources, error);
					return;
				}
				if (!parse_playback(res.body, sources)) {
					done(false, sources, "The server did not offer a playable source");
					return;
				}
				for (MediaSource &s : sources) {
					// Some servers report a source as direct-playable without naming the
					// stream route. Jellyfin's documented static form is the fallback;
					// the token still travels only in the header.
					if (s.direct_url.empty() && s.supports_direct_play) {
						s.direct_url = "/Videos/" + item_id + "/stream?static=true&mediaSourceId=" +
								(s.id.empty() ? item_id : s.id);
						s.play_method = "DirectPlay";
					}
					if (!s.direct_url.empty() && s.direct_url.rfind("http", 0) != 0) s.direct_url = connection.base_url + s.direct_url;
					if (!s.transcoding_url.empty() && s.transcoding_url.rfind("http", 0) != 0) {
						s.transcoding_url = connection.base_url + s.transcoding_url;
					}
				}
				if (!av1_decode_available() && !sources.empty() && std::all_of(sources.begin(), sources.end(),
						[](const MediaSource &s) {
							return s.play_method == "UnsupportedAV1" && s.transcoding_url.empty();
						})) {
					done(false, sources, "Jellyfin offered only AV1 video. Choose an H.264 version of this title.");
					return;
				}
				// Direct play first; a source without a route is not a candidate.
				std::stable_sort(sources.begin(), sources.end(), [](const MediaSource &a, const MediaSource &b) {
					return a.has_direct_url() && !b.has_direct_url();
				});
				done(true, sources, std::string());
			});
}

void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done) {
	if (connection.kind == providers::Kind::PLEX) { plex::test_connection(connection, done); return; }
	request(connection, "GET", "/Users/Me", std::string(),
			[connection, done](bool ok, const http::Response &res, const std::string &error) {
				if (ok) {
					const Json me = Json::parse(res.body);
					const std::string name = me["Name"].as_string();
					done(true, name.empty() ? std::string("Signed in.") : "Signed in as " + name + ".");
					return;
				}
				if (res.error.empty() && res.status == 403) {
					done(false, "The server knows this account but does not let it use the server.");
					return;
				}
				done(false, error);
			});
}

void set_played(const Connection &connection, const std::string &item_id, bool played,
                std::function<void(bool ok, const std::string &error)> done) {
	if (connection.kind == providers::Kind::PLEX) { plex::set_played(connection, item_id, played, done); return; }
        if (item_id.empty() || connection.user_id.empty()) {
                if (done) done(false, "No server item to update.");
                return;
        }
        const std::string path = "/Users/" + connection.user_id + "/PlayedItems/" + item_id;
        request(connection, played ? "POST" : "DELETE", path, std::string(),
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                if (done) done(ok, ok ? std::string() : (error.empty() ? "The server refused the change." : error));
                        });
}

void clear_resume(const Connection &connection, const std::string &item_id,
                std::function<void(bool ok, const std::string &error)> done) {
	if (connection.kind == providers::Kind::PLEX) { plex::clear_resume(connection, item_id, done); return; }
        if (item_id.empty() || connection.user_id.empty()) {
                if (done) done(false, "No server item to update.");
                return;
        }
        Json body = Json::object();
        body.set("PlaybackPositionTicks", (int64_t)0);
        const std::string path = "/Users/" + connection.user_id + "/Items/" + item_id + "/UserData";
        request(connection, "POST", path, body.dump(),
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                if (done) done(ok, ok ? std::string() : (error.empty() ? "The server refused the change." : error));
                        });
}

std::string favorite_path(const std::string &user_id, const std::string &item_id) {
        return "/Users/" + user_id + "/FavoriteItems/" + item_id;
}

void set_favorite(const Connection &connection, const std::string &item_id, bool favorite,
                std::function<void(bool ok, const std::string &error)> done) {
	if (connection.kind == providers::Kind::PLEX) { plex::set_favorite(connection, item_id, favorite, done); return; }
        if (item_id.empty() || connection.user_id.empty()) {
                if (done) done(false, "No server item to update.");
                return;
        }
        request(connection, favorite ? "POST" : "DELETE", favorite_path(connection.user_id, item_id), std::string(),
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                if (done) done(ok, ok ? std::string() : (error.empty() ? "The server refused the change." : error));
                        });
}

void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event, const std::string &play_method) {
	if (connection.kind == providers::Kind::PLEX) { plex::report_progress(connection, item_id, position_ms, paused, event); return; }
	if (item_id.empty()) return;
	const std::string path = std::string(event) == "start" ? "/Sessions/Playing"
			: std::string(event) == "stop"                 ? "/Sessions/Playing/Stopped"
														   : "/Sessions/Playing/Progress";
	const std::string method = play_method == "DirectStream" || play_method == "Transcode" ? play_method : "DirectPlay";
	const std::string body = progress_body(item_id, media_source_id, position_ms * 10000, paused, method);
	http::Request r;
	r.method = "POST";
	r.url = connection.base_url + path;
	r.headers = auth_headers(connection);
	r.headers.push_back("Content-Type: application/json");
	r.body = body;
	r.max_body = 256 * 1024;
	http::send(r, [](http::Response &res) {
		if (!res.ok()) platform::log("jellyfin: progress report failed (%d)", res.status);
	});
}


namespace {

// A direct copy's practical reliability on PS4-class hardware. DirectPlay is
// preferred, but not blindly: a 4K HEVC remux is a worse first choice than a
// 1080p H.264 copy that the console can decode without dropping frames.
int direct_copy_score(const MediaSource &source) {
        int score = source.play_method == "DirectPlay" ? 40 : 20;
        if (source.height <= 0) score += 10;
        else if (source.height <= 800) score += 8;
        else if (source.height <= 1200) score += 30;
        else if (source.height <= 1600) score += 4;
#if defined(STREMIO_PS4)
        else score -= 20; // 2160p and above: too heavy for the console
#else
        else score += 20; // 4K plays with the desktop decoder
#endif
        const std::string codec = folded(source.video_codec);
        if (codec == "h264" || codec == "avc1" || codec == "avc") score += 20;
        else if (codec == "hevc" || codec == "h265") score += 10;
        else if (!codec.empty()) score += 5;
        if (source.bitrate <= 0) {
                // unknown
        } else if (source.bitrate <= 12'000'000) score += 5;
        else if (source.bitrate > 30'000'000) score -= 15;
        else if (source.bitrate > 20'000'000) score -= 5;
        if (source.audio_playable()) score += 5;
        return score;
}

} // namespace

namespace {
bool within_target(const MediaSource &source, int preferred_height) {
    return source.height <= video::streaming_height(preferred_height) &&
           source.width <= video::streaming_width(preferred_height) &&
           source.bitrate <= video::streaming_bitrate(preferred_height);
}
bool direct_eligible(const MediaSource &s, bool hardware) {
    return s.has_direct_url() && s.direct_dimensions_safe() &&
           (hardware ? s.video_playable_hardware() && s.audio_playable_hardware()
                     : s.video_playable() && s.audio_playable());
}
} // namespace

PlaybackChoice choose_source(const std::vector<MediaSource> &sources, bool hardware_backend, int preferred_height) {
    const MediaSource *best = nullptr, *oversized_hd = nullptr;
    for (const MediaSource &source : sources) {
        if (!direct_eligible(source, hardware_backend)) continue;
        const MediaSource *&candidate = within_target(source, preferred_height) ? best : oversized_hd;
        if (!candidate || direct_copy_score(source) > direct_copy_score(*candidate)) candidate = &source;
    }
    if (best) return {best, false};
#if defined(STREMIO_PS4)
    if (!hardware_backend) {
        // A server-provided transcode is preferred to any over-target direct
        // stream on the console. Prefer the best known HD copy's transcode.
        if (oversized_hd && !oversized_hd->transcoding_url.empty()) return {oversized_hd, true};
        for (const MediaSource &source : sources)
            if (!source.transcoding_url.empty()) return {&source, true};
    }
#else
    if (!hardware_backend) {
        // On desktop, at the default 1080p target a 4K direct copy is playable
        // as-is, so it must not be sent to a transcode just because it is above
        // 1080p. An explicit 720p/480p request still prefers the transcode.
        const bool default_target = video::streaming_height(preferred_height) == 1080;
        for (const MediaSource &source : sources) {
            if (source.transcoding_url.empty()) continue;
            if (!default_target || !direct_eligible(source, hardware_backend)) return {&source, true};
        }
    }
#endif
    // A safe 1080p copy may exceed the 12 Mbps target on a fast connection.
    // Explicit 480p/720p requests instead fail clearly when no bounded route exists.
    if (oversized_hd && video::streaming_height(preferred_height) == 1080) return {oversized_hd, false};
    return {};
}

std::vector<MediaSource> fallback_sources(const std::vector<MediaSource> &sources, bool hardware_backend,
                const std::string &chosen_id, bool chosen_transcode, int preferred_height) {
    std::vector<MediaSource> direct, transcode, oversized_hd;
    for (const MediaSource &source : sources) {
        const bool chosen = !chosen_id.empty() && source.id == chosen_id;
        if (direct_eligible(source, hardware_backend) && (!chosen || chosen_transcode)) {
            if (within_target(source, preferred_height)) direct.push_back(source);
            else if (video::streaming_height(preferred_height) == 1080) oversized_hd.push_back(source);
        }
        if (!hardware_backend && !source.transcoding_url.empty() && (!chosen || !chosen_transcode)) {
            MediaSource route = source;
            route.direct_url.clear();
            route.play_method = "Transcode";
            transcode.push_back(std::move(route));
        }
    }
    const auto by_score = [](const MediaSource &a, const MediaSource &b) { return direct_copy_score(a) > direct_copy_score(b); };
    std::stable_sort(direct.begin(), direct.end(), by_score);
    std::stable_sort(oversized_hd.begin(), oversized_hd.end(), by_score);
    direct.insert(direct.end(), transcode.begin(), transcode.end());
    direct.insert(direct.end(), oversized_hd.begin(), oversized_hd.end());
    return direct;
}

bool MediaSource::direct_dimensions_safe() const {
    // 2.0.10: 1080p is the PS4 limit, not the desktop's; a 4K-only server copy
    // is direct-playable on Windows.
    return video::dimensions_supported(width, height);
}

bool audio_codec_playable(const std::string &codec) {
        if (codec.empty()) return true; // the server did not say; not proof of a fault
        const std::string c = folded(codec);
        // The default backend is FFmpeg in software. The console build includes
        // the same decoders as desktop (see ARCHITECTURE.md), so DTS, TrueHD,
        // FLAC and Opus are decoded to PCM rather than passed through. Refusing
        // them here made playable server copies look broken.
        return c == "aac" || c == "mp3" || c == "ac3" || c == "eac3" || c == "dts" || c == "dca" ||
                        c == "truehd" || c == "mlp" || c == "flac" || c == "opus" || c == "vorbis" ||
                        c == "pcm_s16le" || c == "pcm_s24le" || c == "pcm" || c == "lpcm";
}

bool audio_codec_playable_hardware(const std::string &codec) {
        if (codec.empty()) return true;
        const std::string c = folded(codec);
        // sceAvPlayer opens the MP4 audio it can decode itself; AC-3/E-AC-3 are
        // the documented passthrough formats. Anything else is not attempted.
        return c == "aac" || c == "mp3" || c == "ac3" || c == "eac3";
}

bool MediaSource::audio_playable() const { return audio_codec_playable(audio_codec); }

bool MediaSource::audio_playable_hardware() const { return audio_codec_playable_hardware(audio_codec); }

bool MediaSource::video_playable() const {
        if (play_method == "UnsupportedAV1") return false;
        const std::string c = folded(video_codec);
        if (c.empty()) return true;
        if (c == "av1" || c == "av01") return av1_decode_available();
        return true;
}

bool MediaSource::video_playable_hardware() const {
        if (play_method == "UnsupportedAV1") return false;
        const std::string c = folded(video_codec);
        if (!c.empty() && c != "h264" && c != "avc1" && c != "avc") return false;
        const std::string box = folded(container);
        return box.empty() || box == "mp4" || box == "m4v" || box == "mov";
}

std::vector<Item> owned_episodes(const std::vector<Item> &episodes, const std::string &series_id) {
        if (series_id.empty()) return episodes;
        std::vector<Item> owned;
        bool any_named = false;
        for (const Item &episode : episodes) {
                if (episode.series_id.empty()) continue;
                any_named = true;
                if (episode.series_id == series_id) owned.push_back(episode);
        }
        // Only a server that named no series at all keeps its list as it is.
        if (!owned.empty()) return owned;
        return any_named ? std::vector<Item>() : episodes;
}

namespace {
bool regular(const Item &episode) { return episode.season > 0 && episode.episode > 0; }
bool before(const Item &a, const Item &b) {
        return a.season < b.season || (a.season == b.season && a.episode < b.episode);
}
} // namespace

const Item *choose_episode(const std::vector<Item> &episodes, int season, int episode) {
        if (episodes.empty()) return nullptr;
        if (season >= 0 && episode > 0) {
                // Exact merged episode identities must never silently fall back.
                for (const Item &candidate : episodes) {
                        if (candidate.season == season && candidate.episode == episode) return &candidate;
                }
                return nullptr;
        }
        const Item *first = nullptr, *unwatched = nullptr;
        for (const Item &candidate : episodes) {
                if (!regular(candidate)) continue;
                if (!first || before(candidate, *first)) first = &candidate;
                if (!candidate.played && (!unwatched || before(candidate, *unwatched))) unwatched = &candidate;
        }
        return unwatched ? unwatched : first ? first : &episodes.front();
}

const Item *episode_after(const std::vector<Item> &episodes, int season, int episode) {
        // Provider responses may be unsorted or contain multiple copies of an
        // episode. Require the current episode and choose the earliest strictly
        // later regular episode, regardless of response order.
        const Item *current = choose_episode(episodes, season, episode);
        if (!current || season < 0 || episode <= 0) return nullptr;
        const Item *next = nullptr;
        for (const Item &candidate : episodes) {
                if (!regular(candidate) || !before(*current, candidate)) continue;
                if (!next || before(candidate, *next)) next = &candidate;
        }
        return next;
}

} // namespace jellyfin
