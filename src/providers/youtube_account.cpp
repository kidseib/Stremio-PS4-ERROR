#include "youtube_account.h"
#include "youtube.h"
#include "../core/json.h"
#include "../net/http.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>

namespace youtube_account {
namespace {
const char *readonly_scope = "https://www.googleapis.com/auth/youtube.readonly";
const char *tv_scope = "http://gdata.youtube.com https://www.googleapis.com/auth/youtube";
const char *google_device_url = "https://oauth2.googleapis.com/device/code";
const char *google_token_url = "https://oauth2.googleapis.com/token";
const char *tv_device_url = "https://www.youtube.com/o/oauth2/device/code";
const char *tv_token_url = "https://www.youtube.com/o/oauth2/token";
// Public YouTube TV client used by PlayTubePS4 (GPL-3.0). It is not a secret:
// it ships in every copy of that app. A saved client or env override wins.
const char *tv_client_id = "861556708454-d6dlm3lh05idd8npek18k6be8ba3oc68.apps.googleusercontent.com";
const char *tv_client_secret = "SboVhoG9s0rNafixCSGGKXAT";
// The sign-in lives in the data folder, one file per profile. The profile id
// is reduced to safe characters so it can never leave that folder.
std::string token_file(const std::string &profile) {
    std::string name;
    for (char c : profile) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        name += ok ? c : '_';
        if (name.size() >= 64) break;
    }
    if (name.empty()) name = "default";
    return platform::data_dir() + "youtube_token_" + name + ".json";
}
// The largest thumbnail a reply offers, as the card's artwork.
std::string thumbnail_of(const Json &item) {
    const Json &thumbs = item["snippet"]["thumbnails"];
    if (!thumbs.is_array() || thumbs.size() == 0) return {};
    return thumbs[thumbs.size() - 1]["url"].as_string();
}

bool safe(const std::string &value, size_t limit) {
    if (value.empty() || value.size() > limit) return false;
    for (unsigned char c : value) if (c <= 32 || c >= 127) return false;
    return true;
}
std::string trim(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}
std::string field(const char *key, const std::string &value) {
    return std::string(key) + "=" + urls::encode_unreserved(value);
}
// A token may be read back from disk, so it is checked again there.
bool storable(const Token &token) {
    if (token.refresh.empty() && token.access.empty()) return false;
    if (!token.refresh.empty() && !safe(token.refresh, 8192)) return false;
    if (!token.access.empty() && !safe(token.access, 8192)) return false;
    return true;
}
http::Request post(const char *url, const std::string &body) {
    http::Request request;
    request.method = "POST";
    request.url = url;
    request.headers = {"Content-Type: application/x-www-form-urlencoded"};
    request.body = body;
    request.max_body = 64 * 1024;
    return request;
}
void token_request(const Client &client, const std::string &body, const std::string &old_refresh, TokenDone done) {
    http::send(post(client.tv ? tv_token_url : google_token_url, body),
        [client, old_refresh, done](http::Response &response) {
            if (!response.error.empty() || response.status >= 500 || response.status == 429) {
                done(Poll::Retry, {}); return;
            }
            const Json j = Json::parse(response.body);
            const auto error = j["error"].as_string();
            if (error != "authorization_pending" && error != "slow_down")
                platform::log("youtube_account: token HTTP %d error=%s", response.status, error.c_str());
            // YouTube's TV token endpoint reports authorization_pending with 200,
            // unlike Google's device endpoint (400). Treat the JSON error as the
            // result regardless of status.
            if (!error.empty()) {
                done(error == "authorization_pending" ? Poll::Pending :
                     error == "slow_down" ? Poll::SlowDown :
                     error == "expired_token" || error == "invalid_grant" ? Poll::Expired :
                     error == "access_denied" ? Poll::Denied : Poll::Failed, {});
                return;
            }
            if (!response.ok()) { done(Poll::Failed, {}); return; }
            Token t;
            t.access = j["access_token"].as_string();
            t.refresh = j["refresh_token"].as_string(old_refresh);
            const auto expiry = j["expires_in"].as_int();
            const auto granted_scope = j["scope"].as_string();
            const auto token_type = j["token_type"].as_string();
            const bool scope_ok = granted_scope.empty() ||
                (client.tv ? granted_scope.find("https://www.googleapis.com/auth/youtube") != std::string::npos &&
                             granted_scope.find(".readonly") == std::string::npos
                           : granted_scope == readonly_scope);
            if (!safe(t.access, 8192) || (!t.refresh.empty() && !safe(t.refresh, 8192)) ||
                expiry <= 0 || expiry > 86400 || !scope_ok ||
                (!token_type.empty() && token_type != "Bearer" && token_type != "bearer")) {
                done(Poll::Failed, {}); return;
            }
            t.expires_at = platform::unix_time() + expiry;
            done(Poll::Authorized, std::move(t));
        });
}
} // namespace

Client parse_client(const std::string &text) {
    const Json j = Json::parse(text);
    const Json &installed = j["installed"], &web = j["web"];
    const Json &keys = installed.is_object() ? installed : web.is_object() ? web : j;
    Client c{trim(keys["client_id"].as_string()), trim(keys["client_secret"].as_string())};
    if (!safe(c.id, 1024) || !safe(c.secret, 1024)) return {};
    c.tv = c.id == tv_client_id;
    return c;
}
Client default_client() {
    return Client{tv_client_id, tv_client_secret, true};
}
Client configured_client() {
    const std::string saved = platform::data_dir() + "youtube_oauth_client.json";
    std::vector<std::string> candidates = { saved };
    // The console has no file picker. Accept the same file from a USB drive so
    // the owner can move it across without an FTP client.
    for (const char *root : { "/mnt/usb0", "/mnt/usb1", "/mnt/ext0", "/mnt/ext1" }) {
        candidates.push_back(std::string(root) + "/youtube_oauth_client.json");
        candidates.push_back(std::string(root) + "/Prism/youtube_oauth_client.json");
    }
    std::string text;
    for (const std::string &path : candidates) {
        if (!platform::read_file(path, text) || text.size() > 16384) continue;
        Client client = parse_client(text);
        if (!client.configured()) continue;
        if (path != saved) platform::write_file(saved, text);
        return client;
    }
    const char *id = std::getenv("PRISM_YOUTUBE_CLIENT_ID");
    const char *secret = std::getenv("PRISM_YOUTUBE_CLIENT_SECRET");
    if (!id || !secret) return default_client();
    Client c{trim(id), trim(secret)};
    if (!safe(c.id, 1024) || !safe(c.secret, 1024)) return default_client();
    c.tv = c.id == tv_client_id;
    return c;
}
bool save_client(const Client &client, std::string &error) {
    const Client clean{trim(client.id), trim(client.secret), client.tv};
    if (!safe(clean.id, 1024) || !safe(clean.secret, 1024)) {
        error = "Enter a valid client ID and client secret.";
        return false;
    }
    Json installed = Json::object();
    installed.set("client_id", clean.id);
    installed.set("client_secret", clean.secret);
    Json root = Json::object();
    root.set("installed", installed);
    if (!platform::write_file(platform::data_dir() + "youtube_oauth_client.json", root.dump() + "\n")) {
        error = "Could not save the OAuth client in the Prism data folder.";
        return false;
    }
    error.clear();
    return true;
}
void start(const Client &client, CodeDone done) {
    if (!client.configured()) { done(false, {}, "Google OAuth client not configured."); return; }
    const std::string scope = client.tv ? tv_scope : readonly_scope;
    http::send(post(client.tv ? tv_device_url : google_device_url, field("client_id", client.id) + "&" + field("scope", scope)),
        [done](http::Response &response) {
            if (!response.ok()) {
                platform::log("youtube_account: device code HTTP %d", response.status);
                done(false, {}, "Google did not issue a device code."); return;
            }
            const Json j = Json::parse(response.body);
            platform::log("youtube_account: device code issued");
            Code c;
            c.device = j["device_code"].as_string();
            c.user = j["user_code"].as_string();
            const auto expiry = j["expires_in"].as_int(), interval = j["interval"].as_int();
            if (!safe(c.device, 8192) || !safe(c.user, 32) || expiry <= 0 || expiry > 3600 ||
                interval <= 0 || interval > 60) {
                done(false, {}, "Invalid device-code response."); return;
            }
            // The UI displays Google's known verification destination, never
            // a link or script supplied by a remote response.
            c.expires = (int)expiry; c.interval = (int)interval;
            done(true, std::move(c), "");
        });
}
void poll(const Client &client, const Code &code, TokenDone done) {
    if (!client.configured() || code.device.empty()) { done(Poll::Failed, {}); return; }
    token_request(client, field("client_id", client.id) + "&" + field("client_secret", client.secret) +
        "&" + field("device_code", code.device) + "&" + field("grant_type", "urn:ietf:params:oauth:grant-type:device_code"),
        "", std::move(done));
}
void refresh(const Client &client, const Token &token, TokenDone done) {
    if (!client.configured() || token.refresh.empty()) { done(Poll::Expired, {}); return; }
    token_request(client, field("client_id", client.id) + "&" + field("client_secret", client.secret) +
        "&" + field("refresh_token", token.refresh) + "&grant_type=refresh_token", token.refresh, std::move(done));
}
void list(const Token &token, List kind, const std::string &cursor, const std::string &playlist, PageDone done) {
    if (!safe(token.access, 8192) || token.expires_at <= platform::unix_time()) {
        done(false, {}, "Account session expired. Link again."); return;
    }
    if (kind == List::ChannelUploads) {
        if (!safe(playlist, 256)) { done(false, {}, "Select a channel."); return; }
        http::Request request;
        request.url = "https://youtube.googleapis.com/youtube/v3/channels?part=contentDetails&id=" + urls::encode_unreserved(playlist);
        request.headers = {"Authorization: Bearer " + token.access};
        request.max_body = 1024 * 1024;
        http::send(request, [token, cursor, done](http::Response &response) {
            const Json j = Json::parse(response.body);
            const auto &items = j["items"].elements();
            if (!response.ok() || items.empty()) { done(false, {}, "Could not load channel uploads."); return; }
            const auto id = items[0]["contentDetails"]["relatedPlaylists"]["uploads"].as_string();
            if (!safe(id, 256)) { done(false, {}, "No uploads playlist available."); return; }
            list(token, List::PlaylistItems, cursor, id, done);
        });
        return;
    }
    std::string path;
    switch (kind) {
        case List::Subscriptions: path = "subscriptions?part=snippet&mine=true&maxResults=50"; break;
        case List::Playlists: path = "playlists?part=snippet&mine=true&maxResults=50"; break;
        case List::Channel: path = "channels?part=snippet&mine=true&maxResults=1"; break;
        case List::ChannelUploads: return; // handled above
        case List::PlaylistItems:
            if (!safe(playlist, 256)) { done(false, {}, "Select a playlist."); return; }
            path = "playlistItems?part=snippet&maxResults=50&playlistId=" + urls::encode_unreserved(playlist); break;
    }
    if (!cursor.empty()) path += "&pageToken=" + urls::encode_unreserved(cursor);
    http::Request request;
    request.url = "https://youtube.googleapis.com/youtube/v3/" + path;
    request.headers = {"Authorization: Bearer " + token.access};
    request.max_body = 1024 * 1024;
    const std::string called = request.url;
    http::send(request, [done, kind, called](http::Response &response) {
        if (!response.ok()) {
            // The exact call, the status and one line of the body: a refusal
            // must be quotable, not guessed at.
            std::string line = response.error.empty() ? response.body.substr(0, 240) : response.error;
            for (char &c : line) {
                if (c == '\n' || c == '\r' || c == '\t') c = ' ';
            }
            done(false, {}, "GET " + called + " HTTP " + std::to_string(response.status) + ": " + line);
            return;
        }
        const Json j = Json::parse(response.body);
        if (!j["items"].is_array()) { done(false, {}, "Invalid YouTube response."); return; }
        Page page;
        page.next = j["nextPageToken"].as_string();
        page.previous = j["prevPageToken"].as_string();
        if (!safe(page.previous, 2048)) page.previous.clear();
        if (!page.next.empty() && !safe(page.next, 2048)) page.next.clear();
        for (const Json &item : j["items"].elements()) {
            if (page.items.size() >= 50) break;
            Entry e;
            e.id = kind == List::Subscriptions ? item["snippet"]["resourceId"]["channelId"].as_string() : kind == List::PlaylistItems ? item["snippet"]["resourceId"]["videoId"].as_string() : item["id"].as_string();
            e.title = item["snippet"]["title"].as_string();
            e.thumbnail = thumbnail_of(item);
            if (safe(e.id, 256) && !e.title.empty() && e.title.size() <= 1024) page.items.push_back(std::move(e));
        }
        done(true, std::move(page), "");
    });
}
Token session(const std::string &profile) {
    std::string text;
    if (profile.empty() || !platform::read_file(token_file(profile), text) || text.size() > 8192) return {};
    const Json j = Json::parse(text);
    Token token;
    token.access = j["access"].as_string();
    token.refresh = j["refresh"].as_string();
    token.expires_at = j["expires_at"].as_int();
    if (!storable(token) || token.expires_at <= 0) return {};
    platform::log("youtube_account: stored sign-in loaded for this profile");
    return token;
}
void remember(const std::string &profile, Token token) {
    if (profile.empty() || !storable(token)) return;
    Json j = Json::object();
    j.set("access", token.access);
    j.set("refresh", token.refresh);
    j.set("expires_at", token.expires_at);
    if (!platform::write_file(token_file(profile), j.dump() + "\n"))
        platform::log("youtube_account: could not write the sign-in file");
    else
        platform::log("youtube_account: sign-in saved in the data folder");
}
void unlink(const std::string &profile) {
    Token token = session(profile);
    platform::remove_file(token_file(profile));
    const auto value = token.refresh.empty() ? token.access : token.refresh;
    if (!value.empty()) http::send(post("https://oauth2.googleapis.com/revoke", field("token", value)), [](http::Response &) {});
}

void feed(const Token &token, int limit, VideoDone done) {
    const int cap = std::clamp(limit > 0 ? limit : 30, 1, 60);
    if (!safe(token.access, 8192) || token.expires_at <= platform::unix_time()) {
        std::vector<Video> none;
        done(false, none, "Account session expired. Sign in again.");
        return;
    }
    auto out = std::make_shared<std::vector<Video>>();
    // The signed-in browse page first: one call, no quota.
    youtube::subscriptions(token.access, cap, [token, cap, done, out](bool ok, youtube::Feed &page, const std::string &error) {
        if (ok) {
            for (const youtube::Video &v : page.videos) out->push_back({v.id, v.title, v.channel, v.thumbnail});
        }
        if (!out->empty()) {
            platform::log("youtube_account: subscriptions feed, %zu videos", out->size());
            done(true, *out, std::string());
            return;
        }
        // Then the official list: the channels this account follows, and each
        // channel's uploads, six channels at most.
        auto channels = std::make_shared<std::vector<Entry>>();
        list(token, List::Subscriptions, "", "", [token, cap, done, out, channels, error](bool listed, Page page, std::string list_error) {
            if (!listed) {
                out->clear();
                done(false, *out, error.empty() ? list_error : error + "  |  " + list_error);
                return;
            }
            *channels = page.items;
            auto step = std::make_shared<std::function<void(size_t)>>();
            std::weak_ptr<std::function<void(size_t)>> weak = step;
            *step = [token, cap, done, out, channels, weak, error](size_t index) {
                const auto step = weak.lock();
                if (!step) return;
                if (index >= channels->size() || index >= 6 || (int)out->size() >= cap) {
                    done(!out->empty(), *out, out->empty()
                        ? (error.empty() ? "No videos in your subscriptions yet." : error)
                        : std::string());
                    return;
                }
                const std::string channel = (*channels)[index].id;
                list(token, List::ChannelUploads, "", channel, [out, cap, weak, index](bool ok, Page uploads, std::string) {
                    if (ok) {
                        for (const Entry &e : uploads.items) {
                            if ((int)out->size() >= cap) break;
                            if (!safe(e.id, 256)) continue;
                            out->push_back({e.id, e.title, std::string(), e.thumbnail});
                        }
                    }
                    if (auto next = weak.lock()) (*next)(index + 1);
                });
            };
            (*step)(0);
        });
    });
}
} // namespace youtube_account
