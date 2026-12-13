// Switch video backend, phase 2: FFmpeg on the console's decoder (NVDEC).
//
// One seam only: open a local file, decode it with the hardware decoder that
// devkitPro's switch-ffmpeg portlib carries (AV_HWDEVICE_TYPE_NVTEGRA, the
// Tegra NVDEC), convert each frame to RGBA and upload it through the same
// Texture path the other backends use. There is no network input and no audio
// output yet; both are the next steps (see docs/SWITCH.md).
//
// Why the frames are copied: nvtegra hands out NV12 frames in NVMAP memory.
// Drawing them without a copy needs an EGLImage import and an external-OES
// sampler, and that is the one part no cloud machine can test. The transfer
// below (av_hwframe_transfer_data) is the portable path and is what phase 3
// will replace with the zero-copy import.
//
// The decoder runs on its own thread; update() uploads on the main thread,
// where the GL context lives.
#include "video_player.h"

#include "../core/diagnostics.h"
#include "../platform/platform.h"
#include "../platform/threads.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace {

const size_t MAX_QUEUED_FRAMES = 4;   // ~130 ms at 30 fps: enough to hide a slow upload
const size_t THREAD_STACK = 2 * 1024 * 1024;
const int TEXTURE_ALIGN = 32;         // same row padding as the other backends
const double LATE_DROP = 0.20;        // a frame this far behind the clock is dropped

std::string av_error(int err) {
	char buf[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(err, buf, sizeof(buf));
	return buf;
}

struct RgbaFrame {
	std::vector<uint8_t> rgba;
	int width = 0, height = 0, shown_width = 0;
	double pts = 0;
};

} // namespace

namespace {

class SwitchPlayer : public VideoPlayer {
public:
	~SwitchPlayer() override {
		stop();
		if (texture_.valid()) glDeleteTextures(1, &texture_.id);
		texture_ = Texture();
	}

	void open(const std::string &url, const std::vector<std::string> &, double start_seconds) override {
		stop();
		{
			threads::Lock lock(mutex_);
			url_ = url;
			frames_.clear();
			error_.clear();
			state_.store(OPENING);
			paused_.store(false);
			quit_.store(false);
			clock_ = start_seconds > 0 ? start_seconds : 0;
			seek_target_.store(start_seconds > 0 ? start_seconds : -1);
			last_tick_ = 0;
			presented_ = 0;
			decoded_ = 0;
			dropped_ = 0;
		}
		running_.store(true);
		if (!threads::start(&SwitchPlayer::entry, this, THREAD_STACK, "switch_decode")) {
			running_.store(false);
			state_.store(FAILED);
			threads::Lock lock(mutex_);
			error_ = "Cannot start the video decoder thread.";
		}
	}

	void play() override {
		if (state_.load() == FAILED || state_.load() == ENDED) return;
		paused_.store(false);
		last_tick_ = 0;
	}

	void pause() override {
		if (state_.load() == FAILED || state_.load() == ENDED) return;
		paused_.store(true);
	}

	void seek(double seconds) override {
		if (state_.load() == FAILED) return;
		seek_target_.store(std::max(0.0, seconds));
	}

	void update() override {
		const double now = platform::now();
		// The clock only runs while frames are on screen: opening, buffering and a
		// pause must not race the decoder and drop everything that arrives.
		if (last_tick_ > 0 && state_.load() == PLAYING && !paused_.load()) clock_ += now - last_tick_;
		last_tick_ = now;
		if (duration_ > 0 && clock_ > duration_) clock_ = duration_;

		RgbaFrame frame;
		{
			threads::Lock lock(mutex_);
			// Show the newest frame that is due; drop what the clock is past.
			while (!frames_.empty() && frames_.front().pts <= clock_) {
				if (!frame.rgba.empty()) {
					dropped_++;
				} else if (clock_ - frames_.front().pts > LATE_DROP && frames_.size() > 1) {
					dropped_++;
				} else {
					frame = std::move(frames_.front());
				}
				frames_.pop_front();
			}
			if (frame.rgba.empty()) {
				if (state_.load() == PLAYING) state_.store(BUFFERING);
				return;
			}
		}
		upload(frame);
		state_.store(paused_.load() ? PAUSED : PLAYING);
	}

	State state() const override { return state_.load(); }
	double position() const override { return clock_; }
	double duration() const override { return duration_; }
	std::string error() const override {
		threads::Lock lock(mutex_);
		return error_;
	}
	std::string notice() const override {
		if (state_.load() != PLAYING && state_.load() != PAUSED) return std::string();
		return "Video only: the Switch audio output is not connected yet.";
	}
	uint64_t presented_frames() const override { return presented_; }
	const Texture &frame() const override { return texture_; }
	std::string source_status() const override { return std::string(); }

	video::PlaybackStats stats() override {
		video::PlaybackStats s;
		s.valid = true;
		s.backend = hardware_ ? "FFmpeg (NVTEGRA)" : "FFmpeg (CPU)";
		s.decoder = decoder_name_;
		s.transport = "Local file";
		s.video_codec = codec_name_;
		s.width = frame_width_;
		s.height = frame_height_;
		s.hardware = hardware_;
		s.decoded = decoded_;
		s.presented = presented_;
		s.dropped = dropped_;
		s.position = clock_;
		s.duration = duration_;
		s.video_queue = (int)queue_size();
		return s;
	}

private:
	static void *entry(void *arg) {
		static_cast<SwitchPlayer *>(arg)->run();
		return nullptr;
	}

	void stop() {
		quit_.store(true);
		paused_.store(false);
		while (running_.load()) threads::sleep_ms(5);
	}

	size_t queue_size() {
		threads::Lock lock(mutex_);
		return frames_.size();
	}

	// --- decoder thread -------------------------------------------------------

	void run() {
		AVFormatContext *format = nullptr;
		AVCodecContext *codec = nullptr;
		AVBufferRef *device = nullptr;
		AVPacket *packet = nullptr;
		AVFrame *decoded_frame = nullptr, *transfer_frame = nullptr;
		SwsContext *sws = nullptr;
		std::vector<uint8_t> rgba;
		int stream_index = -1;
		double time_base = 0;
		bool eof = false;

		auto fail = [&](const std::string &why) {
			platform::log("switch video: %s", why.c_str());
			{
				threads::Lock lock(mutex_);
				error_ = why;
			}
			state_.store(FAILED);
		};

		do {
			const std::string path = [this] { threads::Lock lock(mutex_); return url_; }();
			if (avformat_open_input(&format, path.c_str(), nullptr, nullptr) < 0) {
				fail("Cannot open " + path);
				break;
			}
			if (avformat_find_stream_info(format, nullptr) < 0) {
				fail("Cannot read the file's streams.");
				break;
			}
			const AVCodec *decoder = nullptr;
			stream_index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
			if (stream_index < 0 || !decoder) {
				fail("This file has no video stream.");
				break;
			}
			AVStream *stream = format->streams[stream_index];
			time_base = av_q2d(stream->time_base);
			if (format->duration > 0) duration_ = format->duration / (double)AV_TIME_BASE;
			codec_name_ = std::string(stream->codecpar->codec_id == AV_CODEC_ID_H264 ? "H.264" : avcodec_get_name(stream->codecpar->codec_id));

			codec = avcodec_alloc_context3(decoder);
			if (!codec || avcodec_parameters_to_context(codec, stream->codecpar) < 0) {
				fail("Cannot prepare the decoder.");
				break;
			}
			codec->pkt_timebase = stream->time_base;

			// The console's decoder first, on the channel FFmpeg opens itself.
			const int hw = av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_NVTEGRA, nullptr, nullptr, 0);
			if (hw >= 0) {
				codec->hw_device_ctx = av_buffer_ref(device);
				hardware_ = true;
			} else {
				platform::log("switch video: NVDEC not available (%s); decoding on the CPU", av_error(hw).c_str());
			}

			const int opened = avcodec_open2(codec, decoder, nullptr);
			if (opened < 0) {
				fail("Cannot start the decoder: " + av_error(opened));
				break;
			}
			platform::log("switch video: %s %dx%d, decoder %s (%s)", codec_name_.c_str(), stream->codecpar->width,
					stream->codecpar->height, decoder->name, hardware_ ? "NVTEGRA hardware" : "CPU");

			packet = av_packet_alloc();
			decoded_frame = av_frame_alloc();
			transfer_frame = av_frame_alloc();
			if (!packet || !decoded_frame || !transfer_frame) {
				fail("Out of memory for the decoder.");
				break;
			}
			state_.store(BUFFERING);

			while (!quit_.load()) {
				const double target = seek_target_.exchange(-1);
				if (target >= 0) {
					const int64_t stamp = (int64_t)(target / time_base);
					if (av_seek_frame(format, stream_index, stamp, AVSEEK_FLAG_BACKWARD) < 0) {
						platform::log("switch video: seek to %.1f s failed", target);
					}
					avcodec_flush_buffers(codec);
					av_frame_unref(decoded_frame);
					eof = false;
					{
						threads::Lock lock(mutex_);
						frames_.clear();
					}
					clock_ = target;
					last_tick_ = 0;
					state_.store(BUFFERING);
				}

				if (paused_.load()) {
					threads::sleep_ms(10);
					continue;
				}
				while (queue_size() >= MAX_QUEUED_FRAMES && !quit_.load()) threads::sleep_ms(5);
				if (queue_size() >= MAX_QUEUED_FRAMES) continue;

				if (eof) {
					// The queue drains in update(); ENDED is set there once it is empty.
					if (queue_size() == 0) {
						state_.store(ENDED);
						threads::sleep_ms(20);
					} else {
						threads::sleep_ms(10);
					}
					continue;
				}

				const int read = av_read_frame(format, packet);
				if (read < 0) {
					avcodec_send_packet(codec, nullptr); // flush
					eof = true;
				} else if (packet->stream_index == stream_index) {
					const int sent = avcodec_send_packet(codec, packet);
					if (sent < 0 && sent != AVERROR(EAGAIN)) platform::log("switch video: send packet %s", av_error(sent).c_str());
				}
				av_packet_unref(packet);

				// Take every frame the decoder has ready.
				for (;;) {
					const int got = avcodec_receive_frame(codec, decoded_frame);
					if (got == AVERROR(EAGAIN) || got == AVERROR_EOF) break;
					if (got < 0) {
						platform::log("switch video: decode %s", av_error(got).c_str());
						break;
					}
					decoded_++;

					const bool was_hw = decoded_frame->hw_frames_ctx != nullptr;
					const int64_t stamp = decoded_frame->best_effort_timestamp != AV_NOPTS_VALUE
											  ? decoded_frame->best_effort_timestamp
											  : decoded_frame->pts;
					const AVFrame *source = decoded_frame;
					if (was_hw) {
						av_frame_unref(transfer_frame);
						const int moved = av_hwframe_transfer_data(transfer_frame, decoded_frame, 0);
						if (moved < 0) {
							platform::log("switch video: hardware frame transfer %s", av_error(moved).c_str());
							av_frame_unref(decoded_frame);
							continue;
						}
						av_frame_copy_props(transfer_frame, decoded_frame);
						source = transfer_frame;
					}

					const int src_w = source->width, src_h = source->height;
					const int padded = (src_w + TEXTURE_ALIGN - 1) / TEXTURE_ALIGN * TEXTURE_ALIGN;
					const size_t stride = (size_t)padded * 4;
					if (rgba.size() < stride * (size_t)src_h) rgba.resize(stride * (size_t)src_h);
										sws = sws_getCachedContext(sws, src_w, src_h, (AVPixelFormat)source->format, padded, src_h,
							AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
					if (!sws) {
						platform::log("switch video: cannot convert %s", av_get_pix_fmt_name((AVPixelFormat)source->format));
						av_frame_unref(decoded_frame);
						av_frame_unref(transfer_frame);
						continue;
					}
					uint8_t *rows[4] = { rgba.data(), nullptr, nullptr, nullptr };
					int row_sizes[4] = { (int)stride, 0, 0, 0 };
					sws_scale(sws, source->data, source->linesize, 0, src_h, rows, row_sizes);

					RgbaFrame out;
					out.rgba = std::move(rgba);
					rgba.clear();
					out.width = padded;
					out.height = src_h;
					out.shown_width = src_w;
					out.pts = stamp != AV_NOPTS_VALUE ? stamp * time_base : clock_;
					frame_width_ = src_w;
					frame_height_ = src_h;
					{
						threads::Lock lock(mutex_);
						if (frames_.size() < MAX_QUEUED_FRAMES) frames_.push_back(std::move(out));
					}
					av_frame_unref(decoded_frame);
					av_frame_unref(transfer_frame);
				}
				av_frame_unref(decoded_frame);
			}
		} while (false);

		if (sws) sws_freeContext(sws);
		if (packet) av_packet_free(&packet);
		if (decoded_frame) av_frame_free(&decoded_frame);
		if (transfer_frame) av_frame_free(&transfer_frame);
		if (codec) avcodec_free_context(&codec);
		if (device) av_buffer_unref(&device);
		if (format) avformat_close_input(&format);
		running_.store(false);
	}

	// --- main thread ----------------------------------------------------------

	void upload(const RgbaFrame &f) {
		for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++) {}
		if (texture_.valid() && texture_.width == f.width && texture_.height == f.height) {
			glBindTexture(GL_TEXTURE_2D, texture_.id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.width, f.height, GL_RGBA, GL_UNSIGNED_BYTE, f.rgba.data());
		} else {
			if (texture_.valid()) glDeleteTextures(1, &texture_.id);
			texture_ = make_texture(f.width, f.height, f.rgba.data());
		}
		texture_.shown_width = f.shown_width;
		const GLenum error = glGetError();
		if (!texture_.valid() || error != GL_NO_ERROR) {
			if (presented_ == 0) platform::log("switch video: RGBA upload %dx%d FAILED, GL 0x%04X", f.width, f.height, error);
			if (texture_.valid()) {
				glDeleteTextures(1, &texture_.id);
				texture_ = Texture();
			}
			return;
		}
		if (presented_ == 0) {
			platform::log("switch video: first frame %dx%d uploaded (picture %d)", f.width, f.height, f.shown_width);
			diagnostics::record(diagnostics::Event::VideoUpload, f.width, f.height, (int)error);
		}
		presented_++;
	}

	mutable threads::Mutex mutex_; // error() locks it from a const method
	std::string url_, error_, decoder_name_, codec_name_;
	std::deque<RgbaFrame> frames_;
	std::atomic<State> state_{ IDLE };
	std::atomic<bool> paused_{ false }, quit_{ false }, running_{ false };
	std::atomic<double> seek_target_{ -1 };
	std::atomic<bool> hardware_{ false };
	double clock_ = 0, duration_ = 0, last_tick_ = 0;
	int frame_width_ = 0, frame_height_ = 0;
	uint64_t decoded_ = 0, presented_ = 0, dropped_ = 0;
	Texture texture_;
};

} // namespace

std::unique_ptr<VideoPlayer> create_switch_player() {
	return std::unique_ptr<VideoPlayer>(new SwitchPlayer());
}
