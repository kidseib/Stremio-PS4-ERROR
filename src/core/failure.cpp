#include "failure.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace failure {
namespace {

int g_counts[(int)Stage::Count];

std::string lower(const std::string &text) {
	std::string out = text;
	std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return out;
}

bool has(const std::string &text, const char *needle) { return text.find(needle) != std::string::npos; }

// Whole-word check: an add-on called "NoTorrent" in a message prefix is a name,
// not a claim that the torrent is missing, so only the standalone word counts.
bool has_word(const std::string &text, const char *word) {
	const std::string w = word;
	size_t at = text.find(w);
	while (at != std::string::npos) {
		const bool left = at == 0 || !std::isalnum((unsigned char)text[at - 1]);
		const bool right = at + w.size() >= text.size() || !std::isalnum((unsigned char)text[at + w.size()]);
		if (left && right) return true;
		at = text.find(w, at + 1);
	}
	return false;
}

} // namespace

const char *stage_name(Stage stage) {
	switch (stage) {
		case Stage::Addon: return "add-on";
		case Stage::Auth: return "authorisation";
		case Stage::TorrentMissing: return "torrent missing";
		case Stage::ResourceMissing: return "resource missing";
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
		case Stage::TorrentMissing: return "The add-on says this stream's torrent is gone. Pick a different stream.";
		case Stage::ResourceMissing: return "A request answered 404, so something at that address is gone. That alone does not prove the torrent is missing; pick another stream and export diagnostics if it repeats.";
		case Stage::Peers: return "Nobody is sharing this torrent right now. Try a more popular stream.";
		case Stage::Buffering: return "The stream stalled mid-playback; try a lower quality or another stream.";
		case Stage::Decoder: return "This codec is not supported here; try another stream or the FFmpeg player.";
		case Stage::Network: return "The connection failed; check the network and try again.";
		case Stage::Storage: return "Prism could not write its cache or downloads; free some space.";
		default: return "";
	}
}

int http_status(const std::string &message) {
	for (size_t i = 0; i + 3 <= message.size(); i++) {
		if (!std::isdigit((unsigned char)message[i])) continue;
		const bool boundary = i == 0 || !std::isdigit((unsigned char)message[i - 1]);
		if (!boundary || i + 3 > message.size()) continue;
		if (!std::isdigit((unsigned char)message[i + 1]) || !std::isdigit((unsigned char)message[i + 2])) continue;
		if (i + 3 < message.size() && std::isdigit((unsigned char)message[i + 3])) continue;
		const int code = std::stoi(message.substr(i, 3));
		if (code >= 100 && code <= 599) return code;
	}
	return 0;
}

Stage classify(const std::string &message) {
	const std::string text = lower(message);
	if (text.empty()) return Stage::Unknown;

	// TorrentMissing requires the message to name a missing torrent. 404 and
	// 0x80951D78 are evidence about one request, not proof of a torrent cause,
	// so neither is sufficient alone.
	const bool torrent_word = has_word(text, "torrent") || has_word(text, "torrents");
	if (has(text, "no torrent") || has(text, "torrent not found") || has(text, "torrent missing") ||
			has(text, "torrent is gone") || has(text, "torrent is missing")) {
		return Stage::TorrentMissing;
	}
	if (torrent_word && (has(text, "not found") || has(text, "missing") || has(text, "gone"))) {
		return Stage::TorrentMissing;
	}
	if (has(text, "0x80951d78") && torrent_word) return Stage::TorrentMissing;
	if (has(text, "404") || has(text, "410") || has(text, "not found")) {
		// A resource request failed. Whether that is a removed torrent, an
		// expired add-on URL or a wrong base path is not knowable here.
		return Stage::ResourceMissing;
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

void note(Stage stage) {
	const int index = (int)stage;
	if (index > 0 && index < (int)Stage::Count) g_counts[index]++;
}

std::string summary() {
	std::string out;
	for (int i = 1; i < (int)Stage::Count; i++) {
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
