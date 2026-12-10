#include "range_reader.h"

#include "../core/diagnostics.h"
#include "../core/system_profile.h"

#include "../platform/platform.h"
#include "urls.h"

#include <algorithm>
#include <cstring>

namespace {
const uint64_t BLOCK = 1024 * 1024;
const uint64_t BEHIND = 2;  // blocks kept behind it (small backward seeks)
const int RETRIES = 3;
// A short outage (Wi-Fi hiccup, CDN reconnect, an add-on restarting) should
// not kill playback while the 24-block read-ahead still has picture to show.
// Keep retrying a failed block for this long before surfacing an error; the
// player watchdog remains the bound on a picture that never resumes.
const double NETWORK_GRACE = 15.0;
} // namespace

bool retryable_connection_error(const std::string &error) {
	return error.find("invalid Content-Range") == std::string::npos &&
			error.find("changed the video length") == std::string::npos &&
			error.find("short byte range") == std::string::npos;
}

RangeReader::RangeReader(const std::string &url, const std::vector<std::string> &headers)
	: url_(url), headers_(headers) {
	const system_profile::Values &v = system_profile::values();
	worker_count_ = std::clamp(v.range_workers, 1, MAX_WORKERS);
	ahead_blocks_ = (uint64_t)std::clamp(v.range_ahead_mb, 4, 128);
	for (int i = 0; i < worker_count_; i++) workers_[i].index = i;
}

RangeReader::~RangeReader() {
	abort();
	while (running_ > 0) threads::sleep_ms(2);
}

bool RangeReader::open() {
	started_ = platform::now();
	// Worker 0 connects first (resolving redirects); the others start once
	// the final URL is known, so they don't each go through the redirect.
	// A stack-owned reader (tests, or an embedder) has no shared owner: keep
	// the old wait-in-destructor behaviour with a non-owning reference.
	std::shared_ptr<RangeReader> self;
	try {
		self = shared_from_this();
	} catch (const std::bad_weak_ptr &) {
		self = std::shared_ptr<RangeReader>(this, [](RangeReader *) {});
	}
	running_ = 1;
	if (!threads::start(thread_entry, new ThreadArg{ self, &workers_[0] }, 1024 * 1024, "stremio_range0")) {
		running_ = 0;
		fail("Couldn't start the download thread");
		return false;
	}
	{
		threads::Lock lock(mutex_);
		while (!opened_ && error_.empty() && !abort_) arrived_.wait(mutex_);
		if (!opened_) return false;
	}
	for (int i = 1; i < worker_count_; i++) {
		running_++;
		ThreadArg *arg = new ThreadArg{ self, &workers_[i] };
		if (!threads::start(thread_entry, arg, 1024 * 1024, "stremio_range")) {
			delete arg;
			running_--;
		}
	}
	return true;
}

void RangeReader::abort() {
	abort_ = true;
	for (Worker &w : workers_) w.cancel = true;
	threads::Lock lock(mutex_);
	wake_.notify_all();
	arrived_.notify_all();
}

std::string RangeReader::error() {
	threads::Lock lock(mutex_);
	return error_;
}

ByteSource::Metrics RangeReader::metrics() {
	threads::Lock lock(mutex_);
	Metrics m;
	m.bytes_downloaded = bytes_;
	m.requests = (uint64_t)requests_;
	m.retries = retries_;
	m.http_errors = http_errors_;
	m.timeouts = timeouts_;
	m.interruptions = interruptions_;
	const double now = platform::now();
	const double dt = now - last_metrics_time_;
	if (last_metrics_time_ > 0 && dt > 0.05) {
		const double delta = (double)(bytes_ - (uint64_t)last_metrics_bytes_) / dt;
		current_bps_ = current_bps_ > 0 ? current_bps_ * 0.5 + delta * 0.5 : delta;
		if (current_bps_ > peak_bps_) peak_bps_ = current_bps_;
		last_metrics_time_ = now;
		last_metrics_bytes_ = (double)bytes_;
	} else if (last_metrics_time_ == 0) {
		last_metrics_time_ = now;
		last_metrics_bytes_ = (double)bytes_;
	}
	m.throughput_bps = current_bps_;
	m.average_bps = bytes_ / std::max(0.001, now - started_);
	m.peak_bps = peak_bps_;
	for (const auto &entry : blocks_) m.buffered_bytes += entry.second->size();
	for (const Worker &w : workers_) {
		if (w.fetching != UINT64_MAX) m.active_workers++;
	}
	return m;
}

void RangeReader::fail(const std::string &message) {
	threads::Lock lock(mutex_);
	if (error_.empty()) error_ = message;
	platform::log("range: %s", message.c_str());
	for (Worker &worker : workers_) worker.cancel = true;
	arrived_.notify_all();
	wake_.notify_all();
}

bool RangeReader::in_window(uint64_t block) const {
	return block + BEHIND >= want_ && block < want_ + ahead_blocks_;
}

bool RangeReader::taken(uint64_t block) const {
	for (const Worker &w : workers_) {
		if (w.fetching == block) return true;
	}
	return false;
}

int RangeReader::read(uint64_t pos, uint8_t *buf, int len) {
	if (pos >= size_ || len <= 0) return 0;
	const uint64_t block = pos / BLOCK;
	std::shared_ptr<std::vector<uint8_t>> data;
	{
		threads::Lock lock(mutex_);
		if (want_ != block) {
			want_ = block;
			// Downloads that are no longer useful are dropped (a seek).
			for (Worker &w : workers_) {
				if (w.fetching != UINT64_MAX && !in_window(w.fetching)) w.cancel = true;
			}
			wake_.notify_all();
		}
		double waited_from = 0;
		for (;;) {
			auto it = blocks_.find(block);
			if (it != blocks_.end()) {
				data = it->second;
				break;
			}
			if (abort_ || !error_.empty()) return -1;
			if (waited_from == 0) waited_from = platform::now();
			arrived_.wait(mutex_);
		}
		// Playback had to wait for the network (a stall, unless it was a seek).
		if (waited_from > 0 && platform::now() - waited_from > 0.2) {
			platform::log("range: waited %.1f s for block %llu", platform::now() - waited_from, (unsigned long long)block);
		}
	}
	const uint64_t offset = pos - block * BLOCK;
	if (offset >= data->size()) return -1;
	const int n = (int)std::min<uint64_t>((uint64_t)len, data->size() - offset);
	memcpy(buf, data->data() + offset, (size_t)n);
	return n;
}

void *RangeReader::thread_entry(void *arg) {
	std::unique_ptr<ThreadArg> keep(static_cast<ThreadArg *>(arg));
	keep->reader->download_loop(*keep->worker);
	keep->reader->running_--;
	return nullptr; // `keep` may destroy the reader here, off the UI thread
}

void RangeReader::download_loop(Worker &w) {
	std::string url;
	{
		threads::Lock lock(mutex_);
		url = url_;
	}
	std::unique_ptr<http::RangeConnection> conn = http::open_range(url, headers_);
	std::string err;
	if (w.index == 0) {
		std::vector<uint8_t> probe;
		uint64_t total = 0;
		const int status = conn->fetch(0, 0, probe, &total, w.cancel, err);
		diagnostics::record(diagnostics::Event::RangeProbe, status, total > 0, static_cast<int>(probe.size()));
		if (status < 0) {
			fail(err.empty() ? "Network error" : err);
			return;
		}
		if (status != 200 && status != 206) {
			if (status == 401 || status == 403) fail("Provider denied this stream (HTTP " + std::to_string(status) + "). Check the add-on account or choose another source.");
			else if (status == 429) fail("Provider rate limit (HTTP 429). Try again later or choose another source.");
			else fail("Stream provider returned HTTP " + std::to_string(status));
			return;
		}
		if (total == 0) {
			fail("The server didn't say how big the video is");
			return;
		}
		size_ = total;
		threads::Lock lock(mutex_);
		headers_ = urls::redirect_headers(url_, conn->url(), headers_); // before the other workers start
		url_ = conn->url(); // the other workers skip the redirects
		platform::log("range: %llu bytes (HTTP %d), %d connections", (unsigned long long)total, status,
				worker_count_);
		opened_ = true;
		arrived_.notify_all();
	}

	const uint64_t blocks_total = (size_ - 1) / BLOCK + 1;
	while (!abort_) {
		uint64_t next = UINT64_MAX;
		{
			threads::Lock lock(mutex_);
			if (abort_ || !error_.empty()) break;
			// Forget blocks outside the window.
			for (auto it = blocks_.begin(); it != blocks_.end();) {
				it = in_window(it->first) ? std::next(it) : blocks_.erase(it);
			}
			for (uint64_t b = want_; b < want_ + ahead_blocks_ && b < blocks_total; b++) {
				if (!blocks_.count(b) && !taken(b)) {
					next = b;
					break;
				}
			}
			if (next == UINT64_MAX) {
				wake_.wait(mutex_);
				continue;
			}
			w.fetching = next;
			w.cancel = false;
		}
		auto data = std::make_shared<std::vector<uint8_t>>();
		const uint64_t start = next * BLOCK;
		const uint64_t end = start + std::min(BLOCK, (uint64_t)size_ - start) - 1;
		int got = -1;
		bool valid = false;
		const double t0 = platform::now();
		double outage_from = 0;
		for (int attempt = 0; !abort_ && !w.cancel; attempt++) {
			uint64_t total = 0;
			err.clear();
			got = conn->fetch(start, end, *data, &total, w.cancel, err);
			if ((!w.cancel && !abort_) && (got == 206 || (got == 200 && start == 0))) {
				if (total != size_) {
					err = "Provider changed the video length during playback";
				} else if (data->size() == end - start + 1) {
					valid = true;
					break;
				} else {
					err = "Provider returned a short byte range";
				}
			}
			if (w.cancel || abort_) break;
			if (got == 401 || got == 403 || got == 429) {
				diagnostics::record(diagnostics::Event::RangeFailure, got);
				{
					threads::Lock lock(mutex_);
					http_errors_++;
				}
				fail("Stream provider rejected byte ranges (HTTP " + std::to_string(got) + "). Choose another source.");
				break;
			}
			if (got == 200 && attempt == RETRIES - 1) { // range ignored every time: can't seek in this file
				fail("This server doesn't support seeking in the video");
				break;
			}
			// A dropped connection (server restart, Wi-Fi hiccup) is usually
			// transient: allow the source time to come back instead of failing
			// the stream while the read-ahead still has frames. A malformed
			// range or changed size is not a connection problem and stays bounded.
			const bool transient = got < 0 && retryable_connection_error(err);
			if (transient) {
				if (outage_from == 0) outage_from = platform::now();
				{
					threads::Lock lock(mutex_);
					interruptions_++;
					retries_++;
					if (err.find("timed out") != std::string::npos || err.find("timeout") != std::string::npos) timeouts_++;
				}
				if (platform::now() - outage_from > NETWORK_GRACE) {
					fail(err.empty() ? "The video download stopped" : err);
					break;
				}
				platform::log("range: block %llu failed (%d %s), waiting for the server",
						(unsigned long long)next, got, err.c_str());
				threads::sleep_ms(500); // a seek or close cancels at the next attempt
				continue;
			}
			if (attempt == RETRIES - 1) {
				fail(err.empty() ? "The video download stopped" : err);
				break;
			}
			// (A CDN may answer the first request with the whole file while it
			// fills its cache, then ranges: retry.)
			if (!w.cancel && !abort_) {
				{
					threads::Lock lock(mutex_);
					retries_++;
					if (got > 0) http_errors_++;
				}
				platform::log("range: block %llu failed (%d %s), retrying", (unsigned long long)next, got, err.c_str());
				threads::sleep_ms(300);
			}
		}
		threads::Lock lock(mutex_);
		w.fetching = UINT64_MAX;
		if (abort_ || !error_.empty()) break;
		if (w.cancel) continue; // the reader moved elsewhere
		if (!valid) {
			diagnostics::record(diagnostics::Event::RangeFailure, got, static_cast<int>(data->size()));
			error_ = err.empty() ? "The video download stopped" : err;
			platform::log("range: %s", error_.c_str());
			for (Worker &worker : workers_) worker.cancel = true;
			arrived_.notify_all();
			wake_.notify_all();
			break;
		}
		requests_++;
		bytes_ += data->size();
		if (requests_ % 32 == 0) {
			platform::log("range: %llu MB in %.0f s (%.1f MB/s average), last block %.2f s",
					(unsigned long long)(bytes_ >> 20), platform::now() - started_,
					bytes_ / 1048576.0 / std::max(0.001, platform::now() - started_), platform::now() - t0);
		}
		blocks_[next] = data;
		arrived_.notify_all();
		wake_.notify_all(); // another worker may be waiting for work
	}
	if (w.index == 0) platform::log("range: done after %d requests, %llu bytes", requests_, (unsigned long long)bytes_);
}
