#include "provider_client.h"

#include "plex.h"

namespace provider_client {
namespace {

// A connection this header cannot serve. The screens only list saved servers,
// so this is a safety net, not a normal path.
bool usable(const Connection &connection) {
	return providers::is_server(connection.kind) && providers::implemented(connection.kind);
}

} // namespace

bool is_plex(const Connection &connection) { return connection.kind == providers::Kind::PLEX; }

std::vector<std::string> auth_headers(const Connection &connection) {
	// jellyfin.cpp builds the right header for every server kind it serves,
	// Plex included, so one call covers both.
	return jellyfin::auth_headers(connection);
}

std::string artwork_url(const Connection &connection, const std::string &item_id, const std::string &tag,
		int max_width, bool backdrop, const std::string &scope) {
	if (is_plex(connection)) return plex::artwork_url(connection.base_url, tag, scope);
	return jellyfin::artwork_url(connection.base_url, item_id, tag, max_width, backdrop, scope);
}

void fetch_views(const Connection &connection, jellyfin::ViewsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Library> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_views(connection, std::move(done));
	jellyfin::fetch_views(connection, std::move(done));
}

void fetch_items(const Connection &connection, const std::string &library_id, int start, int limit,
		jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_items(connection, library_id, start, limit, std::move(done));
	jellyfin::fetch_items(connection, library_id, start, limit, std::move(done));
}

void fetch_items_typed(const Connection &connection, const std::string &library_id, const std::string &item_type,
		int start, int limit, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) {
		return plex::fetch_items_typed(connection, library_id, item_type, start, limit, std::move(done));
	}
	jellyfin::fetch_items_typed(connection, library_id, item_type, start, limit, std::move(done));
}

void fetch_latest(const Connection &connection, const std::string &library_id, int limit, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_latest(connection, library_id, limit, std::move(done));
	jellyfin::fetch_latest(connection, library_id, limit, std::move(done));
}

void fetch_latest_page(const Connection &connection, const std::string &library_id, int start, int limit,
		jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) {
		return plex::fetch_latest_page(connection, library_id, start, limit, std::move(done));
	}
	jellyfin::fetch_latest_page(connection, library_id, start, limit, std::move(done));
}

void fetch_resume(const Connection &connection, int limit, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_resume(connection, limit, std::move(done));
	jellyfin::fetch_resume(connection, limit, std::move(done));
}

void fetch_episodes(const Connection &connection, const std::string &series_id, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_episodes(connection, series_id, std::move(done));
	jellyfin::fetch_episodes(connection, series_id, std::move(done));
}

void fetch_item(const Connection &connection, const std::string &item_id, jellyfin::ItemDone done) {
	if (!usable(connection)) {
		jellyfin::Item none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_item(connection, item_id, std::move(done));
	jellyfin::fetch_item(connection, item_id, std::move(done));
}

void fetch_playback(const Connection &connection, const std::string &item_id, jellyfin::PlaybackDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::MediaSource> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::fetch_playback(connection, item_id, std::move(done));
	jellyfin::fetch_playback(connection, item_id, std::move(done));
}

void search(const Connection &connection, const std::string &term, int limit, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::search(connection, term, limit, std::move(done));
	jellyfin::search(connection, term, limit, std::move(done));
}

void search_page(const Connection &connection, const std::string &term, int start, int limit,
		jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::search_page(connection, term, start, limit, std::move(done));
	jellyfin::search_page(connection, term, start, limit, std::move(done));
}

void find_by_imdb(const Connection &connection, const std::string &imdb_id, jellyfin::ItemsDone done) {
	if (!usable(connection)) {
		std::vector<jellyfin::Item> none;
		done(false, none, "Not a media server");
		return;
	}
	if (is_plex(connection)) return plex::find_by_imdb(connection, imdb_id, std::move(done));
	jellyfin::find_by_imdb(connection, imdb_id, std::move(done));
}

void test_connection(const Connection &connection, std::function<void(bool ok, const std::string &detail)> done) {
	if (!usable(connection)) return done(false, "Not a media server");
	if (is_plex(connection)) return plex::test_connection(connection, std::move(done));
	jellyfin::test_connection(connection, std::move(done));
}

void report_progress(const Connection &connection, const std::string &item_id, const std::string &media_source_id,
		int64_t position_ms, bool paused, const char *event, const std::string &play_method) {
	if (!usable(connection)) return;
	if (is_plex(connection)) {
		return plex::report_progress(connection, item_id, position_ms, paused, event);
	}
	jellyfin::report_progress(connection, item_id, media_source_id, position_ms, paused, event, play_method);
}

} // namespace provider_client
