// YouTube data layer, adapted from PlayTubePS4's InnerTube client and stream
// selection (GPL-3.0, LowganDev/PlaytubePS4). Prism keeps its own HTTP and
// player stack; this adapter returns a single muxed H.264/AAC URL or an HLS
// manifest that the existing FFmpeg backend can open.
#pragma once

#include "../core/json.h"

#include <functional>
#include <string>
#include <vector>

namespace youtube {

struct Video {
        std::string id, title, channel, duration, thumbnail, description;
};

// Only independently playable, already-offered muxed or HLS routes.
struct Format {
        std::string url, user_agent;
        int height = 0; // unknown for an uninspected HLS manifest
        bool hls = false;
};

struct Stream {
        std::string url;      // muxed H.264/AAC, or the HLS manifest
        std::string hls;
        std::string video_url; // separate video, present when only adaptive exists
        std::string audio_url; // separate AAC audio paired with video_url
        std::string user_agent;
        std::string title;
        int height = 0;
        bool live = false;
        std::vector<Format> formats; // one playable option per known resolution, plus HLS
        bool needs_two_inputs() const { return !video_url.empty() && !audio_url.empty(); }
        bool playable() const { return !url.empty() || !hls.empty(); }
};

// Pure parsers, unit tested against captured InnerTube replies.
bool parse_search(const std::string &body, std::vector<Video> &out, std::string &error);
// Reads the visitor id from YouTube's `sw.js_data` reply. A player request
// without it is refused with LOGIN_REQUIRED by every InnerTube client.
bool parse_visitor(const std::string &body, std::string &out);
bool parse_player(const std::string &body, Stream &out, std::string &error, int max_height = 720);

// A browse reply: the videos the page lists, and the channels it names when
// the page is a list of channels rather than a list of videos.
struct Feed {
        std::vector<Video> videos;
        std::vector<std::string> channels;
};

// True when a browse reply names at least one video or one channel. Never
// reports an error for a signed-out or empty page: the caller decides.
bool parse_browse(const std::string &body, Feed &out);

using SearchDone = std::function<void(bool ok, std::vector<Video> &videos, const std::string &error)>;
using StreamDone = std::function<void(bool ok, Stream &stream, const std::string &error)>;
using FeedDone = std::function<void(bool ok, Feed &feed, const std::string &error)>;

// Live InnerTube requests. `term` is sent in the JSON body, never in a URL.
void search(const std::string &term, int limit, SearchDone done);
void resolve(const std::string &video_id, int max_height, StreamDone done);
// The signed-in account's subscriptions: the `FEsubscriptions` browse page with
// `access_token` as a bearer credential. When the page names channels but no
// videos, each named channel is browsed for its own videos. An error names the
// exact call, its status and the first line of its body.
void subscriptions(const std::string &access_token, int limit, FeedDone done);

} // namespace youtube
