// Failure classification: each stage must be distinguishable, because the fix
// for a dead torrent is not the fix for a decoder.
#include "../src/core/failure.h"
#include "test.h"

TEST(failure_only_names_a_torrent_when_the_message_does) {
	// An add-on named NoTorrent is a name, not a torrent verdict: the 404 that
	// follows it is evidence about one request only.
	CHECK(failure::classify("NoTorrent 404") == failure::Stage::ResourceMissing);
	CHECK(failure::classify("NoTorrent: HTTP 404 for stream URL") == failure::Stage::ResourceMissing);
	CHECK(failure::classify("NoTorrent: torrent not found") == failure::Stage::TorrentMissing);
	CHECK(failure::classify("404 torrent file not found") == failure::Stage::TorrentMissing);
	CHECK(failure::classify("the torrent is gone") == failure::Stage::TorrentMissing);
	// 1.8: a 404 or a console code alone is not proof of a torrent cause.
	CHECK(failure::classify("404 on stream") == failure::Stage::ResourceMissing);
	CHECK(failure::classify("GET /stream answered 404") == failure::Stage::ResourceMissing);
	CHECK(failure::classify("open failed 0x80951D78") == failure::Stage::Unknown);
	CHECK(failure::classify("404 Not Found") == failure::Stage::ResourceMissing);
	CHECK(std::string(failure::advice(failure::Stage::ResourceMissing)).find("does not prove") !=
			std::string::npos);
}

TEST(failure_stages_are_separated) {
	CHECK(failure::classify("decoder init failed: unsupported codec") == failure::Stage::Decoder);
	CHECK(failure::classify("timed out connecting to tracker") == failure::Stage::Network);
	CHECK(failure::classify("no peers for info hash") == failure::Stage::Peers);
	CHECK(failure::classify("tracker lookup returned nothing") == failure::Stage::Peers);
	CHECK(failure::classify("403 Forbidden") == failure::Stage::Auth);
	CHECK(failure::classify("stream stalled while buffering") == failure::Stage::Buffering);
	CHECK(failure::classify("add-on manifest could not be parsed") == failure::Stage::Addon);
	CHECK(failure::classify("no space left on disk") == failure::Stage::Storage);
	CHECK(failure::classify("something odd") == failure::Stage::Unknown);
	CHECK(failure::classify("") == failure::Stage::Unknown);
}

TEST(failure_summary_counts_stages_without_text) {
	failure::clear();
	CHECK(failure::summary().empty());
	failure::note(failure::Stage::TorrentMissing);
	failure::note(failure::Stage::TorrentMissing);
	failure::note(failure::Stage::Decoder);
	failure::note(failure::Stage::ResourceMissing);
	CHECK(failure::summary() == "torrent missing=2 resource missing=1 decoder=1");
	failure::clear();
	CHECK(failure::summary().empty());
		CHECK(std::string(failure::advice(failure::Stage::TorrentMissing)).find("torrent is gone") !=
			std::string::npos);
}
