#pragma once

#include "models.h"

namespace smart {

enum class Rating { Recommended, Compatible, Unknown, MayStutter, Unsupported };

struct Format {
	std::string video, audio, container;
	int height = 0, fps = 0, kbps = 0;
	bool hdr = false, ten_bit = false, video_decoder_missing = false;
};

struct Settings {
	bool sorting = true;
	bool hide_unsupported = true;
	int preferred_height = 1080; // 0 = no preference
	bool fallback = false;
};

struct Assessment {
	Rating rating = Rating::Unknown;
	std::string reason;
	int height = 0;
	int history = 0;
};

class History {
public:
	History();
	Assessment assess(const StreamItem &stream, bool hardware) const;
	void record(const StreamItem &stream, bool hardware, bool success, const Format &observed = {});
private:
	Json::Array recent_;
};

Settings load_settings();
bool save_settings(const Settings &settings);
const char *label(Rating rating);
Format advertised_format(const StreamItem &stream);
Assessment assess_format(const StreamItem &stream, bool hardware, const Format *observed = nullptr);
bool preferred(const Assessment &a, const Assessment &b, int preferred_height);

} // namespace smart
