#include "stream_selection.h"
#include "../video/playback_limits.h"

#include "profile_controls.h"

#include "../platform/platform.h"
#include "../torrent/sha1.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace smart {
namespace {

constexpr size_t HistoryLimit = 48;
constexpr int64_t HistoryAge = 14 * 24 * 60 * 60;
// A failure bans a source from Play Best for six hours, not fourteen days: one
// network drop (Wi-Fi reconnect, server restart, expired CDN token) must not
// keep a working source out of Play Best for two weeks.
constexpr int64_t FailureMemory = 6 * 60 * 60;

Json read(const char *name) {
	std::string contents;
	return platform::read_file(platform::data_dir() + name, contents) ? Json::parse(contents) : Json();
}

bool write(const char *name, const Json &value) {
	const std::string path = platform::data_dir() + name;
	const std::string temporary = path + ".tmp";
	if (platform::write_file(temporary, value.dump()) && platform::replace_file(temporary, path)) return true;
	platform::remove_file(temporary);
	return false;
}

std::string lowercase(std::string text) {
	for (char &c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return text;
}

bool contains(const std::string &text, const char *word) {
	const size_t size = std::strlen(word);
	for (size_t p = text.find(word); p != std::string::npos; p = text.find(word, p + size)) {
		if ((!p || !std::isalnum(static_cast<unsigned char>(text[p - 1]))) &&
				(p + size == text.size() || !std::isalnum(static_cast<unsigned char>(text[p + size])))) return true;
	}
	return false;
}

int reading_before(const std::string &text, const char *unit, int limit, double scale) {
	size_t end = text.find(unit);
	if (end == std::string::npos) return 0;
	while (end && text[end - 1] == ' ') --end;
	size_t start = end;
	while (start && (std::isdigit(static_cast<unsigned char>(text[start - 1])) || text[start - 1] == '.')) --start;
	if (start == end || end - start > 9) return 0;
	const double amount = std::strtod(text.substr(start, end - start).c_str(), nullptr) * scale;
	return amount >= 1 && amount <= limit ? static_cast<int>(amount) : 0;
}

// Release names often carry the frame size instead of a "1080p" tag
// ("1920x1080", "3840x2160"). Read it, rather than rating the source Unknown
// and leaving Play Best unable to offer it.
int dimension_height(const std::string &text) {
	for (size_t x = text.find('x'); x != std::string::npos; x = text.find('x', x + 1)) {
		size_t start = x, end = x + 1;
		while (start > 0 && std::isdigit(static_cast<unsigned char>(text[start - 1]))) --start;
		while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) ++end;
		if (x - start < 3 || end - x - 1 < 3) continue; // a resolution, not "4x4"
		const int width = std::atoi(text.substr(start, x - start).c_str());
		const int height = std::atoi(text.substr(x + 1, end - x - 1).c_str());
		if (width >= 640 && height >= 240 && width > height && height <= 4320)
			return !video::dimensions_supported(width, height) ? std::max(1440, height) : height;
	}
	return 0;
}

std::string source_key(const StreamItem &s) {
	const std::string source = s.playable_url();
	uint8_t digest[20];
	torrent::sha1(reinterpret_cast<const uint8_t *>(source.data()), source.size(), digest);
	return torrent::to_hex(digest, sizeof(digest));
}

// Known swarm health, kept separate from compatibility. A direct URL is a
// known playable copy; a torrent with no reported swarm is unknown (0), not
// dead. Only a source that explicitly reports zero seeders is treated as dead.
int availability_of(const StreamItem &s) {
	const bool p2p = s.source == StreamItem::TORRENT || !s.info_hash.empty();
	if (p2p) {
		if (s.seeders < 0) return 0;
		if (s.seeders == 0) return -2;
		if (s.seeders == 1) return -1;
		if (s.seeders >= 5) return 1;
		return 0;
	}
	return s.playable_url().empty() ? 0 : 1;
}

std::string format_key(const Format &f) {
	if (f.height == 0 || f.video.empty() || f.container.empty()) return "";
	return f.video + "|" + f.container + "|" + f.audio + "|" + std::to_string(f.height) +
			"|" + (f.ten_bit ? "10" : "8") + "|" + (f.hdr ? "hdr" : "sdr") +
			"|" + (f.fps > 30 ? "high" : "normal");
}

Json pack(const Format &f) {
	return Json::Object{ { "video", f.video }, { "audio", f.audio }, { "container", f.container },
		{ "height", f.height }, { "fps", f.fps }, { "kbps", f.kbps }, { "hdr", f.hdr }, { "tenBit", f.ten_bit }, { "decoderMissing", f.video_decoder_missing } };
}

Format unpack(const Json &j) {
	return { j["video"].as_string(), j["audio"].as_string(), j["container"].as_string(),
		static_cast<int>(j["height"].as_int()), static_cast<int>(j["fps"].as_int()),
		static_cast<int>(j["kbps"].as_int()), j["hdr"].as_bool(), j["tenBit"].as_bool(), j["decoderMissing"].as_bool() };
}

} // namespace

Settings load_settings() {
	const Json j = read("smart-playback.json");
	Settings settings;
	settings.sorting = j["sorting"].as_bool(true);
	settings.hide_unsupported = j["hideUnsupported"].as_bool(true);
	settings.fallback = j["fallback"].as_bool(true);
	const auto height = j["preferredHeight"].as_int(1080);
	if (height == 0 || height == 480 || height == 720 || height == 1080) {
		settings.preferred_height = static_cast<int>(height);
	}
	return settings;
}

bool save_settings(const Settings &s) {
	return write("smart-playback.json", Json::Object{ { "sorting", s.sorting }, { "hideUnsupported", s.hide_unsupported },
		{ "preferredHeight", s.preferred_height }, { "fallback", s.fallback } });
}

const char *label(Rating rating) {
	switch (rating) {
	case Rating::Recommended: return "Best Match";
	case Rating::Compatible: return "Compatible";
	case Rating::MayStutter: return "May Stutter";
	case Rating::Unsupported: return "Unsupported";
	case Rating::Unknown: return "Unknown";
	}
	return "Unknown";
}

Format advertised_format(const StreamItem &s) {
	const std::string url_path = s.url.substr(0, s.url.find_first_of("?#"));
	const std::string text = lowercase(s.name.substr(0, 512) + " " + s.description.substr(0, 1024) + " " +
			s.filename.substr(0, 512) + " " + url_path.substr(url_path.find_last_of('/') + 1, 256));
	Format f;
	if (contains(text, "2160p") || contains(text, "4k") || contains(text, "uhd")) f.height = 2160;
	else if (contains(text, "1440p")) f.height = 1440;
	else if (contains(text, "1080p")) f.height = 1080;
	else if (contains(text, "720p")) f.height = 720;
	else if (contains(text, "480p")) f.height = 480;
	const int inferred = dimension_height(text);
	if (!f.height || inferred > 1088) f.height = std::max(f.height, inferred);
	f.fps = reading_before(text, "fps", 240, 1);
	f.kbps = reading_before(text, "mbps", 300000, 1000);
	if (!f.kbps) f.kbps = reading_before(text, "kbps", 300000, 1);
	f.ten_bit = contains(text, "10bit") || contains(text, "10-bit") || contains(text, "main10");
	f.hdr = contains(text, "hdr") || contains(text, "hdr10") || contains(text, "hdr10+") ||
			contains(text, "dolby vision") || contains(text, "dovi") || contains(text, "hlg");

	if (contains(text, "av1")) f.video = "av1";
	else if (contains(text, "hevc") || contains(text, "h265") || contains(text, "h.265") || contains(text, "x265")) f.video = "hevc";
	else if (contains(text, "h264") || contains(text, "h.264") || contains(text, "x264") || contains(text, "avc")) f.video = "h264";
	else if (contains(text, "vp9")) f.video = "vp9";
	else if (contains(text, "vp8")) f.video = "vp8";
	if (contains(text, "truehd")) f.audio = "truehd";
	else if (contains(text, "eac3") || contains(text, "e-ac3") || contains(text, "ddp")) f.audio = "eac3";
	else if (contains(text, "ac3")) f.audio = "ac3";
	else if (contains(text, "dts") || contains(text, "dts-hd")) f.audio = "dts";
	else if (contains(text, "opus")) f.audio = "opus";
	else if (contains(text, "flac")) f.audio = "flac";
	else if (contains(text, "aac")) f.audio = "aac";
	if (contains(text, "m3u8") || contains(text, "hls")) f.container = "hls";
	else if (contains(text, "mkv") || contains(text, "matroska")) f.container = "matroska";
	else if (contains(text, "mp4") || contains(text, "m4v")) f.container = "mp4";
	else if (contains(text, "webm")) f.container = "webm";
	else if (contains(text, "mpegts") || contains(text, "m2ts")) f.container = "mpegts";
	return f;
}

Assessment assess_format(const StreamItem &s, bool hardware, const Format *observed) {
	if (s.playable_url().empty()) return { Rating::Unsupported, s.unsupported_reason() };

	const Format f = observed ? *observed : advertised_format(s);
	const std::string evidence = observed ? "Detected " : "Advertised ";
	const auto result = [&](Rating rating, const std::string &reason) {
		Assessment a{ rating, reason, f.height, 0 };
		a.recommended = rating == Rating::Recommended;
		a.route = f.container == "hls" ? 0 : 2;
		return a;
	};
	if (observed && f.video_decoder_missing) {
		return result(Rating::Unsupported, "This build has no decoder for detected " + f.video + " video");
	}
	const bool hls = f.container == "hls";
	const bool mismatch = hardware && ((!f.container.empty() && f.container != "mp4") ||
			(!f.video.empty() && f.video != "h264"));
	if (mismatch) return result(observed ? Rating::Unsupported : Rating::MayStutter,
			evidence + (hls ? "HLS requires playlist playback this client lacks"
							: "format may require the software FFmpeg player"));
	// FFmpeg opens the playlist and its segments itself; the range reader never
	// sees an HLS URL. Unknown codecs still deserve a cautious rating.
	if (hls && f.video.empty()) {
		return result(Rating::MayStutter, evidence + "HLS playlist without a codec hint");
	}
#if defined(STREMIO_PS4)
	// The PS4 decoder budget is 1080p. The same rule must not run on the PC
	// build, where the FFmpeg player decodes 4K, 10-bit and HDR files itself:
	// there it rated every 4K source "May Stutter" and Play Best refused it.
	if (f.height > 1080 || f.fps > 45 || f.kbps > 20000 || f.hdr || f.ten_bit || f.video == "av1") {
		std::string reason;
		if (f.height > 1080) reason += std::to_string(f.height) + "p, ";
		if (f.fps > 45) reason += std::to_string(f.fps) + " fps, ";
		if (f.kbps > 20000) reason += std::to_string(f.kbps / 1000) + " Mbps, ";
		if (f.hdr) reason += "HDR, ";
		if (f.ten_bit) reason += "10-bit, ";
		if (f.video == "av1") reason += "AV1, ";
		reason.resize(reason.size() - 2);
		return result(Rating::MayStutter, evidence + reason + " can strain PS4 playback");
	}
#endif
	if (f.video.empty() || f.height == 0 || f.container.empty()) {
		return result(Rating::Unknown, evidence + "metadata does not specify video codec, resolution and container");
	}
	if (f.video == "h264" && (f.container == "mp4" || (!hardware && f.container == "matroska")) && f.audio == "aac") {
		return result(Rating::Recommended, evidence + "H.264 and AAC at " + std::to_string(f.height) + "p");
	}
	if (f.video == "h264" || (!hardware && (f.video == "hevc" || f.video == "vp8" || f.video == "vp9"))) {
		if (hardware && !f.audio.empty() && f.audio != "aac") {
			return result(Rating::MayStutter, evidence + f.audio + " audio may need software decoding");
		}
		return result(Rating::Compatible, evidence + f.video + " at " + std::to_string(f.height) + "p" +
				(f.audio.empty() ? "; audio is unspecified" : " with " + f.audio + " audio"));
	}
	return result(Rating::Unknown, evidence + "format has no reliable playback assessment");
}

History::History() {
	const Json data = read("stream-history.json");
	const auto now = platform::unix_time();
	for (const Json &item : data.elements()) {
		if (recent_.size() == HistoryLimit) break;
		if (item.is_object() && item["time"].as_int() + HistoryAge >= now) recent_.push_back(item);
	}
}

Assessment History::assess(const StreamItem &stream, bool hardware) const {
	const auto now = platform::unix_time();
	const std::string key = source_key(stream);
	const Format advertised = advertised_format(stream);
	const std::string family = format_key(advertised);
	Assessment result = assess_format(stream, hardware);
	// Format correction from history replaces the assessment, so keep swarm
	// health in its own variable and restore it after the replacement.
	const int availability = availability_of(stream);
	bool checked = false;
	for (const Json &item : recent_) {
		if (item["hardware"].as_bool() != hardware) continue;
		if (item["source"].as_string() == key) {
			if (!checked) {
				checked = true;
				const bool success = item["success"].as_bool();
				// An old failure has expired: the source is tried and ranked on its
				// format again instead of being treated as bad for two weeks.
				if (!success && item["time"].as_int() + FailureMemory < now) continue;
				const Format actual = unpack(item["observed"]);
				if (!actual.video.empty() || !actual.container.empty()) result = assess_format(stream, hardware, &actual);
				result.history = item["success"].as_bool() ? 3 : -3;
				result.reason += item["success"].as_bool() ? " | Played recently" : " | Failed recently";
			}
		} else if (!checked && !family.empty() && item["family"].as_string() == family && item["success"].as_bool()) {
			result.history = 1;
		}
	}
	result.availability = availability;
	if (result.availability == -1) result.reason += " | only one seeder";
	else if (result.availability == -2) result.reason += " | no seeders reported";
	return result;
}

void History::record(const StreamItem &stream, bool hardware, bool success, const Format &observed) {
	const std::string key = source_key(stream);
	for (auto it = recent_.begin(); it != recent_.end();) {
		if ((*it)["source"].as_string() == key && (*it)["hardware"].as_bool() == hardware) it = recent_.erase(it);
		else ++it;
	}
	recent_.insert(recent_.begin(), Json::Object{ { "source", key }, { "hardware", hardware }, { "success", success },
		{ "time", platform::unix_time() }, { "family", format_key(advertised_format(stream)) }, { "observed", pack(observed) } });
	if (recent_.size() > HistoryLimit) recent_.resize(HistoryLimit);
	write("stream-history.json", recent_);
}

int score(const Assessment &a, int preferred_height) {
	int value = 0;
	// Identity is the strongest single signal: a proven server copy is less
	// likely to be the wrong film than a release-name swarm stream.
	if (a.identified) value += 25;
	if (a.rating == Rating::Recommended) value += 10;
	else if (a.rating == Rating::Compatible) value += 6;
	// Availability and reliability outrank resume and the add-on's flag.
	if (a.availability >= 1) value += 8;
	else if (a.availability == -1) value -= 8;
	else if (a.availability <= -2) value -= 15;
	if (a.history > 0) value += 6;
	else if (a.history < 0) value -= 25;
	// Fewer moving parts: direct beats remux beats HLS.
	if (a.route >= 2) value += 10;
	else if (a.route == 1) value += 6;
	else value += 3;
	if (a.height == 0) {
		value += 5; // unknown is neutral, not a reason to reject
	} else if (preferred_height <= 0) {
		value += 6;
	} else {
		const int distance = std::abs(a.height - preferred_height);
		if (distance == 0) value += 12;
		else if (distance <= 360) value += 8;
		else if (distance <= 720) value += 4;
		else value += 2;
	}
	// Continuity is valuable but cannot rescue a failed or unproven source.
	if (a.has_resume) value += 8;
	// Advisory only: less than one reliability step or one resolution step.
	if (a.recommended) value += 2;
	return value;
}

bool preferred(const Assessment &a, const Assessment &b, int height) {
	const int sa = score(a, height);
	const int sb = score(b, height);
	if (sa != sb) return sa > sb;
	// Preserve the long-standing preference for a Recommended stream when two
	// differently-shaped candidates happen to produce the same score.
	if (a.rating != b.rating) return a.rating < b.rating;
	if (a.identified != b.identified) return a.identified;
	if (a.availability != b.availability) return a.availability > b.availability;
	if (a.history != b.history) return a.history > b.history;
	if (a.route != b.route) return a.route > b.route;
	if (a.height != b.height) {
		if (height == 0) return a.height > b.height;
		if (a.height == 0) return false;
		if (b.height == 0) return true;
		return std::abs(a.height - height) < std::abs(b.height - height);
	}
	if (a.has_resume != b.has_resume) return a.has_resume;
	return a.recommended && !b.recommended;
}

bool credible(const Assessment &a) {
	if (!video::dimensions_supported(0, a.height) || a.history < 0 || a.rating == Rating::Unsupported) return false;
	if (a.availability == -2) return false; // explicitly dead swarm
	return a.rating == Rating::Recommended || a.rating == Rating::Compatible || a.history > 0;
}

int best_candidate(const std::vector<Assessment> &list, int height) {
	int best = -1;
	for (int i = 0; i < static_cast<int>(list.size()); i++) {
		if (!credible(list[i])) continue;
		if (best < 0 || preferred(list[i], list[best], height)) best = i;
	}
	// Play Best must not pick a one-seeder torrent while a healthy alternative
	// exists, even when the weak torrent advertises a better format. The weak
	// source stays selectable by hand and remains the fallback when it is the
	// only credible candidate.
	if (best >= 0 && list[best].availability < 0) {
		int healthy = -1;
		for (int i = 0; i < static_cast<int>(list.size()); i++) {
			if (!credible(list[i]) || list[i].availability < 0) continue;
			if (healthy < 0 || preferred(list[i], list[healthy], height)) healthy = i;
		}
		if (healthy >= 0) best = healthy;
	}
	return best;
}

} // namespace smart
