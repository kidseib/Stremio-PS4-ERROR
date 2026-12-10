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
	// 1.9.0 known availability: 1 healthy/direct, 0 unknown, -1 one seeder,
	// -2 no seeders. Unknown is neutral, never zero: a source with no swarm
	// information must not be treated as dead.
	int availability = 0;
	// The seed count the add-on reported, -1 when it reported none. Availability
	// is the coarse verdict (is this swarm alive at all); this is the tie-break
	// between two sources that are both alive and equally compatible.
	int seeders = -1;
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
// User-facing label: Best Match, Compatible, May Stutter, Unknown, Unsupported.
const char *label(Rating rating);
Format advertised_format(const StreamItem &stream);
Assessment assess_format(const StreamItem &stream, bool hardware, const Format *observed = nullptr);
bool preferred(const Assessment &a, const Assessment &b, int preferred_height);

// A source Play Best may start without asking: confidently compatible, or one
// this profile has already played successfully. Unknown and May Stutter are
// offered in the list, never launched automatically.
bool credible(const Assessment &a);
// Index of the best credible assessment in `list`, or -1 when none is
// credible. Ties resolve exactly like the list order (preferred()).
int best_candidate(const std::vector<Assessment> &list, int preferred_height);

} // namespace smart
