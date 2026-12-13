#include "images.h"

#include "artwork.h"

#include "../core/diagnostics.h"
#include "../core/system_profile.h"
#include "../platform/platform.h"
#include "../platform/threads.h"
#include "http.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#if defined(PRISM_SWITCH)
// The Switch build decodes WebP with libwebp instead of FFmpeg. FFmpeg here
// would only serve posters, and an NRO is loaded whole into memory, so the
// 14 MB it adds is a poor trade (the video path adds it back in phase 2).
#include <webp/decode.h>
#endif

#if !defined(STREMIO_NO_FFMPEG) && !defined(STREMIO_NO_IMAGE_FFMPEG) && !defined(PRISM_SWITCH)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#endif

#include <cstring>
#include <deque>
#include <unordered_map>

namespace images {
namespace {

const int MAX_WIDTH = 640;          // a card is ~300 px; a backdrop is stretched
const size_t MAX_TEXTURES = 160;
// PS4 Piglet's flexible memory is configured to 170 MB (platform_ps4.cpp),
// shared with the UI and any video frame texture. A 640 x 960 poster is 2.4 MB
// as RGBA, so the old "160 textures" cap could claim ~390 MB and make the
// player's 1920 x 1088 frame upload fail with no GL error check (1.8.5). Cap
// the cache by bytes as well: the start-up profile picks the limit (96 MB on
// the PS4), and the player releases it entirely before opening a stream.
size_t texture_limit() {
	const int mb = system_profile::values().art_cache_mb;
	return (size_t)std::max(32, mb) * 1024 * 1024;
}
const size_t MAX_FAILED = 160;
const size_t MAX_LOADING = 8;      // includes decoded images waiting for upload
const int UPLOADS_PER_FRAME = 2;    // avoid frame hitches
// Limits checked before decoding: a small file can claim a huge picture.
const size_t MAX_FILE = 16 * 1024 * 1024;
const int MAX_SIDE = 8192;
const int64_t MAX_PIXELS = 4096LL * 4096; // 64 MB as RGBA

bool size_ok(int w, int h) {
	return w > 0 && h > 0 && w <= MAX_SIDE && h <= MAX_SIDE && (int64_t)w * h <= MAX_PIXELS;
}

struct Decoded {
	int width = 0, height = 0;
	std::vector<uint8_t> rgba;
};

struct Entry {
	State state = State::LOADING;
	Texture texture;
	size_t bytes = 0;
	uint64_t last_used = 0;
};

std::unordered_map<std::string, Entry> g_entries;
std::deque<std::pair<std::string, std::shared_ptr<Decoded>>> g_pending;
uint64_t g_frame = 0;
size_t g_loading = 0;
size_t g_bytes = 0;
bool g_playback = false;
int g_playback_depth = 0; // nested leases keep the first begin/last end only
// Requests started before begin_playback() must not add a second copy of a
// URL that Home restarted after the player closed. Each request captures the
// epoch; begin_playback() invalidates all older callbacks.
uint64_t g_epoch = 0;
const Texture INVALID;

// Counters for the log: what a screen needed, and where each picture came
// from. The first picture's time is measured from the first request.
struct Counters {
	int requests = 0; // HTTP downloads started
	int disk = 0;     // pictures read from the data folder instead
	int ready = 0;
	int failed = 0;
	double started = -1;
	double first_ready = -1;
} g_stats;
double g_last_report = 0;
int g_reported_ready = -1;

// Saved pictures are read and decoded off the main loop, one small worker.
// Results arrive here and are uploaded by update() like a download.
struct DiskJob {
	std::string url;
	std::string file; // a path, or an "artfile:" pseudo URL
	uint64_t epoch = 0;
};

struct DiskDone {
	std::string url;
	std::shared_ptr<Decoded> image;
	uint64_t epoch = 0;
};

struct DiskWork {
	threads::Mutex lock;
	threads::CondVar ready;
	std::deque<DiskJob> jobs;
	std::deque<DiskDone> done;
	bool started = false;
};

DiskWork &disk_work() {
	static DiskWork w;
	return w;
}

// Halves the image (2x2 box filter) until it is at most MAX_WIDTH wide.
void shrink(Decoded &img) {
	while (img.width > MAX_WIDTH && img.width >= 2 && img.height >= 2) {
		const int w = img.width / 2, h = img.height / 2;
		std::vector<uint8_t> out((size_t)w * h * 4);
		for (int y = 0; y < h; y++) {
			const uint8_t *r0 = &img.rgba[(size_t)(2 * y) * img.width * 4];
			const uint8_t *r1 = &img.rgba[(size_t)(2 * y + 1) * img.width * 4];
			uint8_t *o = &out[(size_t)y * w * 4];
			for (int x = 0; x < w; x++) {
				for (int c = 0; c < 4; c++) {
					o[x * 4 + c] = (uint8_t)((r0[x * 8 + c] + r0[x * 8 + 4 + c] + r1[x * 8 + c] + r1[x * 8 + 4 + c] + 2) / 4);
				}
			}
		}
		img.width = w;
		img.height = h;
		img.rgba.swap(out);
	}
}

// WebP, which stb_image can't read (metahub serves newer posters as WebP):
// FFmpeg's decoder takes the whole RIFF file as one packet.
bool decode_webp(const std::string &data, Decoded &out) {
#if defined(PRISM_SWITCH)
	if (data.size() < 12 || memcmp(data.data(), "RIFF", 4) != 0 || memcmp(data.data() + 8, "WEBP", 4) != 0) return false;
	int w = 0, h = 0;
	if (!WebPGetInfo((const uint8_t *)data.data(), data.size(), &w, &h)) return false;
	if (!size_ok(w, h)) return false;
	uint8_t *rgba = WebPDecodeRGBA((const uint8_t *)data.data(), data.size(), &w, &h);
	if (!rgba) return false;
	out.width = w;
	out.height = h;
	out.rgba.assign(rgba, rgba + (size_t)w * h * 4);
	WebPFree(rgba);
	return true;
#elif defined(STREMIO_NO_FFMPEG) || defined(STREMIO_NO_IMAGE_FFMPEG)
	(void)data;
	(void)out;
	return false; // this build keeps artwork on stb; the player may still use FFmpeg
#else
	if (data.size() < 12 || memcmp(data.data(), "RIFF", 4) != 0 || memcmp(data.data() + 8, "WEBP", 4) != 0) return false;
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_WEBP);
	if (!codec) return false;
	AVCodecContext *ctx = avcodec_alloc_context3(codec);
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	bool ok = false;
	if (ctx && packet && frame) {
		ctx->thread_count = 1;
		ctx->max_pixels = MAX_PIXELS; // FFmpeg refuses larger frames before allocating them
		if (avcodec_open2(ctx, codec, nullptr) == 0 && av_new_packet(packet, (int)data.size()) == 0) {
			memcpy(packet->data, data.data(), data.size());
			int err = avcodec_send_packet(ctx, packet);
			if (err == 0) err = avcodec_receive_frame(ctx, frame);
			if (err == AVERROR(EAGAIN) && avcodec_send_packet(ctx, nullptr) == 0) err = avcodec_receive_frame(ctx, frame);
			const int w = frame->width, h = frame->height;
			SwsContext *sws = err == 0 && size_ok(w, h) ? sws_getContext(w, h, (AVPixelFormat)frame->format, w, h, AV_PIX_FMT_RGBA,
														   SWS_BILINEAR, nullptr, nullptr, nullptr)
													   : nullptr;
			if (sws) {
				out.width = w;
				out.height = h;
				// sws_scale writes whole SIMD blocks: with a stride of exactly
				// w * 4 the last row can run past the end of the buffer and
				// corrupt the heap (seen with WebP posters on desktop). Give
				// every row a 64-byte-aligned stride plus slack, then pack the
				// rows tightly.
				const size_t row = (size_t)w * 4;
				const size_t padded = ((row + 63) / 64) * 64;
				out.rgba.assign(padded * h + 64, 0);
				uint8_t *dst[4] = { out.rgba.data() };
				int stride[4] = { (int)padded };
				ok = sws_scale(sws, frame->data, frame->linesize, 0, h, dst, stride) == h;
				sws_freeContext(sws);
				if (ok && padded != row) {
					std::vector<uint8_t> packed(row * h);
					for (int y = 0; y < h; y++) memcpy(&packed[(size_t)y * row], &out.rgba[(size_t)y * padded], row);
					out.rgba.swap(packed);
				}
			}
		}
	}
	av_frame_free(&frame);
	av_packet_free(&packet);
	avcodec_free_context(&ctx);
	return ok;
#endif
}

// One decode path for a download and for a saved file. Worker thread.
bool decode_bytes(const std::string &data, Decoded &out) {
	int w = 0, h = 0, n = 0;
	const bool stb = stbi_info_from_memory((const stbi_uc *)data.data(), (int)data.size(), &w, &h, &n);
	if (stb && !size_ok(w, h)) return false;
	uint8_t *px = !stb ? nullptr : stbi_load_from_memory((const stbi_uc *)data.data(), (int)data.size(), &w, &h, &n, 4);
	if (px) {
		out.width = w;
		out.height = h;
		out.rgba.assign(px, px + (size_t)w * h * 4);
		stbi_image_free(px);
	} else if (!decode_webp(data, out)) {
		return false;
	}
	shrink(out);
	return true;
}

// The single disk worker. It only reads and decodes; the main thread uploads.
void *disk_main(void *) {
	DiskWork &w = disk_work();
	for (;;) {
		DiskJob job;
		{
			threads::Lock guard(w.lock);
			while (w.jobs.empty()) w.ready.wait(w.lock);
			job = w.jobs.front();
			w.jobs.pop_front();
		}
		auto img = std::make_shared<Decoded>();
		std::string data;
		const bool ok = artwork::read_cached(job.file, data) && decode_bytes(data, *img);
		DiskDone result;
		result.url = job.url;
		result.image = ok ? img : nullptr;
		result.epoch = job.epoch;
		{
			threads::Lock guard(w.lock);
			w.done.push_back(std::move(result));
		}
	}
	return nullptr;
}

void start_disk_worker() {
	DiskWork &w = disk_work();
	if (w.started) return;
	w.started = true;
	if (!threads::start(disk_main, nullptr, 512 * 1024, "prism-art")) {
		platform::log("images: disk worker could not start; pictures will download");
		w.started = false;
	}
}

void enqueue_disk(const std::string &url, const std::string &file) {
	DiskWork &w = disk_work();
	DiskJob job;
	job.url = url;
	job.file = file;
	job.epoch = g_epoch;
	{
		threads::Lock guard(w.lock);
		w.jobs.push_back(std::move(job));
	}
	w.ready.notify_one();
}

// Reports the numbers the owner asked for: time to the first picture and how
// many a screen loaded. One line per change at most twice a second.
void report() {
	const double now = platform::now();
	if (g_stats.first_ready < 0 && g_stats.ready > 0 && g_stats.started >= 0) {
		g_stats.first_ready = now - g_stats.started;
		platform::log("art: first picture %.2f s after the first request", g_stats.first_ready);
	}
	if (g_stats.ready == g_reported_ready) return;
	if (now - g_last_report < 0.5 && g_reported_ready >= 0) return;
	g_reported_ready = g_stats.ready;
	g_last_report = now;
	platform::log("art: %d pictures ready (%d from disk, %d downloaded), %d failed, %zu saved on disk", g_stats.ready,
			g_stats.disk, g_stats.requests, g_stats.failed, artwork::cached_count());
}

void start(const std::string &url, const std::vector<std::string> &headers, const std::string &title) {
	g_entries[url].last_used = g_frame;
	g_loading++;
	if (g_stats.started < 0) {
		g_stats.started = platform::now();
		g_last_report = g_stats.started;
	}
	// A picture already saved is read from disk and never requested again.
	std::string file;
	if (artwork::is_file_url(url)) {
		file = url;
	} else {
		file = artwork::cached_file(url);
	}
	if (!file.empty()) {
		g_stats.disk++;
		start_disk_worker();
		enqueue_disk(url, file);
		return;
	}
	g_stats.requests++;
	const uint64_t epoch = g_epoch;
	http::Request request;
	request.url = url;
	request.headers = headers;
	request.max_body = MAX_FILE;
	http::send(
			request,
			[url, epoch](http::Response &res) {
				auto decoded = std::static_pointer_cast<Decoded>(res.payload);
				if (g_playback || epoch != g_epoch) { // stale before/after playback
					if (g_loading > 0) g_loading--;
					return;
				}
				if (!res.ok() || !decoded) {
					g_entries[url].state = State::FAILED;
					if (g_loading > 0) g_loading--;
					g_stats.failed++;
					return;
				}
				g_pending.emplace_back(url, decoded);
			},
			[url, title](http::Response &res) { // worker thread: decode + shrink + save
				if (!res.ok()) {
					return;
				}
				auto img = std::make_shared<Decoded>();
				if (!decode_bytes(res.body, *img)) {
					res.error = "image decode failed";
					return;
				}
				artwork::store(url, title, res.body);
				res.body.clear();
				res.payload = img;
			});
}

} // namespace

const Texture &get(const std::string &url, State *state) { return get(url, {}, state); }

const Texture &get(const std::string &url, const std::vector<std::string> &headers, State *state) {
	if (url.empty()) {
		if (state) *state = State::FAILED;
		return INVALID;
	}
	if (g_playback) { // no artwork is drawn in the player; don't refill the cache
		if (state) *state = State::LOADING;
		return INVALID;
	}
	auto it = g_entries.find(url);
	if (it == g_entries.end()) {
		if (g_loading < MAX_LOADING) start(url, headers, std::string());
		if (state) *state = State::LOADING;
		return INVALID;
	}
	it->second.last_used = g_frame;
	if (state) *state = it->second.state;
	return it->second.state == State::READY ? it->second.texture : INVALID;
}

const Texture &first(const std::vector<std::string> &urls, const std::vector<std::string> &headers) {
	return first(urls, headers, std::string());
}

const Texture &first(const std::vector<std::string> &urls, const std::vector<std::string> &headers,
		const std::string &title) {
	if (g_playback) return INVALID;
	for (const std::string &url : urls) {
		if (url.empty()) continue;
		State state;
		auto it = g_entries.find(url);
		if (it == g_entries.end()) {
			if (g_loading >= MAX_LOADING) return INVALID; // a later frame starts it
			start(url, headers, title);
			return INVALID; // wait before trying fallbacks
		}
		it->second.last_used = g_frame;
		state = it->second.state;
		if (state == State::READY) return it->second.texture;
		if (state == State::LOADING) return INVALID; // wait before trying fallbacks
	}
	return INVALID;
}

void update() {
	g_frame++;
	artwork::flush();
	if (g_playback) return;
	// Decoded saved pictures arrive from the disk worker.
	{
		DiskWork &w = disk_work();
		threads::Lock guard(w.lock);
		while (!w.done.empty() && g_pending.size() < MAX_LOADING) {
			auto job = w.done.front();
			w.done.pop_front();
			// A picture decoded across begin_playback() would recreate the cache
			// entry the player released, and upload a texture nothing frees. The
			// epoch rules it out, exactly like the HTTP path.
			if (job.epoch != g_epoch) {
				if (g_loading > 0) g_loading--;
				continue;
			}
			auto entry = g_entries.find(job.url);
			if (job.image) {
				g_pending.emplace_back(job.url, job.image);
			} else {
				if (entry != g_entries.end()) entry->second.state = State::FAILED;
				g_stats.failed++;
				if (g_loading > 0) g_loading--;
			}
		}
	}
	for (int i = 0; i < UPLOADS_PER_FRAME && !g_pending.empty(); i++) {
		auto job = g_pending.front();
		g_pending.pop_front();
		Entry &e = g_entries[job.first];
		const size_t bytes = (size_t)job.second->width * job.second->height * 4;
		e.texture = make_texture(job.second->width, job.second->height, job.second->rgba.data());
		if (!e.texture.valid()) {
			// Out of GPU memory: remember the failure instead of asking for the
			// same picture every frame, and say so once with sanitized numbers.
			platform::log("images: %dx%d texture failed; cache %zu textures, %.1f MB", job.second->width,
					job.second->height, g_entries.size(), g_bytes / (1024.0 * 1024.0));
			e.state = State::FAILED;
			g_stats.failed++;
		} else {
			e.state = State::READY;
			e.bytes = bytes;
			g_bytes += bytes;
			g_stats.ready++;
		}
		if (g_loading > 0) g_loading--;
	}
	report();
	// Evict old textures and negative cache entries independently.
	for (State state : { State::READY, State::FAILED }) {
		const size_t limit = state == State::READY ? MAX_TEXTURES : MAX_FAILED;
		size_t count = 0;
		for (const auto &kv : g_entries) count += kv.second.state == state;
		while (count > limit || (state == State::READY && g_bytes > texture_limit())) {
			auto oldest = g_entries.end();
			for (auto it = g_entries.begin(); it != g_entries.end(); ++it) {
				if (it->second.state == state && (oldest == g_entries.end() || it->second.last_used < oldest->second.last_used)) {
					oldest = it;
				}
			}
			if (oldest == g_entries.end() || oldest->second.last_used + 2 > g_frame) break;
			if (state == State::READY) {
				glDeleteTextures(1, &oldest->second.texture.id);
				g_bytes -= oldest->second.bytes;
			}
			g_entries.erase(oldest);
			count--;
		}
	}
}

void begin_playback() {
	if (g_playback_depth++ > 0) return;
	g_playback = true;
	g_epoch++;
	size_t released = 0, loading = g_loading;
	for (const auto &kv : g_entries) {
		if (kv.second.state != State::READY) continue;
		glDeleteTextures(1, &kv.second.texture.id);
		released++;
	}
	const double mb = g_bytes / (1024.0 * 1024.0);
	const size_t dropped = g_pending.size();
	g_entries.clear();
	g_pending.clear();
	// Pending decodes already counted in g_loading. update() will not run for
	// them, so release their slots here; in-flight HTTP callbacks still
	// decrement themselves when they arrive.
	g_loading = dropped >= g_loading ? 0 : g_loading - dropped;
	g_bytes = 0;
	platform::log("playback: released %zu artwork textures (%.1f MB); %zu downloads in flight, %zu decodes dropped",
			released, mb, loading, dropped);
	diagnostics::record(diagnostics::Event::ImageCache, (int)released, (int)(mb * 10.0), (int)loading);
}

void end_playback() {
	if (g_playback_depth == 0 || --g_playback_depth > 0) return;
	g_playback = false;
	platform::log("playback: image cache resumed");
	diagnostics::record(diagnostics::Event::ImageCache, 0, 0, 0);
}

Stats stats() {
	Stats out;
	out.requests = g_stats.requests;
	out.disk_hits = g_stats.disk;
	out.ready = g_stats.ready;
	out.failed = g_stats.failed;
	out.first_ready_seconds = g_stats.first_ready;
	return out;
}

} // namespace images
