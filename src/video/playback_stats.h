// Playback telemetry shared by the decoder backends and the R3 overlay.
// Every value here is measured by the player or its byte source. A backend
// that cannot provide a value leaves the zero/default and the UI says "n/a"
// instead of inventing a number.
#pragma once

#include "../net/byte_source.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace video {

struct PlaybackStats {
        bool valid = false;
        std::string backend;      // "FFmpeg (software)" / "AvPlayer"
        std::string decoder;      // codec/decoder name when the backend knows it
        std::string transport;    // "HTTP range", "HLS", "Torrent", "YouTube"
        std::string playback_mode; // DirectPlay / DirectStream / Transcode
        std::string container, video_codec, audio_codec;
        int width = 0, height = 0, source_fps = 0;
        int64_t bitrate_bps = 0;
        int audio_channels = 0, sample_rate = 0, bit_depth = 0;
        bool hdr = false, hardware = false;
        uint64_t decoded = 0, presented = 0, dropped = 0, failed_uploads = 0;
        double frame_time_ms = 0, av_offset_ms = 0;
        double upload_ms = 0, convert_ms = 0; // per-frame averages when the backend measures them
        double position = 0, duration = 0;
        int video_queue = 0;
        double audio_queue_ms = 0;
        ByteSource::Metrics network;
        int buffering_events = 0, starvation_events = 0;
        double buffering_seconds = 0, startup_ms = 0, seek_recovery_ms = 0;
        std::string source_label, provider_label;
};

inline std::string bytes_label(uint64_t bytes) {
        char buf[48];
        if (bytes >= 1024ull * 1024 * 1024) snprintf(buf, sizeof(buf), "%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
        else if (bytes >= 1024ull * 1024) snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
        else if (bytes >= 1024) snprintf(buf, sizeof(buf), "%.0f KB", bytes / 1024.0);
        else snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
        return buf;
}

inline std::string rate_label(double bps) {
        if (bps <= 0) return "n/a";
        char buf[48];
        if (bps >= 1000.0 * 1000) snprintf(buf, sizeof(buf), "%.2f MB/s", bps / (1000.0 * 1000));
        else snprintf(buf, sizeof(buf), "%.0f KB/s", bps / 1000.0);
        return buf;
}

inline std::string bitrate_label(int64_t bps) {
        if (bps <= 0) return "n/a";
        char buf[48];
        if (bps >= 1000 * 1000) snprintf(buf, sizeof(buf), "%.1f Mbps", bps / (1000.0 * 1000));
        else snprintf(buf, sizeof(buf), "%.0f kbps", bps / 1000.0);
        return buf;
}

inline std::string duration_label(double seconds) {
        if (!(seconds > 0)) return "n/a";
        const int total = (int)(seconds + 0.5);
        char buf[32];
        if (total >= 3600) snprintf(buf, sizeof(buf), "%d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
        else snprintf(buf, sizeof(buf), "%d:%02d", total / 60, total % 60);
        return buf;
}

inline std::string ms_label(double ms) {
        if (!(ms >= 0)) return "n/a";
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f ms", ms);
        return buf;
}

inline std::string resolution_label(const PlaybackStats &s) {
        if (s.width > 0 && s.height > 0) return std::to_string(s.width) + "x" + std::to_string(s.height);
        if (s.height > 0) return std::to_string(s.height) + "p";
        return "n/a";
}

inline std::string codec_label(const std::string &video, const std::string &audio) {
        std::string out = video.empty() ? "n/a" : video;
        out += " / ";
        out += audio.empty() ? "n/a" : audio;
        return out;
}

inline std::string url_free(std::string value) {
        if (value.find("://") != std::string::npos || value.rfind("magnet:", 0) == 0) return "(hidden)";
        return value;
}

// Fixed-shape, URL-free text for support reports. The caller appends the
// sanitized diagnostics snapshot. Control characters are removed so a title
// cannot break the line format.
inline std::string playback_report(const PlaybackStats &s, const std::string &title, const std::string &app_version,
        int64_t timestamp) {
        std::string safe_title;
        for (char c : title) {
                if (c == '\n' || c == '\r' || c == '\t' || (unsigned char)c < 32) continue;
                safe_title += c;
                if (safe_title.size() >= 200) break;
        }
        auto line = [](const std::string &key, const std::string &value) { return key + ": " + value + "\n"; };
        std::string out = "Prism playback report\n";
        out += line("generated", std::to_string(timestamp));
        out += line("version", app_version.empty() ? "unknown" : app_version);
        out += line("title", safe_title.empty() ? "(untitled)" : url_free(safe_title));
        out += line("provider", s.provider_label.empty() ? "Stremio add-on" : url_free(s.provider_label));
        out += line("source", s.source_label.empty() ? "(unnamed)" : url_free(s.source_label));
        out += line("backend", s.backend.empty() ? "n/a" : s.backend);
        out += line("decoder", s.decoder.empty() ? "n/a" : s.decoder);
        out += line("transport", s.transport.empty() ? "n/a" : s.transport);
        out += line("mode", s.playback_mode.empty() ? "n/a" : s.playback_mode);
        out += line("container", s.container.empty() ? "n/a" : s.container);
        out += line("codecs", codec_label(s.video_codec, s.audio_codec));
        out += line("resolution", resolution_label(s));
        out += line("source_fps", s.source_fps > 0 ? std::to_string(s.source_fps) : "n/a");
        out += line("bitrate", bitrate_label(s.bitrate_bps));
        out += line("audio", s.audio_channels > 0 ? std::to_string(s.audio_channels) + " ch / " +
                        (s.sample_rate > 0 ? std::to_string(s.sample_rate) + " Hz" : "rate n/a") : "n/a");
        out += line("hdr", s.hdr ? "yes" : "no");
        out += line("decoded_frames", std::to_string(s.decoded));
        out += line("presented_frames", std::to_string(s.presented));
        out += line("dropped_frames", std::to_string(s.dropped));
        out += line("failed_uploads", std::to_string(s.failed_uploads));
        out += line("frame_time", s.frame_time_ms > 0 ? ms_label(s.frame_time_ms) : "n/a");
        out += line("convert_avg", s.convert_ms > 0 ? ms_label(s.convert_ms) : "n/a");
        out += line("upload_avg", s.upload_ms > 0 ? ms_label(s.upload_ms) : "n/a");
        out += line("av_offset", ms_label(s.av_offset_ms));
        out += line("video_queue", std::to_string(s.video_queue));
        out += line("audio_queue", s.audio_queue_ms > 0 ? ms_label(s.audio_queue_ms) : "n/a");
        out += line("position", duration_label(s.position));
        out += line("duration", duration_label(s.duration));
        out += line("startup", s.startup_ms > 0 ? ms_label(s.startup_ms) : "n/a");
        out += line("seek_recovery", s.seek_recovery_ms > 0 ? ms_label(s.seek_recovery_ms) : "n/a");
        out += line("buffering_events", std::to_string(s.buffering_events));
        out += line("buffering_seconds", s.buffering_seconds > 0 ? std::to_string(s.buffering_seconds) : "0");
        out += line("starvation_events", std::to_string(s.starvation_events));
        out += line("downloaded", bytes_label(s.network.bytes_downloaded));
        out += line("buffer", bytes_label(s.network.buffered_bytes));
        out += line("throughput", rate_label(s.network.throughput_bps));
        out += line("throughput_avg", rate_label(s.network.average_bps));
        out += line("throughput_peak", rate_label(s.network.peak_bps));
        out += line("requests", std::to_string(s.network.requests));
        out += line("retries", std::to_string(s.network.retries));
        out += line("http_errors", std::to_string(s.network.http_errors));
        out += line("timeouts", std::to_string(s.network.timeouts));
        out += line("interruptions", std::to_string(s.network.interruptions));
        out += line("active_workers", std::to_string(s.network.active_workers));
        if (s.network.torrent) {
                out += line("torrent_peers", std::to_string(s.network.torrent_peers));
                out += line("torrent_sending", std::to_string(s.network.torrent_sending));
                out += line("torrent_seeders", std::to_string(s.network.torrent_seeders));
                out += line("torrent_pieces", std::to_string(s.network.torrent_have) + "/" +
                                std::to_string(s.network.torrent_pieces));
        }
        return out;
}

} // namespace video
