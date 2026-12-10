#include "byte_source.h"

#include "range_reader.h"

#if !defined(PRISM_NO_TORRENT)
#include "../torrent/magnet.h"
#include "../torrent/torrent_stream.h"
#endif

namespace {

// Keeps the reader alive until its download threads finish. Dropping this
// source only aborts and releases it; the last worker frees it later.
class HttpRangeSource : public ByteSource {
public:
	explicit HttpRangeSource(std::shared_ptr<RangeReader> reader) : reader_(std::move(reader)) {}
	~HttpRangeSource() override { reader_->abort(); }
	bool open() override { return reader_->open(); }
	int read(uint64_t pos, uint8_t *buf, int len) override { return reader_->read(pos, buf, len); }
	uint64_t size() const override { return reader_->size(); }
	void abort() override { reader_->abort(); }
	std::string error() override { return reader_->error(); }
	std::string status() override { return reader_->status(); }

private:
	std::shared_ptr<RangeReader> reader_;
};

} // namespace

bool ByteSource::supports(const std::string &url) {
	const bool http_url = url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
#if !defined(PRISM_NO_TORRENT)
	return http_url || torrent::is_magnet(url);
#else
	return http_url;
#endif
}

std::unique_ptr<ByteSource> ByteSource::create(const std::string &url, const std::vector<std::string> &headers) {
#if !defined(PRISM_NO_TORRENT)
	if (torrent::is_magnet(url)) return std::unique_ptr<ByteSource>(new TorrentStream(url));
#endif
	return std::unique_ptr<ByteSource>(new HttpRangeSource(std::make_shared<RangeReader>(url, headers)));
}
