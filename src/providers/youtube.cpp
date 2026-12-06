#include "youtube.h"

#include "../net/http.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cstddef>

namespace youtube {
namespace {

const char *kWebAgent =
                "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 "
                "Safari/537.36";
const char *kClientVersion = "2.20250923.01.00";
const char *kApi = "https://www.youtube.com/youtubei/v1/";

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

const Json *best_height(const std::vector<const Json *> &formats, int max_height) {
        const Json *best = nullptr;
        for (const Json *format : formats) {
                const int height = (int)(*format)["height"].as_int(0);
                if (!best) {
                        best = format;
                        continue;
                }
                const int chosen = (int)(*best)["height"].as_int(0);
                const bool fits = height > 0 && height <= max_height;
                const bool chosen_fits = chosen > 0 && chosen <= max_height;
                if (fits && (!chosen_fits || height > chosen)) best = format;
                else if (!fits && !chosen_fits && height > 0 && (chosen == 0 || height < chosen)) best = format;
        }
        return best;
}

} // namespace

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
                out.hls = root["streamingData"]["hlsManifestUrl"].as_string();
                out.url = out.hls;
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
        Json client = Json::object();
        client.set("clientName", "WEB");
        client.set("clientVersion", kClientVersion);
        client.set("hl", "en");
        client.set("gl", "US");
        Json context = Json::object();
        context.set("client", client);
        Json body = Json::object();
        body.set("context", context);
        body.set("videoId", video_id);
        body.set("contentCheckOk", true);
        body.set("racyCheckOk", true);
        http::Request request;
        request.method = "POST";
        request.url = std::string(kApi) + "player?prettyPrint=false";
        request.body = body.dump();
        request.headers = { "Content-Type: application/json", std::string("User-Agent: ") + kWebAgent,
                "X-YouTube-Client-Name: 1", std::string("X-YouTube-Client-Version: ") + kClientVersion,
                "Origin: https://www.youtube.com" };
        request.max_body = 8 * 1024 * 1024;
        http::send(request, [done, max_height](http::Response &response) {
                Stream stream;
                std::string error;
                if (!response.ok()) {
                        done(false, stream, response.error.empty() ? "YouTube did not answer" : response.error);
                        return;
                }
                if (!parse_player(response.body, stream, error, max_height)) {
                        done(false, stream, error);
                        return;
                }
                done(true, stream, std::string());
        });
}

} // namespace youtube
