// Start-up machine profile: reads the machine Prism starts on and picks safe
// buffer, thread, cache and probing sizes. The PS4 keeps a fixed profile.
// His own choices in Settings live in Overrides and always win.
#pragma once

#include <cstdint>
#include <string>

namespace system_profile {

enum class Tier { Low, Balanced, High, Max };

struct Inputs {
	int cores = 0;             // logical processors
	int mhz = 0;               // per-core clock, 0 when unknown
	uint64_t ram_mb = 0;       // total physical memory
	uint64_t free_ram_mb = 0;
	std::string gpu;           // empty when it cannot be read cheaply
	uint64_t gpu_mb = 0;
	int ssd = -1;              // 1 = SSD, 0 = spinning, -1 = unknown
	std::string os;
	bool readable = false;     // at least cores and RAM were read
};

struct Values {
	int decode_threads = 2;     // 0 = FFmpeg chooses from the core count
	int avio_kb = 256;          // FFmpeg network read buffer
	int range_workers = 4;      // parallel HTTP range connections
	int range_ahead_mb = 24;    // downloaded ahead of the read position
	int torrent_peers = 30;     // completed peer connections
	int torrent_readahead_min_mb = 40;
	int torrent_readahead_max_mb = 112;
	int torrent_cache_mb = 160; // verified pieces held in memory
	int art_cache_mb = 96;      // poster textures
	int metadata_entries = 512; // poster cache entries on disk; 0 = no limit
	int probe_streams = 2;      // Play Best candidates checked at once; 0 = off
	int art_disk_mb = 96;       // saved pictures on disk (see net/artwork); 0 = none
};

struct Profile {
	Tier tier = Tier::Balanced;
	const char *label = "balanced";
	int cores = 0;
	Values values;
	std::string summary; // "balanced: 6 cores, 32 GB, NVIDIA GeForce RTX 3080"
	std::string reason;
	bool fallback = false; // the machine could not be read
};

// What he changed in Settings. -1 keeps the profile value.
struct Overrides {
	int decode_threads = -1;
	int range_ahead_mb = -1;
	int art_cache_mb = -1;
	int probe_streams = -1;
	int torrent_peers = -1;
	bool any() const {
		return decode_threads >= 0 || range_ahead_mb >= 0 || art_cache_mb >= 0 ||
				probe_streams >= 0 || torrent_peers >= 0;
	}
};

// Pure: fake hardware numbers in, profile out. This is what the test feeds.
Profile choose(const Inputs &in);
// Pure: the profile with his own values on top, with safe clamps.
Values effective(const Profile &profile, const Overrides &overrides);

// Reads this machine (bounded to about 0.15 s), loads his overrides, logs.
// Safe to call once at start, after platform::init().
void initialize();
const Profile &current();
const Values &values();
const Overrides &overrides();
// Saves his settings; true when the file was written. Changes apply at once.
bool set_overrides(const Overrides &overrides);
// Drops his overrides and goes back to the profile.
bool use_profile();

} // namespace system_profile
