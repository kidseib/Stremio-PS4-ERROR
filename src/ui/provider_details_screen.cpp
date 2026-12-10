#include "../providers/provider_client.h"
#include "provider_details_screen.h"

#include "../net/artwork.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../core/collections.h"
#include "card.h"
#include "components.h"
#include "prism.h"
#include "provider_screen.h"
#include "tab_bar.h"

#include <algorithm>
#include <cstdio>
#include <functional>

namespace {

using theme::S;
const float W = 1920, H = 1080;

float margin_x(bool standalone) { return standalone ? S(96) : tabs::content_left(); }
float view_w(bool standalone) { return standalone ? W - S(96) - S(52) : tabs::content_right() - tabs::content_left(); }

std::string item_type_label(const std::string &type) {
	std::string label = type;
	if (!label.empty()) label[0] = (char)toupper((unsigned char)label[0]);
	return label;
}

std::string runtime_label(const jellyfin::Item &item) {
	if (item.runtime_ticks <= 0) return std::string();
	const int minutes = (int)(item.runtime_ticks / 600000000LL);
	if (minutes < 60) return std::to_string(minutes) + " min";
	return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

std::string time_label(int64_t ticks) {
	int seconds = (int)(ticks / 10000000LL);
	if (seconds < 0) seconds = 0;
	char buf[32];
	if (seconds >= 3600)
		snprintf(buf, sizeof(buf), "%d:%02d:%02d", seconds / 3600, (seconds / 60) % 60, seconds % 60);
	else
		snprintf(buf, sizeof(buf), "%d:%02d", seconds / 60, seconds % 60);
	return buf;
}

// Wide artwork comes from the server behind the token header; the URL is only
// the cache key, so no credential enters it.
std::string backdrop_url(const providers::Connection &c, const jellyfin::Item &item) {
	if (!item.backdrop_tag.empty())
		return provider_client::artwork_url(c, item.id, item.backdrop_tag, 1920, true, c.id);
	// A server can offer a poster without a backdrop. Asking for
	// /Images/Backdrop/0 with the poster's tag would 404 on a real Jellyfin,
	// so use the poster route and let image_cover crop it.
	if (!item.image_tag.empty())
		return provider_client::artwork_url(c, item.id, item.image_tag, 1920, false, c.id);
	return std::string();
}

} // namespace

ProviderDetailsScreen::ProviderDetailsScreen(Fonts &fonts, Navigator &nav, providers::Connection connection,
		jellyfin::Item item, bool standalone)
	: fonts_(fonts), nav_(nav), connection_(std::move(connection)), item_(std::move(item)), standalone_(standalone),
	  alive_(std::make_shared<int>(0)), bar_(connection_.id) {
	rebuild_art(); // the grid's item may already carry a picture
	load();
}

void ProviderDetailsScreen::rebuild_art() {
	std::vector<std::string> posters;
	if (!item_.image_tag.empty()) {
		// Largest first: the server returns its original when it is smaller.
		posters.push_back(provider_client::artwork_url(connection_, item_.id, item_.image_tag, 1280, false, connection_.id));
		posters.push_back(provider_client::artwork_url(connection_, item_.id, item_.image_tag, 960, false, connection_.id));
	}
	std::vector<std::string> wide;
	const std::string wide_url = backdrop_url(connection_, item_);
	if (!wide_url.empty()) wide.push_back(wide_url);
	art_urls_ = artwork::chain(item_.imdb_id.empty() ? item_.id : item_.imdb_id, item_.type, item_.name, posters, wide);
}

ProviderDetailsScreen::~ProviderDetailsScreen() = default;

#if !defined(STREMIO_PS4)
void ProviderDetailsScreen::mouse_hover(int target) {
	if (!standalone_ && target >= tabs::TabBar::MOUSE_BASE) {
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		bar_.update(0.016, true); // show the rail ring under the pointer
	}
}

bool ProviderDetailsScreen::mouse_click(int target) {
	if (!standalone_ && target >= tabs::TabBar::MOUSE_BASE) {
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		bar_.handle_focused(platform::BUTTON_ACCEPT, fonts_, nav_);
		return false;
	}
	if (target == 1) {
		activate(); // exactly what Select does
		return false;
	}
	if (target == 2) {
		open_all_sources(); // this pill is a direct action, not Select
		return false;
	}
	return false;
}
#endif

void ProviderDetailsScreen::load() {
	if (loading_) return;
	loading_ = true;
	status_ = "Loading details\xE2\x80\xA6";
	status_is_error_ = false;
	std::weak_ptr<int> alive = alive_;
	ProviderDetailsScreen *self = this;
	provider_client::fetch_item(connection_, item_.id,
			[alive, self](bool ok, jellyfin::Item &fresh, const std::string &error) {
				if (alive.expired()) return;
				self->loading_ = false;
				if (!ok) {
					// The grid already gave us the title, year and artwork; a
					// missing synopsis must not hide them behind an error page.
					self->status_ = "Details unavailable: " + error;
					self->status_is_error_ = true;
					return;
				}
				self->item_ = fresh;
				self->rebuild_art();
				self->status_.clear();
				self->status_is_error_ = false;
			});
}

void ProviderDetailsScreen::activate() {
	if (pending_ >= 0) return;
	if (item_.is_series()) {
		open_provider_episodes(fonts_, nav_, connection_, item_, standalone_);
		return;
	}
	pending_ = 0;
	refresh_in_ = 0.8f;
	status_ = "Preparing\xE2\x80\xA6";
	status_is_error_ = false;
	std::weak_ptr<int> alive = alive_;
	ProviderDetailsScreen *self = this;
	play_provider_item(fonts_, nav_, connection_, item_, alive, [self] {
		self->pending_ = -1;
		self->status_.clear();
	}, [self](const std::string &error) {
		self->pending_ = -1;
		self->status_ = error;
		self->status_is_error_ = true;
	});
}

std::string ProviderDetailsScreen::stremio_id() const {
	return item_.imdb_id.empty() ? item_.series_imdb_id : item_.imdb_id;
}

void ProviderDetailsScreen::open_all_sources() {
	const std::string id = stremio_id();
	if (id.empty()) {
		status_ = "This server reports no IMDb id, so other sources cannot be matched safely.";
		status_is_error_ = true;
		return;
	}
	// A provider-originated title asks the add-on providers the same question the
	// other direction asks: the shared details page resolves both sides.
	Card card;
	card.meta_id = id;
	card.type = item_.is_series() || item_.is_episode() ? "series" : "movie";
	card.title = item_.is_episode() && !item_.series_name.empty() ? item_.series_name : item_.name;
	if (item_.year > 0) card.subtitle = std::to_string(item_.year);
	open_details(card, fonts_, nav_);
}

void ProviderDetailsScreen::toggle_collection(bool favorite) {
	collections::Entry entry;
	entry.rating = item_.official_rating;
	entry.provider_id = connection_.id;
	entry.item_id = item_.id;
	entry.type = item_.is_series() ? "series" : item_.is_episode() ? "episode" : "movie";
	entry.title = item_.name;
	entry.year = item_.year;
	if (!item_.image_tag.empty())
		entry.poster = provider_client::artwork_url(connection_, item_.id, item_.image_tag, 600, false, connection_.id);
	entry.poster_headers = provider_client::auth_headers(connection_);
	bool &flag = favorite ? saved_favorite_ : saved_watch_later_;
	const collections::Kind kind = favorite ? collections::Kind::Favorites : collections::Kind::WatchLater;
	if (collections::contains(kind, entry)) {
		collections::remove(kind, entry);
		flag = false;
		status_ = favorite ? "Removed from Favorites" : "Removed from Watch later";
	} else if (collections::add(kind, entry)) {
		flag = true;
		status_ = favorite ? "Saved to Favorites" : "Saved to Watch later";
	}
	status_is_error_ = false;
}

void ProviderDetailsScreen::on_show() {
	// Coming back from the player: the resume point moved on the server.
	if (!loading_) refresh_in_ = 0.01f;
}

void ProviderDetailsScreen::update(double dt, uint32_t pressed) {
	if (refresh_in_ > 0) {
		refresh_in_ -= (float)dt;
		if (refresh_in_ <= 0 && !loading_) load();
	}
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_SQUARE) {
		load();
		return;
	}
	if (pressed & platform::BUTTON_ACCEPT) activate();
	if (pressed & platform::BUTTON_TRIANGLE) open_all_sources();
	if (pressed & platform::BUTTON_L1) toggle_collection(false);
	if (pressed & platform::BUTTON_R1) toggle_collection(true);
}

void ProviderDetailsScreen::draw(Renderer &r) {
	// Full-bleed artwork under the rail, then the same cool wash and scrims the
	// rest of the app uses so text stays readable on any poster.
	r.rect(0, 0, W, H, theme::BASE_100);
	const Texture &art = images::first(art_urls_, provider_client::auth_headers(connection_), item_.name);
	if (art.valid()) {
		r.image_cover(art, 0, 0, W, H, 0.92f);
		r.rect(0, 0, W, H, mix(theme::BASE_100, theme::SECONDARY, 0.55f).with_alpha(0.10f));
		r.horizontal_fade(0, 0, W * 0.82f, H, theme::BASE_100, 0.88f, 0.10f);
		r.vertical_fade(0, H * 0.42f, W, H * 0.58f, theme::BASE_100, 0.0f, 0.94f);
	} else {
		// Nothing on the server and nothing found by id: a poster-shaped
		// generated tile beside the text, over the themed wash.
		prism::empty_backdrop(r);
		const float tile_w = S(360), tile_h = tile_w * 1.5f;
		draw_title_tile(r, fonts_, item_.name, W - tile_w - S(120), S(140), tile_w, tile_h);
	}

	const float x = margin_x(standalone_);
	const float w = view_w(standalone_);
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(item_.name, w), x, S(112), theme::BASE_CONTENT);

	std::string meta;
	if (item_.is_episode() && !item_.series_name.empty()) meta = item_.series_name + "  \xC2\xB7  ";
	meta += item_type_label(item_.type);
	if (item_.year > 0) meta += "  \xC2\xB7  " + std::to_string(item_.year);
	const std::string runtime = runtime_label(item_);
	if (!runtime.empty()) meta += "  \xC2\xB7  " + runtime;
	if (item_.is_episode()) {
		const std::string episode = item_.episode_label();
		if (!episode.empty()) meta += "  \xC2\xB7  " + episode;
	}
	r.text(fonts_.body, meta, x, S(166), theme::BASE_CONTENT_MUTED);

	const std::string overview = item_.overview.empty() ? "No synopsis on this server." : item_.overview;
	const float text_w = std::min(S(820), w - S(80));
	const std::vector<std::string> lines = fonts_.body.wrap(overview, text_w, 6);
	float y = S(222);
	for (const std::string &line : lines) {
		r.text(fonts_.body, line, x, y, theme::BASE_CONTENT.with_alpha(0.86f));
		y += S(34);
	}
	if (lines.empty()) y += S(4);

	const bool resumable = item_.position_ticks > 0 && !item_.played;
	if (resumable) {
		y += S(8);
		r.text(fonts_.small, "Resume at " + time_label(item_.position_ticks), x, y, theme::PRIMARY);
		ui::progress(r, x, y + S(14), S(430), S(5), (float)item_.progress());
		y += S(48);
	}

	// The primary action, as one clear pill. A show's action is the episode
	// list; a movie's is playback (or resume).
	y = std::max(y + S(34), S(430));
	const std::string action = item_.is_series() ? "Episodes" : (resumable ? "Resume" : "Play");
	const float pill_w = S(236), pill_h = S(58);
	ui::begin_focus(r, x, y, pill_w, pill_h, theme::radius_field(), 1.0f, pending_ >= 0 ? 0.5f : 1.0f);
	r.rounded_rect(x, y, pill_w, pill_h, theme::radius_field(),
			pending_ >= 0 ? theme::PRIMARY.with_alpha(0.38f) : theme::PRIMARY);
	r.text(fonts_.body, action, x + (pill_w - fonts_.body.measure(action)) / 2, y + pill_h / 2 + S(8),
			theme::BASE_100);
	ui::end_focus(r, x, y, pill_w, pill_h, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
	ui::mouse_target(1, x, y, pill_w, pill_h);
#endif

	// Bidirectional resolution: a server title opens the same details/resolver
	// page as every other entry point, not a server-only copy of it.
	const bool has_all_sources = !stremio_id().empty();
	float status_y = y + pill_h + S(34);
	if (has_all_sources) {
		const float sx = x + pill_w + S(20);
		const std::string label = "All sources";
		const float sw = fonts_.body.measure(label) + S(64);
		ui::begin_focus(r, sx, y, sw, pill_h, theme::radius_field(), 1.0f, 1.0f);
		r.rounded_rect(sx, y, sw, pill_h, theme::radius_field(), theme::BASE_300);
		r.text(fonts_.body, label, sx + S(32), y + pill_h / 2 + S(8), theme::BASE_CONTENT);
		ui::end_focus(r, sx, y, sw, pill_h, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
		ui::mouse_target(2, sx, y, sw, pill_h);
#endif
	}

	if (!status_.empty()) {
		r.text(fonts_.small, fonts_.small.ellipsize(status_, w), x, status_y,
				status_is_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
	}

	std::vector<ui::Hint> hints = { { ui::Prompt::Accept,
			item_.is_series() ? "Episodes" : (resumable ? "Resume" : "Play") } };
	if (has_all_sources) hints.push_back({ ui::Prompt::Triangle, "All sources" });
	hints.push_back({ ui::Prompt::L1, "Watch later" });
	hints.push_back({ ui::Prompt::R1, "Favorite" });
	hints.push_back({ ui::Prompt::Triangle, "Refresh" });
	hints.push_back({ ui::Prompt::Back, "Back" });
	ui::hints(r, fonts_.small, hints, x, H - S(46));

	if (!standalone_) bar_.draw(r, fonts_);
#if !defined(STREMIO_PS4)
	else ui::mouse_back_edge(x);
#endif
}
