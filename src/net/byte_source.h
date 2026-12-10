// Random-access input for the video players: a file over HTTP (RangeReader)
// or a file inside a torrent (TorrentStream, src/torrent).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class ByteSource {
public:
	// Counters the player can show without inventing values. Throughput is
	// measured over the interval between calls; buffered_bytes is what the
	// source already holds ahead of the read position. Torrent-only fields
	// stay at -1 when the source is HTTP.
	struct Metrics {
		uint64_t bytes_downloaded = 0;
		uint64_t requests = 0;
		uint64_t retries = 0;
		uint64_t http_errors = 0;
		uint64_t timeouts = 0;
		uint64_t interruptions = 0;
		uint64_t buffered_bytes = 0;
		double throughput_bps = 0;
		double average_bps = 0;
		double peak_bps = 0;
		int active_workers = 0;
		bool torrent = false;
		int torrent_peers = -1;
		int torrent_sending = -1;
		int torrent_seeders = -1;
		int torrent_pieces = 0;
		int torrent_have = 0;
	};

	virtual ~ByteSource() = default;

	// Connects and learns the size (blocking). False on failure; see error().
	virtual bool open() = 0;
	// Copies up to `len` bytes at `pos` into `buf`, waiting for the download
	// if needed. Returns the byte count (possibly fewer than asked), 0 at the
	// end, -1 on error or abort.
	virtual int read(uint64_t pos, uint8_t *buf, int len) = 0;
	virtual uint64_t size() const = 0;
	// Makes pending and future reads return -1 (e.g. the player is closing).
	virtual void abort() = 0;
	virtual std::string error() = 0;
	// A progress line for the player while it waits (torrent peers and
	// speed); empty when there's nothing to say. Any thread.
	virtual std::string status() { return std::string(); }
	// Real counters for the diagnostics overlay. Any thread.
	virtual Metrics metrics() { return {}; }

	// http(s):// URLs and, unless PRISM_NO_TORRENT, magnet: links.
	static bool supports(const std::string &url);
	static std::unique_ptr<ByteSource> create(const std::string &url, const std::vector<std::string> &headers);
};
