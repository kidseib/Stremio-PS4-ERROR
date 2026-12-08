#include "test.h"
#include "fakes.h"
#include "../src/net/range_reader.h"
#include "../src/net/http_range.h"

TEST(http_range_validates_first_and_final_partial_blocks) {
	CHECK_EQ(http::validated_range_total("HTTP/1.1 206 Partial Content\r\nCoNtEnT-RaNgE: bytes 0-0/3218\r\n", 0, 0), 3218u);
	CHECK_EQ(http::validated_range_total("Content-Range:\tbytes 3100-3217/3218 \r\n", 3100, 5000), 3218u);
	CHECK_EQ(http::content_length("X-Content-Length: 999\r\nContent-Length: 3218\r\n"), 3218u);
}

TEST(http_range_rejects_ambiguous_or_out_of_bounds_responses) {
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 1-100/1000\r\n", 0, 99), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-98/1000\r\n", 0, 99), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-99/99\r\n", 0, 99), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-0/*\r\n", 0, 0), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-0/18446744073709551616\r\n", 0, 0), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-0/123junk\r\n", 0, 0), 0u);
	CHECK_EQ(http::validated_range_total("Content-Range: bytes 0-0/123\r\ncontent-range: bytes 0-0/123\r\n", 0, 0), 0u);
	CHECK_EQ(http::validated_range_total("X-Content-Range: bytes 0-0/123\r\n", 0, 0), 0u);
	CHECK_EQ(http::content_length("Content-Length: 10, 20\r\n"), 0u);
}

TEST(http_range_reader_retries_short_reads_before_caching) {
	fake::reset();
	std::atomic<int> block_fetches{0};
	fake::range_handler = [&](uint64_t, uint64_t end, std::vector<uint8_t> &data, uint64_t *total) {
		*total = 6;
		data.assign(end == 0 || ++block_fetches == 1 ? 1 : 6, 0x42);
		return 206;
	};
	RangeReader reader("https://example.test/test.mp4", {});
	CHECK(reader.open());
	uint8_t buffer[6] = {};
	CHECK_EQ(reader.read(0, buffer, sizeof(buffer)), 6);
	CHECK_EQ(buffer[5], 0x42);
	CHECK_EQ(block_fetches.load(), 2);

	const ByteSource::Metrics metrics = reader.metrics();
	CHECK_EQ(metrics.bytes_downloaded, 6u);
	CHECK(metrics.requests >= 1u);
	CHECK(metrics.average_bps > 0);
	CHECK(!metrics.torrent);
	CHECK_EQ(metrics.torrent_peers, -1);
}

TEST(http_range_reader_rejects_full_size_body_from_error_response) {
	fake::reset();
	std::atomic<int> block_fetches{0};
	fake::range_handler = [&](uint64_t, uint64_t end, std::vector<uint8_t> &data, uint64_t *total) {
		*total = 6;
		data.assign(end + 1, 0x42);
		if (end == 0) return 206;
		++block_fetches;
		return 503;
	};
	RangeReader reader("https://example.test/test.mp4", {});
	CHECK(reader.open());
	uint8_t buffer[6] = {};
	CHECK_EQ(reader.read(0, buffer, sizeof(buffer)), -1);
	CHECK_EQ(block_fetches.load(), 3);
}

TEST(http_range_reader_rejects_changed_file_size) {
	fake::reset();
	fake::range_handler = [](uint64_t, uint64_t end, std::vector<uint8_t> &data, uint64_t *total) {
		*total = end == 0 ? 6 : 7;
		data.assign(end + 1, 0x42);
		return 206;
	};
	RangeReader reader("https://example.test/test.mp4", {});
	CHECK(reader.open());
	uint8_t buffer[6] = {};
	CHECK_EQ(reader.read(0, buffer, sizeof(buffer)), -1);
	CHECK(reader.error().find("changed the video length") != std::string::npos);
}

TEST(range_network_errors_are_retryable_but_protocol_errors_are_not) {
	// A dropped or timed-out connection can recover; a malformed range answer
	// or changed file size cannot, and must not wait out the 15 s grace.
	CHECK(retryable_connection_error("Couldn't connect to server"));
	CHECK(retryable_connection_error("Connection reset by peer"));
	CHECK(retryable_connection_error("Operation timed out"));
	CHECK(!retryable_connection_error("Provider returned an invalid Content-Range"));
	CHECK(!retryable_connection_error("Provider returned a short byte range"));
	CHECK(!retryable_connection_error("Provider changed the video length during playback"));
}
