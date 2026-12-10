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

} // namespace youtube
