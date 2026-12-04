#include "failure.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace failure {
namespace {

int g_counts[9];

std::string lower(const std::string &text) {
	std::string out = text;
	std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return out;
}

bool has(const std::string &text, const char *needle) { return text.find(needle) != std::string::npos; }

} // namespace

const char *stage_name(Stage stage) {
	switch (stage) {
		case Stage::Addon: return "add-on";
		case Stage::Auth: return "authorisation";
		case Stage::TorrentMissing: return "torrent missing";
		case Stage::Peers: return "no peers";
		case Stage::Buffering: return "buffering";
		case Stage::Decoder: return "decoder";
		case Stage::Network: return "network";
		case Stage::Storage: return "storage";
		default: return "unknown";
	}
}

const char *advice(Stage stage) {
	switch (stage) {
		case Stage::Addon: return "The add-on failed, not Prism: try another stream or refresh that add-on.";
		case Stage::Auth: return "Sign in to this add-on again; its token was refused.";
		case Stage::TorrentMissing: return "This stream's torrent is gone (NoTorrent 404). Pick a different stream.";
		case Stage::Peers: return "Nobody is sharing this torrent right now. Try a more popular stream.";
		case Stage::Buffering: return "The stream stalled mid-playback; try a lower quality or another stream.";
		case Stage::Decoder: return "This codec is not supported here; try another stream or the FFmpeg player.";
		case Stage::Network: return "The connection failed; check the network and try again.";
		case Stage::Storage: return "Prism could not write its cache or downloads; free some space.";
		default: return "";
	}
}

Stage classify(const std::string &message) {
	const std::string text = lower(message);
	if (text.empty()) return Stage::Unknown;

	// The console's NoTorrent signature comes first: the add-on pointed at a
	// torrent the indexer no longer has, which is a dead stream, not a network
	// fault and not a decoder fault.
	if (has(text, "0x80951d78") || has(text, "notorrent") || has(text, "no torrent") ||
			(has(text, "404") && (has(text, "torrent") || has(text, "stream")))) {
		return Stage::TorrentMissing;
	}
	if (has(text, "decoder") || has(text, "codec") || has(text, "avcodec") || has(text, "unsupported video")) {
		return Stage::Decoder;
	}
	if (has(text, "401") || has(text, "403") || has(text, "unauthor") || has(text, "token expired")) return Stage::Auth;
	// A timeout wins over the word "tracker": the tracker never answered, which
	// is a connection problem, not a swarm with no peers.
	if (has(text, "timed out") || has(text, "timeout") || has(text, "couldn't connect") || has(text, "dns") ||
			has(text, "network") || has(text, "resolve")) {
		return Stage::Network;
	}
	if (has(text, "no peers") || has(text, "0 peers") || has(text, "no seeders") || has(text, "tracker")) {
		return Stage::Peers;
	}
	if (has(text, "buffering") || has(text, "stalled") || has(text, "starv")) return Stage::Buffering;
	if (has(text, "addon") || has(text, "add-on") || has(text, "manifest") || has(text, "catalog")) return Stage::Addon;
	if (has(text, "disk") || has(text, "storage") || has(text, "no space") || has(text, "permission")) {
		return Stage::Storage;
	}
	return Stage::Unknown;
}

void note(Stage stage) { g_counts[(int)stage]++; }

std::string summary() {
	std::string out;
	for (int i = 1; i < 9; i++) {
		if (g_counts[i] == 0) continue;
		char part[48];
		snprintf(part, sizeof(part), "%s=%d ", stage_name((Stage)i), g_counts[i]);
		out += part;
	}
	if (!out.empty()) out.pop_back();
	return out;
}

void clear() { std::fill(std::begin(g_counts), std::end(g_counts), 0); }

} // namespace failure
