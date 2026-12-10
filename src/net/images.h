// Remote artwork: downloaded and decoded (stb_image) on HTTP worker threads,
// uploaded as textures on the main thread, kept in an LRU cache.
#pragma once

#include "../render/renderer.h"

#include <string>
#include <vector>

namespace images {

enum class State { LOADING, READY, FAILED };

// Returns the texture for `url` if it's ready; otherwise starts loading it
// (once) and returns an invalid texture. Call every frame for visible items.
// `headers` are sent with the request (provider artwork needs their token in
// a header); the URL stays the cache key, so a token never enters it.
const Texture &get(const std::string &url, State *state = nullptr);
const Texture &get(const std::string &url, const std::vector<std::string> &headers, State *state = nullptr);

// First ready texture among `urls` (artwork fallbacks, best first); keeps
// loading the next candidate while earlier ones fail. `title` names the
// picture in the on-disk cache, so another title with the same name can reuse
// it (see net/artwork.h).
const Texture &first(const std::vector<std::string> &urls, const std::vector<std::string> &headers = {});
const Texture &first(const std::vector<std::string> &urls, const std::vector<std::string> &headers,
		const std::string &title);

// What the cache did so far: pictures ready, how many came from the data
// folder instead of the network, and seconds until the first one was ready.
struct Stats {
	int requests = 0;
	int disk_hits = 0;
	int ready = 0;
	int failed = 0;
	double first_ready_seconds = -1;
};
Stats stats();

// Uploads decoded images (a few per frame) and evicts old ones. Main thread.
void update();

// Playback owns the GPU while a video plays. 1.8.5's unified Home filled this
// cache with posters from every service; those textures stayed resident while
// the player allocated its own 1080p frame, and on PS4 the upload failed
// silently (audio played over a black picture). begin_playback releases the
// artwork textures and holds new uploads until end_playback, so the player
// starts with the GPU memory it needs. Main thread.
void begin_playback();
void end_playback();

// RAII form for the player: the darkest region of the screen stack owns the
// lease, and destruction restores the cache even if construction failed.
class PlaybackLease {
public:
	PlaybackLease() { begin_playback(); }
	~PlaybackLease() { end_playback(); }
	PlaybackLease(const PlaybackLease &) = delete;
	PlaybackLease &operator=(const PlaybackLease &) = delete;
};

} // namespace images
