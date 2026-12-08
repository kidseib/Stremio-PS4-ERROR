#include "test.h"
#include "../src/video/playback_stats.h"

TEST(playback_stats_formats_measured_values) {
	CHECK_EQ(video::bytes_label(0), std::string("0 B"));
	CHECK_EQ(video::bytes_label(1536), std::string("2 KB"));
	CHECK_EQ(video::rate_label(0), std::string("n/a"));
	CHECK(video::rate_label(2500000).find("MB/s") != std::string::npos);
	CHECK_EQ(video::duration_label(0), std::string("n/a"));
	CHECK_EQ(video::duration_label(65), std::string("1:05"));
	CHECK_EQ(video::duration_label(3661), std::string("1:01:01"));
}

TEST(playback_stats_report_contains_only_measured_fields_and_no_urls) {
	video::PlaybackStats s;
	s.valid = true;
	s.backend = "FFmpeg (software)";
	s.transport = "HTTP range";
	s.playback_mode = "DirectPlay";
	s.container = "matroska";
	s.video_codec = "h264";
	s.audio_codec = "aac";
	s.width = 1920;
	s.height = 1080;
	s.source_fps = 24;
	s.bitrate_bps = 8000000;
	s.audio_channels = 2;
	s.sample_rate = 48000;
	s.decoded = 1200;
	s.presented = 1198;
	s.dropped = 2;
	s.position = 300;
	s.duration = 3600;
	s.startup_ms = 850;
	s.seek_recovery_ms = 410;
	s.frame_time_ms = 16.7;
	s.upload_ms = 1.2;
	s.convert_ms = 4.5;
	s.buffering_events = 3;
	s.buffering_seconds = 2.5;
	s.network.bytes_downloaded = 734003200;
	s.network.requests = 44;
	s.network.retries = 2;
	s.network.timeouts = 1;
	s.network.interruptions = 1;
	s.network.throughput_bps = 12500000;
	s.network.average_bps = 11000000;
	s.network.peak_bps = 18000000;
	s.network.buffered_bytes = 20971520;
	s.network.active_workers = 3;
	s.source_label = "1080p H.264";
	s.provider_label = "Jellyfin";

	const std::string report = video::playback_report(s, "A\nTitle", "1.9.12", 1700000000);
	CHECK(report.find("title: ATitle") != std::string::npos);
	CHECK(report.find("codecs: h264 / aac") != std::string::npos);
	CHECK(report.find("resolution: 1920x1080") != std::string::npos);
	CHECK(report.find("bitrate: 8.0 Mbps") != std::string::npos);
	CHECK(report.find("downloaded: 700.0 MB") != std::string::npos);
	CHECK(report.find("throughput: 12.50 MB/s") != std::string::npos);
	CHECK(report.find("requests: 44") != std::string::npos);
	CHECK(report.find("upload_avg: 1.2 ms") != std::string::npos);
	CHECK(report.find("convert_avg: 4.5 ms") != std::string::npos);
	CHECK(report.find("http://") == std::string::npos);
	CHECK(report.find("https://") == std::string::npos);
	CHECK(report.find("magnet:") == std::string::npos);
}

TEST(playback_stats_report_redacts_url_like_labels) {
	video::PlaybackStats s;
	s.valid = true;
	s.source_label = "https://example.invalid/stream?token=secret";
	s.provider_label = "magnet:?xt=urn:btih:deadbeef";
	const std::string report = video::playback_report(s, "https://example.invalid/title", "1.9.12", 1700000000);
	CHECK(report.find("token=secret") == std::string::npos);
	CHECK(report.find("deadbeef") == std::string::npos);
	CHECK(report.find("example.invalid") == std::string::npos);
	CHECK(report.find("source: (hidden)") != std::string::npos);
	CHECK(report.find("provider: (hidden)") != std::string::npos);
	CHECK(report.find("title: (hidden)") != std::string::npos);
}
