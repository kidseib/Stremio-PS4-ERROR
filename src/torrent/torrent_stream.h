// Streams one file of a torrent to the video player, on the console itself
// (no streaming server). open() finds peers (trackers, DHT, PEX), fetches the
// torrent's info from them (ut_metadata) and picks the file; read() then
// waits for the pieces under the read position, which the engine downloads
// first, followed by the next ~40 MiB.
//
// Verified pieces live in a memory cache and, when the profile allows it, on
// disk too (src/torrent/cache.cpp): <data dir>/torrent-cache/<info-hash>/.
// The disk copy is why a seek far ahead and a rewatch do not download again.
// It is download-only: pieces are never served to anyone.
#pragma once

#include "../net/byte_source.h"

#include <memory>

namespace torrent {
class Engine;
}

class TorrentStream : public ByteSource {
public:
	explicit TorrentStream(const std::string &magnet);
	~TorrentStream() override; // stops the engine

	bool open() override;
	int read(uint64_t pos, uint8_t *buf, int len) override;
	uint64_t size() const override;
	void abort() override;
	std::string error() override;
	std::string status() override;
	Metrics metrics() override;

private:
	std::shared_ptr<torrent::Engine> engine_; // shared with the engine's threads
};
