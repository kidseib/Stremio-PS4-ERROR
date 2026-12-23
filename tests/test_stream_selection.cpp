#include "../src/core/stream_selection.h"
#include "fakes.h"
#include "test.h"

TEST(play_best_skips_previously_failed_direct_source) {
	smart::Assessment failed{smart::Rating::Recommended, "", 1080, -3};
	smart::Assessment healthy{smart::Rating::Compatible, "", 720};
	CHECK_EQ(smart::best_candidate({failed, healthy}, 1080), 1);
	CHECK_EQ(smart::best_candidate({failed}, 1080), -1);
}

namespace {

StreamItem source(const char *description) {
	StreamItem s;
	s.source = StreamItem::URL;
	s.url = "https://media.example/watch?token=PRIVATE";
	s.description = description;
	return s;
}

} // namespace

TEST(stream_selection_uses_hints_without_inventing_compatibility) {
	using smart::Rating;
	const auto good = smart::assess_format(source("1080p x264 AAC MP4 12 Mbps 30 fps"), false);
	CHECK(good.rating == Rating::Recommended);
	CHECK_EQ(good.height, 1080);

	const auto hdr = source("2160p x265 HDR10 10bit MKV 24.5 Mbps 59.94fps");
	const auto format = smart::advertised_format(hdr);
	CHECK_EQ(format.kbps, 24500);
	CHECK_EQ(format.fps, 59);
	CHECK(format.hdr && format.ten_bit);
#if defined(STREMIO_PS4)
	CHECK(smart::assess_format(hdr, false).rating == Rating::MayStutter);
#else
	// 2.0.10: desktop FFmpeg plays 4K HDR 10-bit; only the PS4 is capped at 1080p.
	CHECK(smart::assess_format(hdr, false).rating == Rating::Compatible);
#endif
	CHECK(smart::assess_format(hdr, true).rating == Rating::MayStutter);

	CHECK(smart::assess_format(source("Untitled HTTP stream"), false).rating == Rating::Unknown);
	CHECK(smart::assess_format(source("Could be HLS"), false).rating == Rating::MayStutter);
	CHECK(smart::assess_format(source("Could be HLS"), true).rating == Rating::MayStutter);
	// FFmpeg handles HLS itself, so a known H.264/AAC playlist is playable.
	CHECK(smart::assess_format(source("1080p x264 AAC HLS 6 Mbps 30 fps"), false).rating == Rating::Compatible);
	CHECK(smart::assess_format(StreamItem(), false).rating == Rating::Unsupported);
}

TEST(stream_selection_reads_frame_dimensions_from_release_names) {
	using smart::Rating;
	// Many releases carry the frame size rather than a "1080p" tag. Those used to
	// be Unknown, so Play Best would not offer them at all.
	const auto dimensions = smart::advertised_format(source("Movie.2023.1920x1080.BluRay.x264.AAC.MP4"));
	CHECK_EQ(dimensions.height, 1080);
	CHECK_EQ(dimensions.video, std::string("h264"));
	CHECK_EQ(dimensions.container, std::string("mp4"));
	CHECK_EQ(dimensions.audio, std::string("aac"));
	CHECK(smart::assess_format(source("Movie.2023.1920x1080.h264.mp4.aac"), false).rating == Rating::Recommended);

	const auto uhd = smart::advertised_format(source("Movie.2023.3840x2160.BluRay.x265.MKV"));
#if defined(STREMIO_PS4)
	CHECK_EQ(uhd.height, 1440); // inflated so the PS4 cap rejects it
	CHECK(smart::assess_format(source("Movie.2023.3840x2160.BluRay.x265.MKV"), false).rating == Rating::MayStutter);
#else
	CHECK_EQ(uhd.height, 2160);
	CHECK(smart::assess_format(source("Movie.2023.3840x2160.BluRay.x265.MKV"), false).rating == Rating::Compatible);
#endif

	// Not every pair of numbers is a resolution.
	CHECK_EQ(smart::advertised_format(source("Movie.2023.2160x90.weird")).height, 0);
	CHECK_EQ(smart::advertised_format(source("2001x2002")).height, 0);
	// An explicit tag still wins over a dimension-looking URL token.
	CHECK_EQ(smart::advertised_format(source("720p h264 mp4 aac 1920x1080")).height, 720);
}

TEST(stream_selection_detected_media_can_correct_mislabeled_sources) {
	using smart::Rating;
	const auto falsely_advertised = source("1080p H264 AAC MP4");
	const smart::Format matroska{ "hevc", "eac3", "matroska", 2160, 60, 26000, true, true };
	const auto native = smart::assess_format(falsely_advertised, true, &matroska);
	CHECK(native.rating == Rating::Unsupported);
#if defined(STREMIO_PS4)
	CHECK(smart::assess_format(falsely_advertised, false, &matroska).rating == Rating::MayStutter);
#else
	CHECK(smart::assess_format(falsely_advertised, false, &matroska).rating == Rating::Compatible);
#endif
	const smart::Format mp4{ "h264", "aac", "mp4", 720, 24, 5000, false, false };
	const auto actually_compatible = smart::assess_format(source("AV1 4k Dolby Vision MKV"), false, &mp4);
	CHECK(actually_compatible.rating == Rating::Recommended);
	CHECK_EQ(actually_compatible.height, 720);
	auto missing_decoder = mp4;
	missing_decoder.video = "test-codec";
	missing_decoder.video_decoder_missing = true;
	CHECK(smart::assess_format(falsely_advertised, false, &missing_decoder).rating == Rating::Unsupported);
}

TEST(stream_selection_play_best_only_launches_credible_sources) {
	using smart::Rating;
	const std::vector<smart::Assessment> mixed = {
		{ Rating::MayStutter, "4K HDR", 2160, 0 },
		{ Rating::Compatible, "H.264 1080p", 1080, 0 },
		{ Rating::Recommended, "H.264 + AAC 720p", 720, 0 },
		{ Rating::Unsupported, "no url", 0, 0 },
	};
	// Recommended wins over Compatible, and an unsupported source is never picked.
	CHECK(smart::best_candidate(mixed, 1080) == 2);
	CHECK(smart::credible(mixed[1]));
	CHECK(!smart::credible(mixed[0]));
	// Without a credible source Play Best must not guess: the caller shows the list.
	const std::vector<smart::Assessment> guesses = { { Rating::Unknown, "", 0, 0 }, { Rating::MayStutter, "", 2160, 0 } };
	CHECK(smart::best_candidate(guesses, 1080) == -1);
	CHECK(smart::best_candidate({}, 1080) == -1);
	// A source this profile played successfully is credible again, even if its
	// metadata is thin.
	const std::vector<smart::Assessment> seen = { { Rating::Unknown, "", 1080, 3 }, { Rating::Unknown, "", 0, 0 } };
	CHECK(smart::best_candidate(seen, 1080) == 0);
	// The preferred resolution breaks ties between equally compatible sources.
	const std::vector<smart::Assessment> sizes = { { Rating::Compatible, "", 2160, 0 }, { Rating::Compatible, "", 1080, 0 } };
	CHECK(smart::best_candidate(sizes, 1080) == 1);
#if defined(STREMIO_PS4)
	CHECK(smart::best_candidate(sizes, 2160) == 1); // old preference cannot override the PS4 limit
#else
	// 2.0.10: on desktop the 4K source is credible and wins when 2160p is preferred.
	CHECK(smart::credible(sizes[0]));
	CHECK(smart::best_candidate(sizes, 2160) == 0);
#endif
}

TEST(play_best_defaults_to_automatic_fallback) {
	fake::reset();
	// No saved setting: the default is On, so a failed source retries the next one.
	CHECK(smart::load_settings().fallback);
	smart::Settings off;
	off.fallback = false;
	CHECK(smart::save_settings(off));
	CHECK(!smart::load_settings().fallback);
}

TEST(play_best_expires_an_old_failure) {
	fake::reset();
	const auto stream = source("1080p x264 AAC MP4");
	// Record a failure now: the source is not credible.
	smart::History history;
	history.record(stream, false, false);
	CHECK_EQ(history.assess(stream, false).history, -3);
	CHECK(!smart::credible(history.assess(stream, false)));
	// An old failure (more than six hours ago) is ignored: the source is ranked
	// on its format again.
	std::string &file = fake::files["/fake/stream-history.json"];
	size_t at = file.find("\"time\":");
	CHECK(at != std::string::npos);
	if (at != std::string::npos) {
		const size_t begin = at + 7;
		size_t end = begin;
		while (end < file.size() && file[end] >= '0' && file[end] <= '9') end++;
		const long long old_time = 1000;
		file.replace(begin, end - begin, std::to_string(old_time));
	}
	const smart::Assessment fresh = smart::History().assess(stream, false);
	CHECK_EQ(fresh.history, 0);
	CHECK(smart::credible(fresh));
}

TEST(stream_selection_labels_are_honest) {
	CHECK(std::string(smart::label(smart::Rating::Recommended)) == "Best Match");
	CHECK(std::string(smart::label(smart::Rating::Compatible)) == "Compatible");
	CHECK(std::string(smart::label(smart::Rating::Unknown)) == "Unknown");
	CHECK(std::string(smart::label(smart::Rating::MayStutter)) == "May Stutter");
	CHECK(std::string(smart::label(smart::Rating::Unsupported)) == "Unsupported");
}

TEST(stream_selection_local_history_and_preferences) {
	fake::reset();
	const auto stream = source("Unknown resolution");
	smart::History history;
	const smart::Format mp4{ "h264", "aac", "mp4", 720, 24, 5000, false, false };
	history.record(stream, false, true, mp4);
	CHECK(fake::files.at("/fake/stream-history.json").find("PRIVATE") == std::string::npos);
	CHECK_EQ(smart::History().assess(stream, false).history, 3);
	CHECK(smart::History().assess(stream, true).rating == smart::Rating::Unknown);
	history.record(stream, false, false);
	CHECK_EQ(smart::History().assess(stream, false).history, -3);

	smart::Settings settings;
	settings.fallback = true;
	settings.preferred_height = 720;
	CHECK(smart::save_settings(settings));
	CHECK(smart::load_settings().fallback);
	CHECK_EQ(smart::load_settings().preferred_height, 720);
	const auto good720 = smart::assess_format(source("720p x264 AAC MP4"), false);
	const auto good1080 = smart::assess_format(source("1080p x264 AAC MP4"), false);
	CHECK(smart::preferred(good720, good1080, 720));
	CHECK(smart::preferred(good1080, good720, 1080));
}

TEST(stream_selection_history_keeps_swarm_health) {
	fake::reset();
	StreamItem stream;
	stream.source = StreamItem::TORRENT;
	stream.info_hash = "0123456789abcdef0123456789abcdef01234567";
	stream.url = "https://media.example/one-seeder";
	stream.seeders = 1;
	stream.description = "1080p x264 AAC MP4";
	smart::History history;
	const smart::Format mp4{ "h264", "aac", "mp4", 1080, 24, 5000, false, false };
	history.record(stream, false, true, mp4);
	const smart::Assessment played = history.assess(stream, false);
	CHECK_EQ(played.history, 3);
	CHECK_EQ(played.availability, -1);
	CHECK(played.reason.find("only one seeder") != std::string::npos);
}

TEST(stream_selection_prefers_known_healthy_sources) {
	using smart::Rating;
	// A one-seeder torrent may advertise a better format, but Play Best must
	// take the healthy alternative instead of gambling on it.
	const std::vector<smart::Assessment> weak = {
		{ Rating::Recommended, "one seeder", 2160, 0, -1 },
		{ Rating::Compatible, "healthy swarm", 1080, 0, 1 },
	};
	CHECK(smart::best_candidate(weak, 2160) == 1);
	// Unknown availability is neutral, not dead: a source with no swarm data
	// still plays when its format is credible.
	const std::vector<smart::Assessment> unknown = {
		{ Rating::Unknown, "no swarm data", 1080, 3, 0 },
	};
	CHECK(smart::best_candidate(unknown, 1080) == 0);
	// A source that explicitly reports zero seeders is not launched by itself.
	const std::vector<smart::Assessment> dead = {
		{ Rating::Recommended, "no seeders", 1080, 0, -2 },
	};
	CHECK(smart::best_candidate(dead, 1080) == -1);
	// A one-seeder source is still a manual fallback when nothing healthy exists.
	const std::vector<smart::Assessment> only = {
		{ Rating::Compatible, "one seeder", 720, 0, -1 },
	};
	CHECK(smart::best_candidate(only, 720) == 0);
}

TEST(play_best_identity_outranks_a_recommended_swarm_stream) {
        smart::Assessment native;
        native.rating = smart::Rating::Compatible;
        native.identified = true;
        native.availability = 1;
        native.height = 0;
        smart::Assessment stream;
        stream.rating = smart::Rating::Recommended;
        stream.availability = 1;
        stream.height = 1080;
        stream.recommended = true;
        CHECK(smart::preferred(native, stream, 1080));
        CHECK_EQ(smart::best_candidate({stream, native}, 1080), 1);
}

TEST(play_best_reliability_outranks_resume_and_recommendation) {
        smart::Assessment unreliable;
        unreliable.rating = smart::Rating::Recommended;
        unreliable.availability = 1;
        unreliable.history = -3;
        unreliable.has_resume = true;
        unreliable.height = 1080;
        unreliable.recommended = true;
        smart::Assessment healthy;
        healthy.rating = smart::Rating::Compatible;
        healthy.availability = 1;
        healthy.height = 720;
        CHECK(smart::preferred(healthy, unreliable, 1080));
        CHECK_EQ(smart::best_candidate({unreliable, healthy}, 1080), 1);
}

TEST(play_best_route_and_resolution_are_ordered_after_reliability) {
        smart::Assessment direct;
        direct.rating = smart::Rating::Compatible;
        direct.availability = 1;
        direct.route = 2;
        direct.height = 720;
        smart::Assessment hls = direct;
        hls.route = 0;
        hls.height = 1080;
        CHECK(smart::preferred(direct, hls, 1080));
}


TEST(stream_selection_uhd_limits_follow_the_platform) {
    const smart::Assessment prior{smart::Rating::MayStutter, "4K", 2160, 5};
    const auto cropped = smart::advertised_format(source("Movie.3840x1000.H264.AAC.MP4"));
#if defined(STREMIO_PS4)
    CHECK(!smart::credible(prior));
    CHECK(smart::best_candidate({prior}, 1080) == -1);
    CHECK(cropped.height > 1088);
#else
    // 2.0.10: the desktop build plays 4K, so UHD is not rejected there.
    CHECK(smart::credible(prior));
    CHECK_EQ(smart::best_candidate({prior}, 1080), 0);
    CHECK_EQ(cropped.height, 1000); // a cropped 4K frame stays 4K-wide, not inflated
#endif
}
