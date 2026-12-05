// Turns a failed stream/playback message into one honest stage and one next
// step. The point is to stop blaming "the torrent" for everything: a missing
// torrent, a dead swarm, an add-on that never answered and a decoder that
// cannot take the codec are different problems with different fixes.
//
// 1.8 narrows what may be claimed. An HTTP 404 means one request's resource was
// not found; on its own it says nothing about a torrent. 0x80951D78 is a
// console error code, not a cause. TorrentMissing is only returned when the
// message itself names a missing torrent (NoTorrent), and everything else that
// is merely a 404 becomes ResourceMissing with an explicit "we cannot tell".
//
// Classification only inspects the message text the app already shows; it adds
// no network calls and never logs URLs, tokens or add-on payloads.
#pragma once

#include <string>

namespace failure {

enum class Stage {
	Unknown,
	Addon,          // add-on/manifest/catalog request failed or answered badly
	Auth,            // 401/403, expired or refused token
	TorrentMissing,  // the message itself names a missing torrent (NoTorrent)
	ResourceMissing, // 404/410 without a torrent cause: the address is gone
	Peers,           // no peers / trackers quiet
	Buffering,       // stalls after playback started
	Decoder,         // codec or hardware decoder refused the stream
	Network,         // DNS, connect, timeout
	Storage,         // disk full, write permission
	Count,
};

const char *stage_name(Stage stage);
// One short, actionable sentence; empty string for Unknown.
const char *advice(Stage stage);
Stage classify(const std::string &message);
// The HTTP status named in a message ("HTTP 404", "status 503"), or 0. Numeric
// only: messages are otherwise never copied anywhere.
int http_status(const std::string &message);

// Counts by stage for the diagnostics snapshot: numbers only, no message text.
void note(Stage stage);
std::string summary(); // "" when nothing failed
void clear();

} // namespace failure
