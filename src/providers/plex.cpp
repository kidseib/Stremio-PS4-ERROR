#include "plex.h"
#include "../video/playback_limits.h"

#include "../net/urls.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace plex {
namespace {

using jellyfin::Item;
using jellyfin::Library;
using jellyfin::MediaSource;

std::string folded(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
}

std::vector<std::string> headers(const Connection &c) {
        std::vector<std::string> out = { "Accept: application/json",
                "X-Plex-Client-Identifier: " + c.device_id, "X-Plex-Product: Prism",
                "X-Plex-Version: " APP_VERSION, "X-Plex-Platform: PlayStation 4",
                "X-Plex-Device: PS4" };
        if (!c.token.empty()) out.push_back("X-Plex-Token: " + c.token);
        return out;
}

std::vector<std::string> account_headers(const std::string &device_id, const std::string &token = std::string()) {
        std::vector<std::string> out = { "Accept: application/json", "X-Plex-Client-Identifier: " + device_id,
                "X-Plex-Product: Prism", "X-Plex-Version: " APP_VERSION, "X-Plex-Platform: PlayStation 4",
                "X-Plex-Device: PS4", "X-Plex-Device-Name: Prism" };
        if (!token.empty()) out.push_back("X-Plex-Token: " + token);
        return out;
}

std::string plex_error(const http::Response &res, const std::string &fallback) {
        if (!res.error.empty()) return res.error;
        return res.status ? fallback + " (HTTP " + std::to_string(res.status) + ")" : fallback;
}

AccountPin read_pin(const Json &j) {
        AccountPin pin;
        pin.id = (int)j["id"].as_int();
        // The code is the four characters the owner types at plex.tv/link, so it
        // is kept as sent and shown in capitals. The id is never used in its place.
        for (char c : j["code"].as_string()) {
                pin.code += (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
        }
        pin.token = j["authToken"].as_string();
        return pin;
}

bool provides_server(const Json &resource) {
        const Json &provides = resource["provides"];
        if (provides.is_string()) return provides.as_string().find("server") != std::string::npos;
        for (const Json &p : provides.elements()) {
                if (p.as_string().find("server") != std::string::npos) return true;
        }
        return false;
}

int connection_score(const Json &connection) {
        int score = 0;
        if (connection["relay"].as_bool()) score += 100;
        if (!connection["local"].as_bool()) score += 10;
        score += connection["protocol"].as_string() == "https" ? 1 : 2;
        return score;
}

std::string connection_uri(const Json &connection) {
        std::string uri = connection["uri"].as_string();
        if (uri.empty()) {
                const std::string protocol = connection["protocol"].as_string("http");
                std::string address = connection["address"].as_string();
                if (address.empty()) return std::string();
                if (address.find(':') != std::string::npos && address.front() != '[') address = "[" + address + "]";
                uri = protocol + "://" + address;
                const int64_t port = connection["port"].as_int();
                if (port > 0) uri += ":" + std::to_string(port);
        }
        while (!uri.empty() && uri.back() == '/') uri.pop_back();
        return uri;
}

void request(const Connection &c, const std::string &path, int start, int limit,
                std::function<void(bool, const http::Response &, const std::string &)> done) {
        http::Request r;
        r.method = "GET";
        r.url = c.base_url + path;
        r.headers = headers(c);
        if (start >= 0) r.headers.push_back("X-Plex-Container-Start: " + std::to_string(start));
        if (limit > 0) r.headers.push_back("X-Plex-Container-Size: " + std::to_string(limit));
        r.max_body = 16 * 1024 * 1024;
        http::send(r, [done, path](http::Response &res) {
                if (!res.ok()) {
                        const size_t query = path.find('?');
                        platform::log("plex: GET %s -> %s",
                                        (query == std::string::npos ? path : path.substr(0, query)).c_str(),
                                        res.error.empty() ? std::to_string(res.status).c_str() : res.error.c_str());
                }
                done(res.ok(), res,
                     res.ok() ? std::string() : jellyfin::error_for(res, "The Plex server did not answer"));
        });
}

std::string guid_id(const Json &metadata, const std::string &scheme) {
        for (const Json &g : metadata["Guid"].elements()) {
                const std::string id = g["id"].as_string();
                if (id.rfind(scheme + "://", 0) == 0) return id.substr(scheme.size() + 3);
        }
        return std::string();
}

void read_guids(const Json &j, Item &item) {
        item.imdb_id = guid_id(j, "imdb");
        item.tmdb_id = guid_id(j, "tmdb");
        item.tvdb_id = guid_id(j, "tvdb");
        const std::string grandparent = j["grandparentGuid"].as_string();
        if (grandparent.rfind("imdb://", 0) == 0) item.series_imdb_id = grandparent.substr(7);
        if (grandparent.rfind("tmdb://", 0) == 0) item.series_tmdb_id = grandparent.substr(7);
        if (grandparent.rfind("tvdb://", 0) == 0) item.series_tvdb_id = grandparent.substr(7);
}

Item item_from(const Json &j) {
        Item item;
        item.id = j["ratingKey"].as_string();
        item.name = j["title"].as_string();
        // Plex names the section on every item. It is the library provenance the
        // profile's library rules check, including the card's own-item lookup.
        item.library_id = j["librarySectionID"].as_string();
        const std::string type = folded(j["type"].as_string());
        if (type == "movie") item.type = "Movie";
        else if (type == "show") item.type = "Series";
        else if (type == "episode") item.type = "Episode";
        else if (type == "season") item.type = "Season";
        else item.type = j["type"].as_string();
        item.overview = j["summary"].as_string();
        item.official_rating = j["contentRating"].as_string();
        item.year = (int)j["year"].as_int(0);
        item.date_created = j["addedAt"].as_int(0);
        item.runtime_ticks = j["duration"].as_int(0) * 10000;
        item.position_ticks = j["viewOffset"].as_int(0) * 10000;
        item.played = j["viewCount"].as_int(0) > 0;
        item.season = j["parentIndex"].is_number() ? (int)j["parentIndex"].as_int() : -1;
        item.episode = j["index"].is_number() ? (int)j["index"].as_int() : -1;
        item.series_id = j["grandparentRatingKey"].as_string();
        item.series_name = j["grandparentTitle"].as_string();
        item.image_tag = j["thumb"].as_string();
        item.backdrop_tag = j["art"].as_string();
        item.parent_backdrop_item_id = j["grandparentRatingKey"].as_string();
        read_guids(j, item);
        return item;
}

bool parse_container(const std::string &body, std::vector<Item> &out) {
        Json j = Json::parse(body);
        if (j.is_null() || !j["MediaContainer"].is_object()) return false;
        const Json &container = j["MediaContainer"];
        out.clear();
        auto append = [&out](const Json &list) {
                for (const Json &v : list.elements()) {
                        Item item = item_from(v);
                        if (!item.id.empty()) out.push_back(std::move(item));
                }
        };
        if (container["Metadata"].is_array()) append(container["Metadata"]);
        for (const Json &hub : container["Hub"].elements()) {
                if (hub["Metadata"].is_array()) append(hub["Metadata"]);
        }
        return true;
}

std::string library_type(const std::string &plex_type) {
        if (plex_type == "movie") return "movies";
        if (plex_type == "show") return "tvshows";
        return plex_type;
}

void fetch_list(const Connection &c, const std::string &path, const std::string &library_id, int start, int limit,
                jellyfin::ItemsDone done) {
        request(c, path, start, limit, [library_id, done](bool ok, const http::Response &res, const std::string &error) {
                std::vector<Item> items;
                if (!ok) {
                        done(false, items, error);
                        return;
                }
                if (!parse_container(res.body, items)) {
                        done(false, items, "The Plex server's library was not readable");
                        return;
                }
                if (!library_id.empty()) {
                        for (Item &item : items) {
                                if (item.library_id.empty()) item.library_id = library_id;
                        }
                }
                done(true, items, std::string());
        });
}

std::string all_path(const std::string &library_id, const std::string &sort, const std::string &type) {
        std::string path = library_id.empty() ? "/library/recentlyAdded" : "/library/sections/" + library_id + "/all";
        std::string sep = "?";
        if (!sort.empty()) {
                path += sep + "sort=" + sort;
                sep = "&";
        }
        path += sep + "includeGuids=1";
        if (!type.empty()) path += "&type=" + type;
        return path;
}

std::string transcode_url(const Connection &c, const std::string &id, int media_index, int preferred_height) {
        // subtitles=none: with "auto" Plex picks the account's default subtitle
        // and burns it into the picture, a full video re-encode. Prism does not
        // list Plex's sidecar subtitles, so it asks for none.
        return c.base_url + "/video/:/transcode/universal/start.m3u8?path=" +
                        urls::encode_unreserved("/library/metadata/" + id) + "&mediaIndex=" +
                        std::to_string(media_index) + "&partIndex=0&protocol=hls&fastSeek=1&directPlay=0"
                        "&directStream=0&subtitles=none&videoResolution=" +
                        std::to_string(video::streaming_width(preferred_height)) + "x" + std::to_string(video::streaming_height(preferred_height)) +
                        "&videoBitrate=" + std::to_string(video::streaming_bitrate(preferred_height) / 1000) +
                        "&session=" + urls::encode_unreserved(c.device_id);
}

bool video_ok(const std::string &codec) {
        const std::string c = folded(codec);
        return c.empty() || c == "h264" || c == "avc" || c == "hevc" || c == "h265" || c == "mpeg4" ||
                        c == "mpeg2video" || c == "vp8" || c == "vp9";
}

void playback_from(const std::string &body, const Connection &connection, const std::string &item_id,
                std::vector<MediaSource> &out, int preferred_height) {
        Json j = Json::parse(body);
        if (j.is_null() || !j["MediaContainer"].is_object()) return;
        const Json &container = j["MediaContainer"];
        const Json &list = container["Metadata"].is_array() ? container["Metadata"] : container;
        const Json *metadata = nullptr;
        for (const Json &v : list.elements()) {
                if (v["ratingKey"].as_string() == item_id || !metadata) metadata = &v;
        }
        if (!metadata) return;
        int index = 0;
        for (const Json &media : (*metadata)["Media"].elements()) {
                const Json &parts = media["Part"];
                if (!parts.is_array() || parts.size() == 0) {
                        index++;
                        continue;
                }
                const Json &part = parts[(size_t)0];
                MediaSource source;
                source.id = item_id + ":" + std::to_string(index);
                source.name = media["title"].as_string();
                if (source.name.empty()) source.name = "Plex copy " + std::to_string(index + 1);
                source.container = part["container"].as_string();
                source.video_codec = folded(media["videoCodec"].as_string());
                source.audio_codec = folded(media["audioCodec"].as_string());
                source.height = (int)media["height"].as_int(0);
                source.width = (int)media["width"].as_int(0);
                const int64_t kbps = media["bitrate"].as_int(0);
                source.bitrate = kbps > 0 && kbps <= 1000000 ? kbps * 1000 : 0;
                source.runtime_ticks = media["duration"].as_int(0) * 10000;
                source.supports_direct_play = true;
                const std::string key = part["key"].as_string();
                if (!key.empty()) source.direct_url = key.rfind("http", 0) == 0 ? key : connection.base_url + key;
                if (source.video_codec == "av1" || source.video_codec == "av01") {
                        source.play_method = "UnsupportedAV1";
                        source.direct_url.clear();
                        source.supports_direct_play = false;
                } else if (source.has_direct_url() && video_ok(source.video_codec) &&
                                jellyfin::audio_codec_playable(source.audio_codec)) {
                        source.play_method = "DirectPlay";
                } else {
                        source.play_method = "Transcode";
                        source.direct_url.clear();
                }
                source.transcoding_url = transcode_url(connection, item_id, index, preferred_height);
                out.push_back(std::move(source));
                index++;
        }
}

} // namespace

bool is_artwork_path(const std::string &tag) { return !tag.empty() && tag[0] == '/'; }

std::string artwork_url(const std::string &base_url, const std::string &tag, const std::string &scope) {
        if (!is_artwork_path(tag)) return std::string();
        std::string out = base_url + tag;
        out += (out.find('?') == std::string::npos ? "?" : "&");
        out += "prism=" + urls::encode_unreserved(scope);
        return out;
}

void create_account_pin(const std::string &device_id, PinDone done) {
        http::Request r;
        r.method = "POST";
        // strong=false is sent explicitly: a strong pin's code is one long opaque
        // string (an account-style id) that plex.tv/link refuses, because that
        // page takes only the four characters of a short pin. The id is used to
        // poll the pin, and nothing else.
        r.url = "https://plex.tv/api/v2/pins?strong=false";
        r.headers = account_headers(device_id);
        r.max_body = 1024 * 1024;
        http::send(r, [done](http::Response &res) {
                if (!res.ok()) {
                        done(false, AccountPin(), plex_error(res, "Plex did not create a sign-in code"));
                        return;
                }
                const Json j = Json::parse(res.body);
                AccountPin pin = read_pin(j);
                // The code is the only thing shown, copied or put in the link, so a
                // reply without one is said plainly: the id is not shown instead.
                if (pin.code.empty()) {
                        done(false, pin, "Plex gave no sign-in code this time. Try again.");
                        return;
                }
                // A long code cannot be typed at plex.tv/link: say so instead of
                // showing an identifier the owner cannot use.
                if (pin.code.size() > 4) {
                        done(false, pin, "Plex gave a long sign-in code instead of a 4-character link code. Try again.");
                        return;
                }
                if (pin.id == 0) {
                        done(false, pin, "Plex gave a code but no sign-in id, so the code cannot be checked. Try again.");
                        return;
                }
                done(true, pin, "");
        });
}

void poll_account_pin(const std::string &device_id, int id, const std::string &code, PinDone done) {
        http::Request r;
        r.method = "GET";
        r.url = "https://plex.tv/api/v2/pins/" + std::to_string(id) + "?code=" + urls::encode_unreserved(code);
        r.headers = account_headers(device_id);
        r.max_body = 1024 * 1024;
        http::send(r, [done](http::Response &res) {
                if (!res.ok()) {
                        done(false, AccountPin(), plex_error(res, "Plex did not answer the sign-in check"));
                        return;
                }
                done(true, read_pin(Json::parse(res.body)), "");
        });
}

void fetch_account_servers(const std::string &token, const std::string &device_id, ServersDone done) {
        http::Request r;
        r.method = "GET";
        r.url = "https://plex.tv/api/v2/resources?includeHttps=1&includeRelay=1";
        r.headers = account_headers(device_id, token);
        r.max_body = 4 * 1024 * 1024;
        http::send(r, [done, token](http::Response &res) {
                if (!res.ok()) {
                        std::vector<AccountServer> none;
                        done(false, none, plex_error(res, "Plex did not list your servers"));
                        return;
                }
                const Json root = Json::parse(res.body);
                std::vector<AccountServer> servers;
                if (!root.is_array()) {
                        done(false, servers, "Plex returned an unexpected server list");
                        return;
                }
                for (const Json &resource : root.elements()) {
                        if (!resource.is_object() || !provides_server(resource)) continue;
                        AccountServer server;
                        server.name = resource["name"].as_string("Plex server");
                        server.client_id = resource["clientIdentifier"].as_string();
                        server.token = resource["accessToken"].as_string(token);
                        int best = 0;
                        for (const Json &connection : resource["connections"].elements()) {
                                const std::string uri = connection_uri(connection);
                                if (uri.empty()) continue;
                                const int score = connection_score(connection);
                                if (server.uri.empty() || score < best) {
                                        server.uri = uri;
                                        best = score;
                                }
                        }
                        if (!server.uri.empty()) servers.push_back(std::move(server));
                }
                std::sort(servers.begin(), servers.end(), [](const AccountServer &a, const AccountServer &b) {
                        return a.name < b.name;
                });
                done(true, servers, "");
        });
}

void validate(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done) {
        request(connection, "/identity", -1, -1, [done](bool ok, const http::Response &res, const std::string &error) {
                if (!ok) {
                        done(false, error);
                        return;
                }
                Json j = Json::parse(res.body);
                const std::string name = j["MediaContainer"]["friendlyName"].as_string();
                done(true, name.empty() ? std::string("Connected to Plex.") : "Connected to " + name + ".");
        });
}

void fetch_views(const Connection &connection, jellyfin::ViewsDone done) {
        request(connection, "/library/sections", -1, -1,
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                std::vector<Library> views;
                                if (!ok) {
                                        done(false, views, error);
                                        return;
                                }
                                Json j = Json::parse(res.body);
                                if (j.is_null() || !j["MediaContainer"]["Directory"].is_array()) {
                                        done(false, views, "The Plex server did not list its libraries");
                                        return;
                                }
                                for (const Json &d : j["MediaContainer"]["Directory"].elements()) {
                                        Library lib;
                                        lib.id = d["key"].as_string();
                                        lib.name = d["title"].as_string();
                                        lib.type = library_type(folded(d["type"].as_string()));
                                        if (!lib.id.empty() && lib.browsable()) views.push_back(std::move(lib));
                                }
                                done(true, views, std::string());
                        });
}

void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit,
                jellyfin::ItemsDone done) {
        fetch_list(connection, all_path(library_id, std::string(), std::string()), library_id, start, limit, done);
}

void fetch_items_typed(const Connection &connection, const std::string &library_id, const std::string &item_type,
                int start, int limit, jellyfin::ItemsDone done) {
        const std::string type = item_type == "Movie" ? "1" : item_type == "Series" ? "2" : std::string();
        fetch_list(connection, all_path(library_id, std::string(), type), library_id, start, limit, done);
}

void fetch_latest(const Connection &connection, const std::string &library_id, int limit, jellyfin::ItemsDone done) {
        plex::fetch_latest_page(connection, library_id, 0, limit, done);
}

void fetch_latest_page(const Connection &connection, const std::string &library_id, int start, int limit,
                jellyfin::ItemsDone done) {
        fetch_list(connection, all_path(library_id, "addedAt:desc", std::string()), library_id, start, limit, done);
}

void fetch_resume(const Connection &connection, int limit, jellyfin::ItemsDone done) {
        fetch_list(connection, "/library/onDeck?includeGuids=1", std::string(), 0, limit, done);
}

void fetch_episodes(const Connection &connection, const std::string &series_id, jellyfin::ItemsDone done) {
        fetch_list(connection, "/library/metadata/" + series_id + "/allLeaves?includeGuids=1", std::string(), 0, 1000,
                        [series_id, done](bool ok, std::vector<Item> &items, const std::string &error) {
                                if (ok) {
                                        for (Item &item : items) {
                                                if (item.series_id.empty()) item.series_id = series_id;
                                        }
                                }
                                done(ok, items, error);
                        });
}

void fetch_item(const Connection &connection, const std::string &item_id, jellyfin::ItemDone done) {
        request(connection, "/library/metadata/" + item_id + "?includeGuids=1", -1, -1,
                        [done](bool ok, const http::Response &res, const std::string &error) {
                                Item item;
                                if (!ok) {
                                        done(false, item, error);
                                        return;
                                }
                                std::vector<Item> items;
                                if (!parse_container(res.body, items) || items.empty()) {
                                        done(false, item, "The Plex server did not return this title");
                                        return;
                                }
                                done(true, items[0], std::string());
                        });
}

void fetch_playback(const Connection &connection, const std::string &item_id, jellyfin::PlaybackDone done, int preferred_height) {
        request(connection, "/library/metadata/" + item_id + "?includeGuids=1", -1, -1,
                        [connection, item_id, done, preferred_height](bool ok, const http::Response &res, const std::string &error) {
                                std::vector<MediaSource> sources;
                                if (!ok) {
                                        done(false, sources, error);
                                        return;
                                }
                                playback_from(res.body, connection, item_id, sources, preferred_height);
                                if (sources.empty()) {
                                        done(false, sources, "Plex offered no playable copy of this title.");
                                        return;
                                }
                                std::stable_sort(sources.begin(), sources.end(),
                                                [](const MediaSource &a, const MediaSource &b) {
                                                        return a.has_direct_url() && !b.has_direct_url();
                                                });
                                done(true, sources, std::string());
                        });
}

void search(const Connection &connection, const std::string &term, int limit, jellyfin::ItemsDone done) {
        plex::search_page(connection, term, 0, limit, done);
}

void search_page(const Connection &connection, const std::string &term, int start, int limit,
                jellyfin::ItemsDone done) {
        fetch_list(connection, "/search?includeGuids=1&query=" + urls::encode_unreserved(term), std::string(), start,
                        limit, done);
}

void find_by_imdb(const Connection &connection, const std::string &imdb_id, jellyfin::ItemsDone done) {
        search(connection, imdb_id, 20, [imdb_id, done](bool ok, std::vector<Item> &items, const std::string &error) {
                if (!ok) {
                        done(false, items, error);
                        return;
                }
                std::vector<Item> matches;
                for (const Item &item : items) {
                        if (item.imdb_id == imdb_id || item.series_imdb_id == imdb_id) matches.push_back(item);
                }
                done(true, matches, std::string());
        });
}

void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done) {
        validate(connection, done);
}

void report_progress(const Connection &connection, const std::string &item_id, int64_t position_ms, bool paused,
                const char *event) {
        const std::string state = std::string(event) == "stop" ? "stopped" : paused ? "paused" : "playing";
        const std::string path = "/:/timeline?ratingKey=" + item_id + "&key=" +
                        urls::encode_unreserved("/library/metadata/" + item_id) + "&state=" + state +
                        "&time=" + std::to_string(std::max<int64_t>(0, position_ms));
        request(connection, path, -1, -1, [](bool, const http::Response &, const std::string &) {});
}

void set_played(const Connection &connection, const std::string &item_id, bool played,
                std::function<void(bool ok, const std::string &error)> done) {
        const std::string path = std::string(played ? "/:/scrobble" : "/:/unscrobble") + "?key=" + item_id +
                        "&identifier=com.plexapp.plugins.library";
        request(connection, path, -1, -1, [done](bool ok, const http::Response &, const std::string &error) {
                if (done) done(ok, error);
        });
}

void clear_resume(const Connection &connection, const std::string &item_id,
                std::function<void(bool ok, const std::string &error)> done) {
        request(connection, "/:/timeline?ratingKey=" + item_id + "&key=" +
                                        urls::encode_unreserved("/library/metadata/" + item_id) +
                                        "&state=stopped&time=0", -1, -1,
                        [done](bool ok, const http::Response &, const std::string &error) {
                                if (done) done(ok, error);
                        });
}

void set_favorite(const Connection &connection, const std::string &, bool,
                std::function<void(bool ok, const std::string &error)> done) {
        platform::log("plex: favourite flag is Prism-only for %s", connection.label.c_str());
        if (done) done(true, std::string());
}

} // namespace plex
