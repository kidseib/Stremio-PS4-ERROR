// Windows-only stage-1 test for the torrent engine, with no swarm and no
// internet: a known magnet, the info-hash of a known .torrent, DNS, and a
// loopback TCP connection through src/torrent/net_windows.cpp. It does not
// start the engine; it proves that the network layer and the torrent core
// compile, link and work at the socket level.
#include "../src/net/http.h"
#include "../src/platform/platform.h"
#include "../src/torrent/bencode.h"
#include "../src/torrent/cache.h"
#include "../src/torrent/magnet.h"
#include "../src/torrent/net.h"
#include "../src/torrent/sha1.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#ifndef _WIN32
#error "torrent_win_local is a Windows-only test"
#endif

#define REQUIRE(expr)                                                                        \
	do {                                                                                     \
		if (!(expr)) {                                                                       \
			std::fprintf(stderr, "Failed: %s (%s:%d)\n", #expr, __FILE__, __LINE__);          \
			std::exit(1);                                                                    \
		}                                                                                    \
	} while (false)

// The torrent engine logs and reads the clock through the platform layer. The
// test links the whole engine, so it supplies those two functions itself.
namespace platform {
void log(const char *, ...) {}
// The start-up profile is linked in for TorrentStream's buffer sizes; this
// test never calls initialize(), so these only satisfy the linker.
std::string data_dir() { return "/tmp/prism-torrent-test/"; }
bool read_file(const std::string &, std::string &) { return false; }
bool write_file(const std::string &, const std::string &) { return false; }
bool replace_file(const std::string &, const std::string &) { return false; }
bool remove_file(const std::string &) { return false; }
double now() {
	using clock = std::chrono::steady_clock;
	static const clock::time_point start = clock::now();
	return std::chrono::duration<double>(clock::now() - start).count();
}
} // namespace platform

// trackers.cpp links against the real HTTP interface, which this test does
// not use.
namespace http {
Response perform(const Request &) {
	Response response;
	response.error = "no HTTP in this test";
	return response;
}
} // namespace http

namespace {

using torrent::Magnet;
using torrent::to_hex;

// The info dict of a tiny .torrent: one 5-byte file, one 16 KiB piece, and a
// 20-byte pieces string. Its SHA-1 (checked with Python's hashlib) is the
// info-hash a magnet link would carry.
const char *const INFO_DICT = "d6:lengthi5e4:name5:hello12:piece lengthi16384e6:pieces20:01234567890123456789e";
const char *const INFO_HASH = "417a2030923435a4b807d12beb87e9a6b950a2de";

void check_magnet() {
	Magnet m;
	REQUIRE(torrent::parse_magnet("magnet:?xt=urn:btih:08ada5a7a6183aae1e09d831df6748d566095a10&dn=Sintel"
								  "&tr=udp%3A%2F%2Fexplodie.org%3A6969&so=3",
			m));
	REQUIRE(to_hex(m.info_hash, 20) == "08ada5a7a6183aae1e09d831df6748d566095a10");
	REQUIRE(m.name == "Sintel");
	REQUIRE(m.file_index == 3);
	REQUIRE(m.trackers.size() == 1);
	REQUIRE(m.trackers[0] == "udp://explodie.org:6969");
}

void check_info_hash() {
	// A complete .torrent file, as bdecode would read it.
	const std::string file = std::string("d8:announce20:http://tracker.test/4:info") + INFO_DICT + "e";
	torrent::BNode root;
	REQUIRE(torrent::bdecode(file, root));
	const torrent::BNode *info = root.get("info");
	REQUIRE(info != nullptr);
	REQUIRE(info->begin != nullptr);
	REQUIRE(info->end > info->begin);

	// The same span the engine hashes after fetching the metadata.
	uint8_t hash[20];
	torrent::sha1(info->begin, (size_t)(info->end - info->begin), hash);
	REQUIRE(to_hex(hash, 20) == INFO_HASH);

	torrent::BNode decoded;
	REQUIRE(torrent::bdecode(std::string((const char *)info->begin, (size_t)(info->end - info->begin)), decoded));
	REQUIRE(decoded.get_string("name") == "hello");
	REQUIRE(decoded.get_int("length") == 5);
	REQUIRE(decoded.get_int("piece length") == 16384);
	REQUIRE(decoded.get_string("pieces").size() == 20);

	// The magnet built from that hash parses back to the same 20 bytes.
	Magnet m;
	REQUIRE(torrent::parse_magnet(std::string("magnet:?xt=urn:btih:") + INFO_HASH, m));
	REQUIRE(std::memcmp(m.info_hash, hash, 20) == 0);
}

// The disk cache: a verified piece saved here is what a seek far ahead or a
// rewatch reads, so the round trip and the cap rule must hold without any
// network at all.
void check_disk_cache() {
	const uint64_t piece = 40 * 1024;
	torrent::cache::set("torrent-cache-test/", 2 * piece);
	REQUIRE(torrent::cache::enabled());

	// Fresh hashes per run: nothing left by an earlier run can answer for them.
	uint8_t a[20], b[20];
	torrent::sha1((const uint8_t *)"cache-test-a", 12, a);
	torrent::sha1((const uint8_t *)"cache-test-b", 12, b);

	std::vector<uint8_t> first(piece), second(piece);
	for (size_t i = 0; i < piece; i++) {
		first[i] = (uint8_t)(i * 7 + 1);
		second[i] = (uint8_t)(i * 13 + 5);
	}

	REQUIRE(!torrent::cache::has(a, 3));
	REQUIRE(torrent::cache::cached(a).empty());
	REQUIRE(torrent::cache::store(a, 3, first));
	REQUIRE(torrent::cache::has(a, 3));
	REQUIRE(torrent::cache::cached(a).size() == 1 && torrent::cache::cached(a)[0] == 3);

	std::vector<uint8_t> read_back;
	REQUIRE(torrent::cache::load(a, 3, read_back));
	REQUIRE(read_back.size() == first.size());
	REQUIRE(std::memcmp(read_back.data(), first.data(), first.size()) == 0);

	// The cap is two pieces: a third piece for another torrent fits only by
	// dropping the older torrent's folder.
	REQUIRE(torrent::cache::store(a, 4, second));
	REQUIRE(torrent::cache::total_bytes() == 2 * piece);
	REQUIRE(torrent::cache::store(b, 0, first));
	REQUIRE(torrent::cache::total_bytes() <= 2 * piece);
	REQUIRE(torrent::cache::has(b, 0));
	REQUIRE(!torrent::cache::has(a, 3));
	REQUIRE(!torrent::cache::has(a, 4));

	// The torrent playing now is never evicted.
	REQUIRE(torrent::cache::enforce(b) == 0);
	REQUIRE(torrent::cache::has(b, 0));

	// A cap with no room left keeps playback on the network instead of failing.
	torrent::cache::set("torrent-cache-test/", piece);
	REQUIRE(torrent::cache::store(b, 0, first)); // already there, no growth
	torrent::cache::set("torrent-cache-test/", 0);
	REQUIRE(!torrent::cache::enabled());
	REQUIRE(!torrent::cache::store(b, 1, first));
}

void check_resolve() {
	uint32_t ip = 0;
	REQUIRE(torrent::net::resolve("127.0.0.1", ip));
	torrent::net::Endpoint direct;
	direct.ip = ip;
	direct.port = 6881;
	REQUIRE(direct.str() == "127.0.0.1:6881");
	REQUIRE(direct.routable());
	// The name resolver, not the dotted-quad parser.
	REQUIRE(torrent::net::resolve("localhost", ip));
	REQUIRE(((const uint8_t *)&ip)[0] == 127);
}

void check_loopback() {
	WSADATA wsa;
	REQUIRE(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);

	SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	REQUIRE(listener != INVALID_SOCKET);
	sockaddr_in addr;
	std::memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = 0;
	REQUIRE(bind(listener, (const sockaddr *)&addr, sizeof(addr)) == 0);
	REQUIRE(listen(listener, 1) == 0);
	int addr_len = sizeof(addr);
	REQUIRE(getsockname(listener, (sockaddr *)&addr, &addr_len) == 0);
	const uint16_t port = ntohs(addr.sin_port);
	REQUIRE(port != 0);

	// The client uses the engine's non-blocking socket and connect calls.
	const int fd = torrent::net::tcp_socket();
	REQUIRE(fd >= 0);
	torrent::net::Endpoint target;
	target.ip = htonl(INADDR_LOOPBACK);
	target.port = port;
	REQUIRE(torrent::net::connect_start(fd, target));

	torrent::net::PollFd writable = torrent::net::poll_fd(fd, POLLOUT); // the same int the engine keeps
	REQUIRE(torrent::net::poll_sockets(&writable, 1, 5000) == 1);
	REQUIRE(torrent::net::connect_ok(fd));

	SOCKET peer = accept(listener, nullptr, nullptr);
	REQUIRE(peer != INVALID_SOCKET);

	// Client to server.
	REQUIRE(torrent::net::send_some(fd, "ping", 4) == 4);
	char buf[8];
	REQUIRE(recv(peer, buf, sizeof(buf), 0) == 4);
	REQUIRE(std::memcmp(buf, "ping", 4) == 0);

	// An empty non-blocking read must say "would block", not "error".
	REQUIRE(torrent::net::recv_some(fd, buf, sizeof(buf)) == -1);
	REQUIRE(torrent::net::would_block());

	// Server to client, after a poll.
	REQUIRE(send(peer, "pong", 4, 0) == 4);
	torrent::net::PollFd readable = torrent::net::poll_fd(fd, POLLIN);
	REQUIRE(torrent::net::poll_sockets(&readable, 1, 5000) == 1);
	REQUIRE(torrent::net::recv_some(fd, buf, sizeof(buf)) == 4);
	REQUIRE(std::memcmp(buf, "pong", 4) == 0);

	// A graceful close reads as 0 bytes. WSAPoll does not always report a
	// closed peer, so retry the read until the FIN arrives.
	closesocket(peer);
	long closed = -1;
	for (int i = 0; i < 100 && closed != 0; i++) {
		closed = torrent::net::recv_some(fd, buf, sizeof(buf));
		if (closed < 0 && !torrent::net::would_block()) break;
		if (closed < 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}
	REQUIRE(closed == 0);

	torrent::net::close_socket(fd);
	closesocket(listener);
}

} // namespace

int main() {
	check_magnet();
	check_info_hash();
	check_disk_cache();
	check_resolve();
	check_loopback();
	std::printf("torrent_win_local: ok\n");
	return 0;
}
