#include "youtube.h"

#include "../net/http.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cstddef>
#include <memory>

namespace youtube {
namespace {

const char *kWebAgent =
                "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 "
                "Safari/537.36";
const char *kClientVersion = "2.20250923.01.00";
const char *kApi = "https://www.youtube.com/youtubei/v1/";

// The browser client searches. Playback is negotiated with the mobile and
// visionOS clients: YouTube refuses a WEB player request from a fresh session
// with LOGIN_REQUIRED, while these clients answer when they carry a visitor id.
struct Profile {
        const char *name;
        int id;
        const char *version;
        const char *user_agent;
        const char *device_make;
        const char *device_model;
        const char *os_name;
        const char *os_version;
        int sdk;
};

const char *kVisionAgent =
                "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 "
                "Safari/605.1.15";
const char *kIosAgent = "com.google.ios.youtube/20.10.4 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)";
const char *kAndroidAgent = "com.google.android.youtube/20.10.38 (Linux; U; Android 11) gzip";

const Profile kProfiles[] = {
        { "VISIONOS", 101, "1.02", kVisionAgent, "Apple", "RealityDevice17,1", "visionOS", "26.5.23O471", 0 },
        { "IOS", 5, "20.10.4", kIosAgent, "Apple", "iPhone16,2", "iPhone", "18.3.2.22D82", 0 },
        { "ANDROID", 3, "20.10.38", kAndroidAgent, nullptr, nullptr, "Android", "11", 30 },
        { "WEB", 1, "2.20250923.01.00", kWebAgent, nullptr, nullptr, nullptr, nullptr, 0 },
};

std::string g_visitor;

std::string text_of(const Json &value) {
        if (value.is_string()) return value.as_string();
        if (value["simpleText"].is_string()) return value["simpleText"].as_string();
        if (value["content"].is_string()) return value["content"].as_string();
        const Json &runs = value["runs"];
        if (runs.is_array()) {
                std::string out;
                for (const Json &run : runs.elements()) {
                        if (run["text"].is_string()) out += run["text"].as_string();
                }
                return out;
        }
        return std::string();
}

void walk(const Json &node, const std::string &key, std::vector<const Json *> &out) {
        if (node.is_object()) {
                for (const auto &entry : node.items()) {
                        if (entry.first == key) out.push_back(&entry.second);
                        walk(entry.second, key, out);
                }
        } else if (node.is_array()) {
                for (const Json &child : node.elements()) walk(child, key, out);
        }
}

std::string thumbnail_of(const Json &renderer) {
        const Json &thumbs = renderer["thumbnail"]["thumbnails"];
        if (!thumbs.is_array() || thumbs.size() == 0) return std::string();
        return thumbs[thumbs.size() - 1]["url"].as_string();
}

bool h264_mp4(const std::string &mime) {
        return mime.rfind("video/mp4", 0) == 0 && mime.find("avc1") != std::string::npos;
}

bool aac_mp4(const std::string &mime) {
        return mime.rfind("audio/mp4", 0) == 0 && mime.find("mp4a") != std::string::npos;
}

// Prefer the highest known height within the cap, then the lowest above it.
bool better_height(int height, int chosen, int max_height) {
        if (height <= 0) return false;
        if (chosen <= 0) return true;
        const bool fits = height <= max_height, chosen_fits = chosen <= max_height;
        if (fits != chosen_fits) return fits;
        return fits ? height > chosen : height < chosen;
}

void remember_format(std::vector<Format> &formats, Format format) {
        // Same height offered by several responses is one UI option. Retain
        // the exact URL and headers from the response that offered it.
        for (const Format &existing : formats) {
                if (existing.hls == format.hls && existing.height == format.height) return;
        }
        formats.push_back(std::move(format));
}

// One video from any renderer that carries a videoId.
bool add_video(const Json &renderer, std::vector<Video> &out) {
        Video video;
        video.id = renderer["videoId"].as_string();
        if (video.id.empty() || video.id.size() > 64) return false;
        for (const Video &seen : out) {
                if (seen.id == video.id) return false;
        }
        video.title = text_of(renderer["title"]);
        if (video.title.empty()) video.title = text_of(renderer["headline"]);
        video.channel = text_of(renderer["ownerText"]);
        if (video.channel.empty()) video.channel = text_of(renderer["longBylineText"]);
        video.duration = text_of(renderer["lengthText"]);
        video.thumbnail = thumbnail_of(renderer);
        video.description = text_of(renderer["descriptionSnippet"]);
        if (video.title.size() > 1024) video.title.resize(1024);
        out.push_back(std::move(video));
        return true;
}

// The client whose browse page carries the account. The built-in sign-in
// authorizes YouTube's TV client, and Google refuses the account token on the
// WEB client with HTTP 400 (badRequest), so the token only ever goes to the TV
// client. The device fields are the ones Google answered 200 to.
const char *kTvAgent =
        "Mozilla/5.0 (ChromiumStylePlatform TV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/121.0 Safari/537.36";
struct BrowseClient {
        const char *name;
        int id;
        const char *version;
        const char *device_make;
        const char *device_model;
        const char *os_name;
        const char *os_version;
};
const BrowseClient kBrowseClients[] = {
        { "TVHTML5", 7, "7.20250101.10.00", "Google", "Chromecast", "Android", "14" },
};

// One line of a reply, for an error that names what Google actually sent.
std::string body_line(const std::string &body) {
        std::string out = body.substr(0, 240);
        for (char &c : out) {
                if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        }
        return out;
}

const Json *best_height(const std::vector<const Json *> &formats, int max_height) {
        const Json *best = nullptr;
        for (const Json *format : formats) {
                const int height = (int)(*format)["height"].as_int(0);
                if (!best) {
                        best = format;
                        continue;
                }
                const int chosen = (int)(*best)["height"].as_int(0);
                if (better_height(height, chosen, max_height)) best = format;
        }
        return best;
}

} // namespace

bool parse_visitor(const std::string &body, std::string &out) {
        out.clear();
        std::string text = body;
        if (text.rfind(")]}'", 0) == 0) text.erase(0, 4);
        Json root = Json::parse(text);
        if (root.is_null()) return false;
        const Json &value = root[0][2][0][0][13];
        if (!value.is_string()) return false;
        out = value.as_string();
        return !out.empty();
}

bool parse_search(const std::string &body, std::vector<Video> &out, std::string &error) {
        error.clear();
        out.clear();
        Json root = Json::parse(body);
        if (root.is_null()) {
                error = "YouTube's search answer was not readable";
                return false;
        }
        std::vector<const Json *> renderers;
        walk(root, "videoRenderer", renderers);
        for (const Json *renderer : renderers) {
                Video video;
                video.id = (*renderer)["videoId"].as_string();
                if (video.id.empty()) continue;
                bool duplicate = false;
                for (const Video &seen : out) duplicate = duplicate || seen.id == video.id;
                if (duplicate) continue;
                video.title = text_of((*renderer)["title"]);
                video.channel = text_of((*renderer)["ownerText"]);
                if (video.channel.empty()) video.channel = text_of((*renderer)["longBylineText"]);
                video.duration = text_of((*renderer)["lengthText"]);
                video.thumbnail = thumbnail_of(*renderer);
                video.description = text_of((*renderer)["descriptionSnippet"]);
                out.push_back(std::move(video));
        }
        if (out.empty()) {
                error = "YouTube returned no videos for that search";
                return false;
        }
        return true;
}

// The TV browse page lists everything as a tile: the video id in `contentId`,
// the words in `tileMetadataRenderer`, the time in a thumbnail overlay.
void add_tile(const Json &tile, Feed &out) {
        const std::string id = tile["contentId"].as_string();
        if (id.size() < 6 || id.size() > 64) return;
        const std::string kind = tile["contentType"].as_string();
        const bool channel = kind == "TILE_CONTENT_TYPE_CHANNEL" || (kind.empty() && id.rfind("UC", 0) == 0);
        if (channel) {
                for (const std::string &known : out.channels) {
                        if (known == id) return;
                }
                out.channels.push_back(id);
                return;
        }
        if (!kind.empty() && kind != "TILE_CONTENT_TYPE_VIDEO") return;
        for (const Video &seen : out.videos) {
                if (seen.id == id) return;
        }
        const Json &meta = tile["metadata"]["tileMetadataRenderer"];
        Video video;
        video.id = id;
        video.title = text_of(meta["title"]);
        if (video.title.empty()) video.title = text_of(meta["headline"]);
        const Json &first_line = meta["lines"][0]["lineRenderer"]["items"];
        if (first_line.is_array() && first_line.size() > 0)
                video.channel = text_of(first_line[0]["lineItemRenderer"]["text"]);
        const Json &overlays = tile["header"]["tileHeaderRenderer"]["thumbnailOverlays"];
        if (overlays.is_array()) {
                for (const Json &overlay : overlays.elements()) {
                        const Json &time = overlay["thumbnailOverlayTimeStatusRenderer"]["text"];
                        const std::string shown = text_of(time);
                        if (!shown.empty()) video.duration = shown;
                }
        }
        const Json &thumbs = tile["header"]["tileHeaderRenderer"]["thumbnail"]["thumbnails"];
        if (thumbs.is_array() && thumbs.size() > 0) video.thumbnail = thumbs[thumbs.size() - 1]["url"].as_string();
        if (video.title.size() > 1024) video.title.resize(1024);
        if (video.title.empty()) video.title = id;
        out.videos.push_back(std::move(video));
}

bool parse_browse(const std::string &body, Feed &out) {
        out = Feed();
        Json root = Json::parse(body);
        if (root.is_null()) return false;
        std::vector<const Json *> videos;
        for (const char *key : { "videoRenderer", "gridVideoRenderer", "reelItemRenderer" }) walk(root, key, videos);
        for (const Json *renderer : videos) add_video(*renderer, out.videos);
        std::vector<const Json *> channels;
        for (const char *key : { "channelRenderer", "gridChannelRenderer" }) walk(root, key, channels);
        for (const Json *renderer : channels) {
                const std::string id = (*renderer)["channelId"].as_string();
                if (id.rfind("UC", 0) != 0 || id.size() > 64) continue;
                bool seen = false;
                for (const std::string &known : out.channels) seen = seen || known == id;
                if (!seen) out.channels.push_back(id);
        }
        std::vector<const Json *> tiles;
        walk(root, "tileRenderer", tiles);
        for (const Json *tile : tiles) add_tile(*tile, out);
        return !out.videos.empty() || !out.channels.empty();
}

bool parse_player(const std::string &body, Stream &out, std::string &error, int max_height) {
        error.clear();
        out = Stream();
        Json root = Json::parse(body);
        if (root.is_null()) {
                error = "YouTube's player answer was not readable";
                return false;
        }
        const std::string status = root["playabilityStatus"]["status"].as_string();
        if (status != "OK") {
                error = root["playabilityStatus"]["reason"].as_string("YouTube will not play this video without a sign-in");
                if (error.empty()) error = "YouTube will not play this video";
                return false;
        }
        const Json &details = root["videoDetails"];
        out.title = details["title"].as_string();
        out.live = details["isLive"].as_bool(false);
        out.user_agent = kWebAgent;

        std::vector<const Json *> muxed, video_only, audio_only;
        for (const char *list : { "formats", "adaptiveFormats" }) {
                for (const Json &format : root["streamingData"][list].elements()) {
                        if (format["url"].as_string().empty()) continue;
                        const std::string mime = format["mimeType"].as_string();
                        if (h264_mp4(mime) && mime.find("mp4a") != std::string::npos) muxed.push_back(&format);
                        else if (h264_mp4(mime)) video_only.push_back(&format);
                        else if (aac_mp4(mime)) audio_only.push_back(&format);
                }
        }
        for (const Json *format : muxed) {
                const int height = (int)(*format)["height"].as_int(0);
                if (height > 0 && height <= 1080)
                        remember_format(out.formats, {(*format)["url"].as_string(), out.user_agent, height, false});
        }
        const std::string manifest = root["streamingData"]["hlsManifestUrl"].as_string();
        if (!manifest.empty()) remember_format(out.formats, {manifest, out.user_agent, 0, true});
        if (const Json *best = best_height(muxed, max_height)) {
                out.url = (*best)["url"].as_string();
                out.height = (int)(*best)["height"].as_int(0);
        }
        if (out.url.empty()) {
                const Json *video = best_height(video_only, max_height);
                const Json *audio = nullptr;
                for (const Json *candidate : audio_only) {
                        const int itag = (int)(*candidate)["itag"].as_int(0);
                        if (itag == 140) {
                                audio = candidate;
                                break;
                        }
                        if (!audio) audio = candidate;
                }
                if (video && audio) {
                        out.video_url = (*video)["url"].as_string();
                        out.audio_url = (*audio)["url"].as_string();
                        out.height = (int)(*video)["height"].as_int(0);
                }
        }
        if (out.url.empty()) {
                out.hls = manifest;
                out.url = out.hls;
                if (!out.hls.empty()) {
                        out.video_url.clear();
                        out.audio_url.clear();
                        out.height = 0; // manifest variant not inspected
                }
        }
        if (!out.playable() && !out.needs_two_inputs()) {
                error = "YouTube offered no muxed H.264/AAC or HLS stream for this video";
                return false;
        }
        return true;
}

void search(const std::string &term, int limit, SearchDone done) {
        Json client = Json::object();
        client.set("clientName", "WEB");
        client.set("clientVersion", kClientVersion);
        client.set("hl", "en");
        client.set("gl", "US");
        Json context = Json::object();
        context.set("client", client);
        Json body = Json::object();
        body.set("context", context);
        body.set("query", term);
        http::Request request;
        request.method = "POST";
        request.url = std::string(kApi) + "search?prettyPrint=false";
        request.body = body.dump();
        request.headers = { "Content-Type: application/json", std::string("User-Agent: ") + kWebAgent,
                "X-YouTube-Client-Name: 1", std::string("X-YouTube-Client-Version: ") + kClientVersion,
                "Origin: https://www.youtube.com" };
        request.max_body = 8 * 1024 * 1024;
        http::send(request, [done, limit](http::Response &response) {
                std::vector<Video> videos;
                std::string error;
                if (!response.ok()) {
                        done(false, videos, response.error.empty() ? "YouTube did not answer" : response.error);
                        return;
                }
                if (!parse_search(response.body, videos, error)) {
                        done(false, videos, error);
                        return;
                }
                if (limit > 0 && (int)videos.size() > limit) videos.resize((size_t)limit);
                done(true, videos, std::string());
        });
}

void resolve(const std::string &video_id, int max_height, StreamDone done) {
        struct State {
                std::string video_id;
                int max_height = 0;
                StreamDone done;
                std::string visitor;
                size_t profile = 0;
                std::vector<Format> formats;
                Stream muxed;
                bool has_muxed = false;
                Stream hls;
                bool has_hls = false;
                std::string last_error;
                bool finished = false;
        };
        auto state = std::make_shared<State>();
        state->video_id = video_id;
        state->max_height = max_height;
        state->done = std::move(done);

        auto finish = [state](bool ok, Stream stream, const std::string &error) {
                if (state->finished) return;
                state->finished = true;
                if (ok) {
                        stream.formats = state->formats;
                        std::stable_sort(stream.formats.begin(), stream.formats.end(), [](const Format &a, const Format &b) {
                                if (a.hls != b.hls) return !a.hls;
                                return a.height > b.height;
                        });
                }
                state->done(ok, stream, error);
        };

        auto try_next = std::make_shared<std::function<void()>>();
        std::weak_ptr<std::function<void()>> weak_next = try_next;
        *try_next = [state, finish, weak_next]() {
                const auto try_next = weak_next.lock();
                if (!try_next || state->finished) return;
                if (state->profile >= sizeof(kProfiles) / sizeof(kProfiles[0])) {
                        if (state->has_muxed) {
                                finish(true, state->muxed, std::string());
                                return;
                        }
                        if (state->has_hls) {
                                finish(true, state->hls, std::string());
                                return;
                        }
                        finish(false, Stream(),
                                        state->last_error.empty()
                                                        ? "YouTube offered no muxed H.264/AAC or HLS stream for this video"
                                                        : state->last_error);
                        return;
                }
                const Profile &profile = kProfiles[state->profile++];
                Json client = Json::object();
                client.set("clientName", profile.name);
                client.set("clientVersion", profile.version);
                client.set("hl", "en");
                client.set("gl", "US");
                if (profile.device_make) client.set("deviceMake", profile.device_make);
                if (profile.device_model) client.set("deviceModel", profile.device_model);
                if (profile.os_name) client.set("osName", profile.os_name);
                if (profile.os_version) client.set("osVersion", profile.os_version);
                if (profile.sdk > 0) client.set("androidSdkVersion", profile.sdk);
                client.set("userAgent", profile.user_agent);
                if (!state->visitor.empty()) client.set("visitorData", state->visitor);
                Json context = Json::object();
                context.set("client", client);
                Json body = Json::object();
                body.set("context", context);
                body.set("videoId", state->video_id);
                body.set("contentCheckOk", true);
                body.set("racyCheckOk", true);

                http::Request request;
                request.method = "POST";
                request.url = std::string(kApi) + "player?prettyPrint=false";
                request.body = body.dump();
                request.headers = { "Content-Type: application/json",
                        std::string("User-Agent: ") + profile.user_agent,
                        "X-YouTube-Client-Name: " + std::to_string(profile.id),
                        std::string("X-YouTube-Client-Version: ") + profile.version,
                        "Origin: https://www.youtube.com" };
                if (!state->visitor.empty()) request.headers.push_back("X-Goog-Visitor-Id: " + state->visitor);
                request.max_body = 8 * 1024 * 1024;
                http::send(request, [state, profile, finish, try_next](http::Response &response) {
                        if (state->finished) return;
                        if (!response.ok()) {
                                state->last_error = response.error.empty() ? "YouTube did not answer" : response.error;
                                (*try_next)();
                                return;
                        }
                        Stream stream;
                        std::string error;
                        if (!parse_player(response.body, stream, error, state->max_height)) {
                                state->last_error = error;
                                (*try_next)();
                                return;
                        }
                        stream.user_agent = profile.user_agent;
                        for (Format &format : stream.formats) {
                                format.user_agent = profile.user_agent;
                                remember_format(state->formats, format);
                        }
                        if (!stream.hls.empty()) {
                                if (!state->has_hls) {
                                        state->hls = stream;
                                        state->has_hls = true;
                                }
                                (*try_next)(); // prefer a muxed MP4 this player can seek
                                return;
                        }
                        if (!stream.url.empty()) {
                                if (!state->has_muxed || better_height(stream.height, state->muxed.height, state->max_height)) {
                                        state->muxed = stream;
                                        state->has_muxed = true;
                                }
                                (*try_next)(); // another client may still offer HLS
                                return;
                        }
                        // Separate video and audio: keep trying for a muxed or HLS copy.
                        state->last_error =
                                        "YouTube offered only separate video and audio streams for this video";
                        (*try_next)();
                });
        };

        if (!g_visitor.empty()) {
                state->visitor = g_visitor;
                (*try_next)();
                return;
        }
        http::Request visitor_request;
        visitor_request.url = "https://www.youtube.com/sw.js_data";
        visitor_request.headers = { std::string("User-Agent: ") + kWebAgent, "Cookie: SOCS=CAI" };
        visitor_request.max_body = 1024 * 1024;
        http::send(visitor_request, [state, try_next](http::Response &response) {
                std::string visitor;
                if (response.ok() && parse_visitor(response.body, visitor)) {
                        g_visitor = visitor;
                        state->visitor = visitor;
                }
                (*try_next)();
        });
}

namespace {

void merge_videos(std::vector<Video> &into, const std::vector<Video> &from) {
        for (const Video &video : from) {
                bool seen = false;
                for (const Video &known : into) seen = seen || known.id == video.id;
                if (!seen) into.push_back(video);
        }
}

} // namespace

void subscriptions(const std::string &access_token, int limit, FeedDone done) {
        if (access_token.empty()) {
                Feed empty;
                done(false, empty, "No account token. Sign in first.");
                return;
        }
        struct State {
                std::string token;
                int limit = 24;
                FeedDone done;
                Feed feed;
                std::string error;
                size_t client = 0;
                size_t channel = 0;
                int stage = 0; // 0 subscriptions page, 1 account channel list, 2 channel videos
                bool finished = false;
        };
        auto state = std::make_shared<State>();
        state->token = access_token;
        state->limit = limit > 0 ? limit : 24;
        state->done = std::move(done);

        auto finish = [state](bool ok) {
                if (state->finished) return;
                state->finished = true;
                if ((int)state->feed.videos.size() > state->limit)
                        state->feed.videos.resize((size_t)state->limit);
                if (!ok && state->error.empty())
                        state->error = "Google listed no subscriptions for this account.";
                state->done(ok, state->feed, ok ? std::string() : state->error);
        };

        // One browse call. The account token travels in the Authorization header
        // only, never in the URL or the body.
        using Ask = std::function<void(const std::string &, const std::string &, size_t, std::function<void(bool, Feed)>)>;
        auto ask = std::make_shared<Ask>();
        *ask = [state](const std::string &browse_id, const std::string &params, size_t index,
                        std::function<void(bool, Feed)> then) {
                const BrowseClient client = kBrowseClients[index];
                // The whole context a TV client sends. Google rejected an
                // unqualified request with HTTP 400 (badRequest).
                Json head = Json::object();
                head.set("clientName", client.name);
                head.set("clientVersion", client.version);
                head.set("hl", "en");
                head.set("gl", "US");
                head.set("userAgent", kTvAgent);
                head.set("deviceMake", client.device_make);
                head.set("deviceModel", client.device_model);
                head.set("osName", client.os_name);
                head.set("osVersion", client.os_version);
                Json context = Json::object();
                context.set("client", head);
                Json body = Json::object();
                body.set("context", context);
                body.set("browseId", browse_id);
                if (!params.empty()) body.set("params", params);
                http::Request request;
                request.method = "POST";
                request.url = std::string(kApi) + "browse?prettyPrint=false";
                request.body = body.dump();
                request.headers = { "Content-Type: application/json",
                        std::string("User-Agent: ") + kTvAgent,
                        "X-YouTube-Client-Name: " + std::to_string(client.id),
                        std::string("X-YouTube-Client-Version: ") + client.version,
                        "Origin: https://www.youtube.com",
                        "Accept-Language: en-US,en;q=0.9",
                        "Authorization: Bearer " + state->token };
                request.max_body = 4 * 1024 * 1024;
                http::send(request, [state, browse_id, client, then](http::Response &response) {
                        Feed page;
                        if (!response.ok()) {
                                // The whole reply goes to the log, so the reason
                                // and the domain of a refusal are never hidden.
                                platform::log("youtube_account: browse %s (%s) HTTP %d body %s",
                                        browse_id.c_str(), client.name, response.status,
                                        (response.error.empty() ? response.body : response.error).c_str());
                                const Json j = Json::parse(response.body);
                                const Json &first = j["error"]["errors"][(size_t)0];
                                const std::string reason = first["reason"].as_string();
                                const std::string domain = first["domain"].as_string();
                                const std::string message = j["error"]["message"].as_string();
                                state->error = "browse " + browse_id + " (" + client.name + ") HTTP " +
                                        std::to_string(response.status) +
                                        (reason.empty() ? std::string() : " " + reason) +
                                        (domain.empty() ? std::string() : " / " + domain) +
                                        (message.empty() ? std::string() : ": " + message);
                                then(false, page);
                                return;
                        }
                        if (parse_browse(response.body, page)) {
                                platform::log("youtube_account: browse %s (%s) HTTP %d, %zu videos, %zu channels",
                                        browse_id.c_str(), client.name, response.status,
                                        page.videos.size(), page.channels.size());
                        } else {
                                platform::log("youtube_account: browse %s (%s) HTTP %d with no videos or channels, %zu bytes",
                                        browse_id.c_str(), client.name, response.status, response.body.size());
                                state->error = "browse " + browse_id + " (" + client.name +
                                        ") answered with no videos or channels";
                                then(false, page);
                                return;
                        }
                        then(true, page);
                });
        };

        auto run = std::make_shared<std::function<void()>>();
        *run = [state, ask, run, finish]() {
                if (state->finished) return;
                auto keep_channels = [state](const Feed &page) {
                        for (const std::string &id : page.channels) {
                                bool seen = false;
                                for (const std::string &known : state->feed.channels) seen = seen || known == id;
                                if (!seen) state->feed.channels.push_back(id);
                        }
                };
                // 1. The account's own subscriptions page: the first choice.
                if (state->stage == 0) {
                        state->stage = 1;
                        (*ask)("FEsubscriptions", "", 0, [state, run, finish, keep_channels](bool ok, Feed page) {
                                if (state->finished) return;
                                if (ok && !page.videos.empty()) {
                                        merge_videos(state->feed.videos, page.videos);
                                        finish(true);
                                        return;
                                }
                                if (ok) keep_channels(page);
                                (*run)();
                        });
                        return;
                }
                // 2. The channel list of the signed-in account.
                if (state->stage == 1) {
                        state->stage = 2;
                        (*ask)("FEchannels", "", 0, [state, run, finish, keep_channels](bool ok, Feed page) {
                                if (state->finished) return;
                                if (ok) {
                                        if (!page.videos.empty()) {
                                                merge_videos(state->feed.videos, page.videos);
                                                finish(true);
                                                return;
                                        }
                                        keep_channels(page);
                                }
                                (*run)();
                        });
                        return;
                }
                // 3. Each named channel's own page, in the order it was listed.
                const size_t channel_cap = std::min<size_t>(state->feed.channels.size(), 8);
                if (state->channel >= channel_cap || (int)state->feed.videos.size() >= state->limit) {
                        finish(!state->feed.videos.empty());
                        return;
                }
                (*ask)(state->feed.channels[state->channel++], "", 0,
                        [state, run, finish](bool ok, Feed page) {
                                if (state->finished) return;
                                if (ok) merge_videos(state->feed.videos, page.videos);
                                (*run)();
                        });
        };
        (*run)();
}

} // namespace youtube
