#include "fakes.h"

#include "../src/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>

namespace fake {

std::map<std::string, std::string> files;
double now = 1000;
int64_t unix_time = 1760000000; // 2025-10-09
std::function<http::Response(const http::Request &)> handler;
RangeHandler range_handler;
std::vector<http::Request> requests;

namespace {
struct Pending {
	http::Request request;
	http::Callback on_done, on_worker;
};
std::deque<Pending> g_pending;
} // namespace

void reset() {
	files.clear();
	now = 1000;
	unix_time = 1760000000;
	handler = nullptr;
	range_handler = nullptr;
	requests.clear();
	g_pending.clear();
}

void settle() {
	for (int round = 0; round < 100 && !g_pending.empty(); round++) http::poll();
}

http::Response json(const std::string &body, int status) {
	http::Response r;
	r.status = status;
	r.body = body;
	return r;
}

http::Response api_result(const std::string &result_json) {
	return json("{\"result\":" + result_json + "}");
}

} // namespace fake

// --- platform ------------------------------------------------------------------------

namespace platform {

double now() {
	return fake::now;
}

PadKind pad_kind() {
	return PAD_NONE;
}

bool open_url(const std::string &) {
	return false;
}

bool copy_text(const std::string &) {
	return false;
}

int64_t unix_time() {
	return fake::unix_time;
}

void log(const char *fmt, ...) {
	if (!getenv("TEST_VERBOSE")) return;
	va_list args;
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
}

std::string data_dir() {
	return "/fake/";
}

std::string legacy_data_dir() {
	return "/fake_legacy/";
}

bool list_dir(const std::string &path, std::vector<std::string> &names) {
	names.clear();
	const std::string prefix = path.empty() || path.back() == '/' ? path : path + "/";
	for (const auto &file : fake::files) {
		if (file.first.rfind(prefix, 0) != 0) continue;
		const std::string name = file.first.substr(prefix.size());
		if (name.empty() || name.find('/') != std::string::npos) continue;
		names.push_back(name);
	}
	// In-memory files imply their folder; the two app folders always exist.
	return !names.empty() || path == "/fake/" || path == "/fake_legacy/";
}

bool read_file(const std::string &path, std::string &out) {
	auto it = fake::files.find(path);
	if (it == fake::files.end()) return false;
	out = it->second;
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	fake::files[path] = data;
	return true;
}

bool remove_file(const std::string &path) {
	return fake::files.erase(path) > 0;
}

bool replace_file(const std::string &source, const std::string &destination) {
	auto file = fake::files.find(source);
	if (file == fake::files.end()) return false;
	fake::files[destination] = std::move(file->second);
	fake::files.erase(file);
	return true;
}

} // namespace platform

// --- http ----------------------------------------------------------------------------

namespace http {

namespace {
class FakeRangeConnection : public RangeConnection {
public:
	explicit FakeRangeConnection(const std::string &url) : url_(url) {}
	std::string url() const override { return url_; }

	int fetch(uint64_t start, uint64_t end, std::vector<uint8_t> &data, uint64_t *total,
			const std::atomic<bool> &cancel, std::string &) override {
		data.clear();
		return !cancel && fake::range_handler ? fake::range_handler(start, end, data, total) : -1;
	}

private:
	std::string url_;
};
} // namespace

std::unique_ptr<RangeConnection> open_range(const std::string &url, const std::vector<std::string> &) {
	return std::make_unique<FakeRangeConnection>(url);
}

void send(const Request &request, Callback on_done, Callback on_worker) {
	fake::requests.push_back(request);
	fake::g_pending.push_back({ request, std::move(on_done), std::move(on_worker) });
}

void get(const std::string &url, Callback on_done, Callback on_worker) {
	Request r;
	r.url = url;
	send(r, std::move(on_done), std::move(on_worker));
}

void poll() {
	std::deque<fake::Pending> batch;
	batch.swap(fake::g_pending);
	for (fake::Pending &p : batch) {
		Response res;
		if (fake::handler) {
			res = fake::handler(p.request);
		} else {
			res.error = "no handler";
		}
		if (res.status == 0 && res.error.empty()) res.error = "not found: " + p.request.url;
		if (p.on_worker) p.on_worker(res);
		if (p.on_done) p.on_done(res);
	}
}

} // namespace http
