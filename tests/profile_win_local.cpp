// Start-up profile test: feeds fake hardware numbers to the pure profile
// choice and checks the numbers, the fallback and the owner's overrides. It
// needs no machine, no window and no network; the Windows target runs it in
// CTest, and the same file builds on a Linux host for a quick check.
#include "../src/core/system_profile.h"
#include "../src/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

#define REQUIRE(expr)                                                                        \
	do {                                                                                     \
		if (!(expr)) {                                                                       \
			std::fprintf(stderr, "Failed: %s (%s:%d)\n", #expr, __FILE__, __LINE__);          \
			std::exit(1);                                                                    \
		}                                                                                    \
	} while (false)

// The profile module logs and keeps its override file through the platform
// layer. This test only calls the pure functions, so those are stubs.
namespace platform {
void log(const char *, ...) {}
std::string data_dir() { return "/tmp/prism-profile-test/"; }
bool read_file(const std::string &, std::string &) { return false; }
bool write_file(const std::string &, const std::string &) { return true; }
bool replace_file(const std::string &, const std::string &) { return true; }
bool remove_file(const std::string &) { return true; }
} // namespace platform

namespace {

using namespace system_profile;

Inputs machine(int cores, uint64_t ram_mb, int ssd, const char *gpu = "") {
	Inputs in;
	in.readable = true;
	in.cores = cores;
	in.ram_mb = ram_mb;
	in.ssd = ssd;
	in.gpu = gpu;
	return in;
}

void check_low() {
	const Profile p = choose(machine(2, 3072, 0));
	REQUIRE(p.tier == Tier::Low);
	REQUIRE(std::string(p.label) == "low");
	REQUIRE(p.values.decode_threads == 1);
	REQUIRE(p.values.range_workers == 2);
	REQUIRE(p.values.range_ahead_mb == 12);
	REQUIRE(p.values.torrent_peers == 15);
	REQUIRE(p.values.torrent_cache_mb == 96);
	REQUIRE(p.values.art_cache_mb == 64);
	REQUIRE(p.values.metadata_entries == 256);
	REQUIRE(p.values.probe_streams == 1);
	REQUIRE(p.values.art_disk_mb == 48);
}

void check_balanced() {
	const Profile p = choose(machine(6, 8192, 1, "Test GPU"));
	REQUIRE(p.tier == Tier::Balanced);
	REQUIRE(std::string(p.label) == "balanced");
	REQUIRE(p.values.decode_threads == 2);
	REQUIRE(p.values.range_workers == 4);
	REQUIRE(p.values.range_ahead_mb == 24);
	REQUIRE(p.values.torrent_peers == 30);
	REQUIRE(p.values.torrent_readahead_min_mb == 40);
	REQUIRE(p.values.torrent_readahead_max_mb == 112);
	REQUIRE(p.values.art_cache_mb == 96);
	REQUIRE(p.values.art_disk_mb == 96);
	REQUIRE(p.values.probe_streams == 2);
	REQUIRE(p.summary == "balanced: 6 cores, 8.0 GB, Test GPU");
}

void check_high() {
	const Profile p = choose(machine(8, 16384, 1));
	REQUIRE(p.tier == Tier::High);
	REQUIRE(std::string(p.label) == "high");
	REQUIRE(p.values.decode_threads == 4);
	REQUIRE(p.values.range_workers == 6);
	REQUIRE(p.values.range_ahead_mb == 36);
	REQUIRE(p.values.torrent_peers == 50);
	REQUIRE(p.values.torrent_cache_mb == 256);
	REQUIRE(p.values.art_cache_mb == 160);
	REQUIRE(p.values.metadata_entries == 1024);
	REQUIRE(p.values.probe_streams == 3);
}

void check_max_needs_an_ssd() {
	const Profile ssd = choose(machine(16, 32768, 1));
	REQUIRE(ssd.tier == Tier::Max);
	REQUIRE(std::string(ssd.label) == "max");
	REQUIRE(ssd.values.decode_threads == 0); // FFmpeg chooses from the cores
	REQUIRE(ssd.values.avio_kb == 1024);
	REQUIRE(ssd.values.range_workers == 8);
	REQUIRE(ssd.values.range_ahead_mb == 48);
	REQUIRE(ssd.values.torrent_peers == 80);
	REQUIRE(ssd.values.torrent_cache_mb == 384);
	REQUIRE(ssd.values.art_cache_mb == 256);
	REQUIRE(ssd.values.probe_streams == 4);

	// The same cores and RAM on a spinning disk stay at "high".
	const Profile hdd = choose(machine(16, 32768, 0));
	REQUIRE(hdd.tier == Tier::High);
	REQUIRE(hdd.values.torrent_peers == 50);
}

void check_fallback() {
	Inputs in;
	const Profile p = choose(in);
	REQUIRE(p.fallback);
	REQUIRE(p.tier == Tier::Balanced);
	REQUIRE(p.summary == "balanced: hardware could not be read");
	REQUIRE(p.values.decode_threads == 2);
	REQUIRE(p.values.probe_streams == 2);
}

void check_overrides_win() {
	const Profile p = choose(machine(8, 16384, 1));
	Overrides o;
	o.decode_threads = 8;
	o.range_ahead_mb = 48;
	o.art_cache_mb = 200;
	o.probe_streams = 0;
	o.torrent_peers = 99;
	const Values v = effective(p, o);
	REQUIRE(v.decode_threads == 8);
	REQUIRE(v.range_ahead_mb == 48);
	REQUIRE(v.art_cache_mb == 200);
	REQUIRE(v.probe_streams == 0);
	REQUIRE(v.torrent_peers == 99);
	// Values he did not change stay on the profile.
	REQUIRE(v.range_workers == p.values.range_workers);
	REQUIRE(v.torrent_readahead_min_mb == p.values.torrent_readahead_min_mb);
	REQUIRE(v.metadata_entries == p.values.metadata_entries);
	// His stored object is not mutated by applying it.
	REQUIRE(p.values.decode_threads == 4);

	Overrides wild;
	wild.decode_threads = 999;
	wild.probe_streams = 99;
	wild.torrent_peers = 9999;
	wild.range_ahead_mb = 1;
	wild.art_cache_mb = 1;
	const Values clamped = effective(p, wild);
	REQUIRE(clamped.decode_threads == 16);
	REQUIRE(clamped.probe_streams == 4);
	REQUIRE(clamped.torrent_peers == 200);
	REQUIRE(clamped.range_ahead_mb == 4);
	REQUIRE(clamped.art_cache_mb == 32);
}

} // namespace

int main() {
	check_low();
	check_balanced();
	check_high();
	check_max_needs_an_ssd();
	check_fallback();
	check_overrides_win();
	std::printf("profile_win_local: ok\n");
	return 0;
}
