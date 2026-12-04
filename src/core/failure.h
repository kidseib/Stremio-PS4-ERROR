// Turns a failed stream/playback message into one honest stage and one next
// step. The point is to stop blaming "the torrent" for everything: a missing
// torrent (NoTorrent, 404), a dead swarm, an add-on that never answered and a
// decoder that cannot take the codec are different problems with different
// fixes, and the console report must say which one happened.
//
// Classification only inspects the message text the app already shows; it adds
// no network calls and never logs URLs, tokens or add-on payloads.
#pragma once

#include <string>

namespace failure {

enum class Stage {
	Unknown,
	Addon,          // add-on/manifest/catalog request failed or answered badly
	Auth,           // 401/403, expired or refused token
	TorrentMissing, // NoTorrent 404 / 0x80951D78: the torrent itself is gone
	Peers,          // no peers / trackers quiet
	Buffering,      // stalls after playback started
	Decoder,        // codec or hardware decoder refused the stream
	Network,        // DNS, connect, timeout
	Storage,        // disk full, write permission
};

const char *stage_name(Stage stage);
// One short, actionable sentence; empty string for Unknown.
const char *advice(Stage stage);
Stage classify(const std::string &message);

// Counts by stage for the diagnostics snapshot: numbers only, no message text.
void note(Stage stage);
std::string summary(); // "" when nothing failed
void clear();

} // namespace failure
