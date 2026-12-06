// Live test of the YouTube InnerTube client over the real HTTP backend.
// Run when the network is available:
//
//   build/youtube_live
//
// It uses the same resolve() path as a YouTube card: visitor id, client
// fallback, and a playable HLS or muxed H.264/AAC route.
#include "../src/net/http.h"
#include "../src/providers/youtube.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
int failures = 0;

void check(bool ok, const char *what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok) failures++;
}

template <class Predicate>
bool wait_for(Predicate done, int seconds = 20) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (std::chrono::steady_clock::now() < deadline) {
                http::poll();
                if (done()) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
}
} // namespace

int main() {
        http::init(2);
        bool done = false, ok = false;
        youtube::Stream stream;
        std::string error;
        youtube::resolve("n9xhJrPXop4", 720, [&](bool success, youtube::Stream &out, const std::string &why) {
                done = true;
                ok = success;
                stream = out;
                error = why;
        });
        check(wait_for([&] { return done; }), "player answers");
        check(ok, "player returns a playable route");
        if (!ok) std::printf("     error: %s\n", error.c_str());
        if (ok) {
                check(stream.playable() || stream.needs_two_inputs(), "route is HLS, muxed or paired");
                if (!stream.hls.empty()) std::printf("     route: HLS %dp\n", stream.height);
                else if (!stream.url.empty()) std::printf("     route: muxed %dp\n", stream.height);
                else std::printf("     route: separate video + audio %dp\n", stream.height);
        }
        std::fflush(stdout);
        std::_Exit(failures == 0 ? 0 : 1);
}
