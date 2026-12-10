// Disc cache for verified torrent pieces.
//
// The engine keeps the pieces it just read in memory; this module keeps them
// on disk as well, one file per piece, so a seek far ahead and a rewatch come
// from the disk instead of the swarm.
//
// Layout: <dir>/<info-hash-hex>/<piece-index>.piece, written as .piece.tmp and
// renamed, so a half-written piece is never read. A torrent folder is the unit
// of eviction: when the profile's cap is reached, the least recently written
// folders go first, and the folder of the torrent playing now never goes.
//
// The dir and the cap arrive once at start (torrent::cache::set). Without them
// the cache is off and the engine behaves exactly as before.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace torrent {
namespace cache {

// Called once at start with platform::data_dir() + "torrent-cache/" and the
// profile's cap in bytes. An empty dir turns the cache off.
void set(const std::string &dir, uint64_t max_bytes);
// The same cap again after the profile changed: the cache shrinks to it at once
// (oldest torrents first) instead of waiting for the next start.
void set_cap(uint64_t max_bytes);

bool enabled();
std::string dir();
uint64_t max_bytes();

// One piece file.
std::string folder_for(const uint8_t info_hash[20]);
bool has(const uint8_t info_hash[20], int index);
bool load(const uint8_t info_hash[20], int index, std::vector<uint8_t> &out);
// Writes the piece and keeps the cache under the cap (evicting other torrents
// first). Returns false when the cap leaves no room: playback carries on from
// the network and the disk cache simply stops growing.
bool store(const uint8_t info_hash[20], int index, const std::vector<uint8_t> &data);

// Piece indexes already on disk, ascending; read once when a torrent opens so
// the engine knows what it does not have to ask the swarm for.
std::vector<int> cached(const uint8_t info_hash[20]);

// Bytes held by every torrent folder under the cache dir.
uint64_t total_bytes();

// Drops least recently written torrent folders until the folder is under the
// cap. `keep_hash` (the torrent playing now) is never dropped. Returns bytes
// freed. Logs one line when it drops something.
uint64_t enforce(const uint8_t keep_hash[20]);

} // namespace cache
} // namespace torrent
