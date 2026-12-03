#include "provider_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "keyboard_screen.h"
#include "nav_policy.h"
#include "player_screen.h"
#include "provider_details_screen.h"
#include "prism.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {

using theme::S;
const int ITEMS_PER_PAGE = 120;
using namespace poster_grid;

const float W = 1920;
float margin_x(bool standalone) { return standalone ? theme::S(96) : tabs::content_left(); }
float view_w(bool standalone) { return standalone ? 1920 - theme::S(96) - theme::S(52) : tabs::content_right() - tabs::content_left(); }
float title_y() { return S(72); }
float count_y() { return S(104); }
float grid_top() { return S(148); }
float view_h() { return tabs::content_bottom() - grid_top(); }

// Posters come from the server at card size; the token travels in a header.
std::string poster_url(const providers::Connection &c, const jellyfin::Item &item) {
	if (item.image_tag.empty()) return std::string();
	// The connection id in the URL keeps two accounts on one host from sharing
	// a decoded-texture cache entry (the URL is the cache key).
	return jellyfin::artwork_url(c.base_url, item.id, item.image_tag, 480, false, c.id);
}

Card card_for(const providers::Connection &c, const jellyfin::Item &item) {
	Card card;
	card.title = item.name;
	card.subtitle = item.episode_label();
	card.progress = (float)item.progress();
	if (item.is_episode()) {
		card.subtitle = item.episode_label();
	} else if (item.year > 0) {
		card.subtitle = std::to_string(item.year);
	}
	const std::string url = poster_url(c, item);
	if (!url.empty()) {
		card.images.push_back(url);
		card.image_headers = jellyfin::auth_headers(c);
	}
	card.meta_id = item.id;
	card.type = item.type;
	return card;
}

// Negotiates a direct source and opens the existing player with it. Provider
// playback never reports to Stremio: the player is told which connection and
// item it belongs to and reports progress there.
void play_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection, const jellyfin::Item &item,
		std::weak_ptr<int> alive, std::function<void()> opened, std::function<void(const std::string &error)> failed) {
	jellyfin::fetch_playback(connection, item.id,
			[&fonts, &nav, connection, item, alive, opened, failed](bool ok, std::vector<jellyfin::MediaSource> &sources,
					const std::string &error) {
				if (alive.expired()) return; // the screen that asked is gone
				if (!ok) {
					failed(error);
					return;
				}
				const jellyfin::MediaSource *best = nullptr;
				for (const jellyfin::MediaSource &s : sources) {
					if (s.has_direct_url()) {
						best = &s;
						break;
					}
				}
				if (!best) {
					failed("This server offered no directly playable source");
					return;
				}
				PlayerScreen::Args args;
				args.stream.source = StreamItem::URL;
				args.stream.url = best->direct_url;
				args.stream.request_headers = jellyfin::auth_headers(connection);
				args.stream.name = item.name;
				args.title = item.name;
				args.subtitle = item.episode_label();
				args.type = item.is_series() ? "series" : "movie";
				args.provider_id = connection.id;
				args.provider_item_id = item.id;
				args.media_source_id = best->id;
				args.resume_seconds = (double)item.position_ticks / 10000000.0;
				nav.push(std::unique_ptr<Screen>(new PlayerScreen(fonts, nav, args)));
				opened();
			});
}

// The episode list of one show: a pushed screen, so Back pops to the grid.
class EpisodesScreen final : public Screen {
public:
	EpisodesScreen(Fonts &fonts, Navigator &nav, providers::Connection connection, jellyfin::Item series,
			bool standalone)
		: fonts_(fonts), nav_(nav), standalone_(standalone), connection_(std::move(connection)),
		  series_(std::move(series)), bar_(connection_.id) {
		status_ = "Loading episodes\xE2\x80\xA6";
		std::weak_ptr<int> alive = alive_;
		EpisodesScreen *self = this;
		jellyfin::fetch_episodes(connection_, series_.id,
				[alive, self](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
					if (alive.expired()) return;
					self->loading_ = false;
					if (!ok) {
						self->error_ = error;
						return;
					}
					self->episodes_ = items;
					self->status_.clear();
					if (items.empty()) self->status_ = "This show has no episodes on this server.";
				});
	}

	void update(double dt, uint32_t pressed) override {
		// Back and the refresh key work even while the first request is out, so
		// a slow or unreachable server can never trap the user here.
		if (refresh_in_ > 0) {
			refresh_in_ -= (float)dt;
			if (refresh_in_ <= 0 && !loading_) {
				loading_ = true;
				status_ = "Refreshing\xE2\x80\xA6";
				std::weak_ptr<int> alive = alive_;
				EpisodesScreen *self = this;
				jellyfin::fetch_episodes(connection_, series_.id,
						[alive, self](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
							if (alive.expired()) return;
							self->loading_ = false;
							if (ok) self->episodes_ = items;
							self->status_.clear();
						});
			}
		}
		if (pressed & platform::BUTTON_BACK) {
			nav_.pop();
			return;
		}
		toast_.update(0.016);
		if (loading_) return;
		if (episodes_.empty()) return;
		const int n = (int)episodes_.size();
		if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
		if (pressed & platform::BUTTON_DOWN) selected_ = std::min(n - 1, selected_ + 1);
		if (pressed & platform::BUTTON_L1) selected_ = std::max(0, selected_ - 8);
		if (pressed & platform::BUTTON_R1) selected_ = std::min(n - 1, selected_ + 8);
		if (pressed & platform::BUTTON_ACCEPT) {
			const jellyfin::Item episode = episodes_[selected_];
			if (pending_ >= 0) return;
			pending_ = selected_;
			refresh_in_ = 0.8f;
			play_item(fonts_, nav_, connection_, episode, alive_, [this] { pending_ = -1; },
					[this](const std::string &error) {
						pending_ = -1;
						toast_.show(error, true);
					});
		}
		if (pressed & platform::BUTTON_TRIANGLE) {
			// Refresh the resume positions after watching something.
			loading_ = true;
			status_ = "Refreshing\xE2\x80\xA6";
			std::weak_ptr<int> alive = alive_;
			EpisodesScreen *self = this;
			jellyfin::fetch_episodes(connection_, series_.id,
					[alive, self](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
						if (alive.expired()) return;
						self->loading_ = false;
						if (ok) self->episodes_ = items;
						else self->error_ = error;
						self->status_.clear();
					});
		}
	}

	void draw(Renderer &r) override {
		r.vertical_fade(0, 0, W, 1080, theme::BASE_100, 0.0f, 0.42f);
		r.text(fonts_.page_header, fonts_.page_header.ellipsize(series_.name, view_w(standalone_)), margin_x(standalone_), S(82),
				theme::BASE_CONTENT);
		r.text(fonts_.small, completion(), margin_x(standalone_), S(122), theme::BASE_CONTENT_MUTED);
		if (!error_.empty()) r.text(fonts_.body, fonts_.body.ellipsize(error_, view_w(standalone_)), margin_x(standalone_), S(190), theme::ERROR);
		else if (!status_.empty()) r.text(fonts_.body, status_, margin_x(standalone_), S(190), theme::BASE_CONTENT_MUTED);

		const float row_h = S(78), gap = S(10);
		const float top = S(170);
		const int visible = std::max(1, (int)((tabs::content_bottom() - top) / (row_h + gap)));
		const int first = std::clamp(selected_ - visible + 3, 0, std::max(0, (int)episodes_.size() - visible));
		for (int i = first; i < (int)episodes_.size() && i < first + visible; i++) {
			const jellyfin::Item &e = episodes_[i];
			const float y = top + (i - first) * (row_h + gap);
			const bool focused = i == selected_;
			if (focused) ui::begin_focus(r, margin_x(standalone_), y, view_w(standalone_), row_h, theme::radius_field(), 1.0f, 1.0f);
			r.rounded_rect(margin_x(standalone_), y, view_w(standalone_), row_h, theme::radius_field(),
					focused ? mix(theme::BASE_200, theme::PRIMARY, 0.30f) : theme::BASE_200);
			const std::string number = e.episode > 0 ? std::to_string(e.episode) : std::to_string(i + 1);
			r.text(fonts_.card_title, number, margin_x(standalone_) + S(24), y + row_h / 2 + S(9), theme::BASE_CONTENT_MUTED);
			r.text(fonts_.body, fonts_.body.ellipsize(e.name, view_w(standalone_) - S(260)), margin_x(standalone_) + S(90),
					y + row_h / 2 + S(8), theme::BASE_CONTENT);
			if (e.position_ticks > 0 && !e.played) {
				ui::progress(r, margin_x(standalone_) + view_w(standalone_) - S(180), y + row_h - S(14), S(140), S(4), (float)e.progress());
			}
			if (focused) ui::end_focus(r, margin_x(standalone_), y, view_w(standalone_), row_h, theme::radius_field(), 1.0f);
		}
		const std::vector<ui::Hint> hints = { { "\xC3\x97", "Play" }, { "\xE2\x96\xB3", "Refresh" },
			{ "\xE2\x97\x8B", "Back" } };
		ui::hints(r, fonts_.small, hints, margin_x(standalone_), 1080 - S(46));
		toast_.draw(r, fonts_.body, W / 2, 1080 - S(120));
		if (!standalone_) bar_.draw(r, fonts_);
	}

	void on_show() override {
		// The episode list's resume bars are stale after watching an episode.
		if (!episodes_.empty() && !loading_) refresh_in_ = 0.01f;
	}

private:
	std::string completion() const {
		if (episodes_.empty()) return series_.episode_label();
		int seen = 0;
		for (const jellyfin::Item &e : episodes_) seen += e.played ? 1 : 0;
		return std::to_string(episodes_.size()) + (episodes_.size() == 1 ? " episode" : " episodes") + "  \xC2\xB7  " +
				std::to_string(seen) + " watched";
	}

	Fonts &fonts_;
	Navigator &nav_;
	bool standalone_ = false;
	providers::Connection connection_;
	jellyfin::Item series_;
	std::vector<jellyfin::Item> episodes_;
	int selected_ = 0;
	bool loading_ = true;
	int pending_ = -1;
	float refresh_in_ = 0;
	std::string status_, error_;
	ui::Toast toast_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	tabs::TabBar bar_;
};

} // namespace

void play_provider_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection,
		const jellyfin::Item &item, std::weak_ptr<int> alive, std::function<void()> opened,
		std::function<void(const std::string &error)> failed) {
	play_item(fonts, nav, connection, item, alive, std::move(opened), std::move(failed));
}

void open_provider_episodes(Fonts &fonts, Navigator &nav, const providers::Connection &connection,
		const jellyfin::Item &series, bool standalone) {
	nav.push(std::unique_ptr<Screen>(new EpisodesScreen(fonts, nav, connection, series, standalone)));
}

// --- Provider home ------------------------------------------------------------------

ProviderScreen::ProviderScreen(Fonts &fonts, Navigator &nav, std::string connection_id, bool standalone)
	: fonts_(fonts), nav_(nav), standalone_(standalone), connection_id_(std::move(connection_id)),
	  bar_(connection_id_) {
	const providers::Connection *found = providers::store().find(connection_id_);
	if (!found) {
		error_ = "This connection is no longer saved. Add it again in Settings.";
		return;
	}
	connection_ = *found;
	load_libraries();
}

ProviderScreen::~ProviderScreen() = default;

void ProviderScreen::load_libraries() {
	loading_libraries_ = true;
	status_ = "Connecting to " + connection_.label + "\xE2\x80\xA6";
	std::weak_ptr<int> alive = alive_;
	jellyfin::fetch_views(connection_, [this, alive](bool ok, std::vector<jellyfin::Library> &views,
			const std::string &error) {
		if (alive.expired()) return;
		loading_libraries_ = false;
		status_.clear();
		error_.clear();
		auth_error_ = false;
		if (!ok) {
			error_ = error;
			auth_error_ = jellyfin::session_rejected(error);
			return;
		}
		// Only libraries this client can actually browse. Showing a Music or
		// Photos shortcut that opens an empty grid is worse than not showing it.
		libraries_.clear();
		for (const jellyfin::Library &library : views) {
			if (library.type == "movies" || library.type == "tvshows") libraries_.push_back(library);
		}
		if (libraries_.empty()) {
			status_ = views.empty() ? "This account has no libraries on that server."
									: "This server has no movie or TV libraries Prism can browse yet.";
			return;
		}
		// Movies first when present, else the first library the account can see.
		int first = 0;
		for (int i = 0; i < (int)libraries_.size(); i++) {
			if (libraries_[i].type == "movies") {
				first = i;
				break;
			}
		}
		select_library(first);
	});
}

void ProviderScreen::select_library(int index) {
	if (libraries_.empty()) return;
	library_ = std::clamp(index, 0, (int)libraries_.size() - 1);
	selected_ = 0;
	scroll_ = 0;
	// Do not leave the previous library's posters under the new header while
	// the request is out.
	items_.clear();
	cards_.clear();
	error_.clear();
	load_items();
}

void ProviderScreen::load_items(bool keep_window) {
	if (libraries_.empty()) return;
	const jellyfin::Library &lib = libraries_[library_];
	const int gen = ++request_gen_;
	loading_items_ = true;
	loading_more_ = false;
	no_more_ = false;
	status_ = "Loading " + lib.name + "\xE2\x80\xA6";
	std::weak_ptr<int> alive = alive_;
	const std::string keep = selected_ < (int)items_.size() ? items_[selected_].id : "";
	// A return from details/player refreshes the window the user had loaded,
	// not just page one: dropping page 3 would reset focus on a real library.
	const int limit = keep_window ? std::max(ITEMS_PER_PAGE, (int)items_.size()) : ITEMS_PER_PAGE;
	jellyfin::fetch_items(connection_, lib.id, 0, limit,
			[this, alive, keep, gen, limit](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
				if (alive.expired() || gen != request_gen_) return; // a newer library won
				loading_items_ = false;
				status_.clear();
				if (!ok) {
					error_ = error;
					auth_error_ = jellyfin::session_rejected(error);
					return;
				}
				error_.clear();
				auth_error_ = false;
				items_ = items;
				no_more_ = items.size() < limit;
				selected_ = 0;
				for (int i = 0; i < (int)items_.size(); i++) {
					if (!keep.empty() && items_[i].id == keep) selected_ = i;
				}
				rebuild_cards();
			});
}

// The next page is fetched as the selection nears the end, so a large library
// keeps its size without holding every title up front.
void ProviderScreen::load_more() {
	if (libraries_.empty() || loading_items_ || loading_more_ || no_more_) return;
	const int gen = request_gen_;
	const std::string library_id = libraries_[library_].id;
	loading_more_ = true;
	std::weak_ptr<int> alive = alive_;
	jellyfin::fetch_items(connection_, library_id, (int)items_.size(), ITEMS_PER_PAGE,
			[this, alive, gen](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
				if (alive.expired() || gen != request_gen_) return;
				loading_more_ = false;
				if (!ok || items.empty()) {
					no_more_ = true;
					return;
				}
				no_more_ = items.size() < ITEMS_PER_PAGE;
				items_.insert(items_.end(), items.begin(), items.end());
				rebuild_cards();
			});
}

void ProviderScreen::rebuild_cards() {
	cards_.clear();
	for (const jellyfin::Item &item : items_) cards_.push_back(card_for(connection_, item));
}

void ProviderScreen::move(int dx, int dy) {
	if (cards_.empty()) return;
	const int cols = columns();
	const int row = selected_ / cols, last = ((int)cards_.size() - 1) / cols;
	if (dx != 0) {
		if (dx < 0 && selected_ % cols == 0) {
			return; // the rail handles left off the grid via the bar
		}
		const int target = selected_ + dx;
		if (target >= 0 && target < (int)cards_.size() && target / cols == row) selected_ = target;
		return;
	}
	if (dy < 0) {
		if (row > 0) selected_ -= cols;
	} else if (dy > 0) {
		if (row < last) selected_ = std::min(selected_ + cols, (int)cards_.size() - 1);
	}
}

// Renew the token with the account's password. The saved connection keeps its
// id, address and device id, so this is the same device signing in again, and
// the store is only written after the server accepted the new token.
void ProviderScreen::begin_reauth() {
	const providers::Connection base = connection_;
	std::weak_ptr<int> alive = alive_;
	status_.clear();
	nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Sign in again",
			"Password for " + base.username + " on " + base.label, std::string(), true,
			[this, alive, base](bool accepted, const std::string &password) {
				if (!accepted || alive.expired()) return;
				status_ = "Signing in to " + base.label + "\xE2\x80\xA6";
				error_.clear();
				jellyfin::login(base, base.username, password,
						[this, alive, base](bool ok, const jellyfin::Auth &auth, const std::string &error) {
							// Persist before the screen check: a token the server just issued
							// must not be thrown away because the user backed out.
							bool found = false, ok_save = false;
							providers::Connection updated = base;
							if (ok) {
								providers::Connection *saved = providers::store().find(base.id);
								if (saved) {
									found = true;
									saved->token = auth.token;
									saved->user_id = auth.user_id;
									if (!auth.user_name.empty()) saved->username = auth.user_name;
									if (!auth.server_name.empty()) saved->label = auth.server_name;
									ok_save = providers::save_store();
									updated = *saved;
								}
							}
							if (alive.expired()) return;
							if (!ok) {
								// Keep the saved connection: only the in-memory error changes,
								// and Triangle goes straight back to the password prompt.
								status_.clear();
								error_ = error;
								auth_error_ = true;
								return;
							}
							if (!found) {
								status_.clear();
								error_ = "This connection is no longer saved. Add it again in Settings.";
								auth_error_ = false;
								return;
							}
							connection_ = updated;
							auth_error_ = false;
							error_.clear();
							status_ = ok_save ? "Signed in as " + connection_.username
											  : "Signed in, but the new token could not be saved";
							load_libraries();
						});
			}));
}

void ProviderScreen::open_selected() {
	if (selected_ < 0 || selected_ >= (int)items_.size()) return;
	// Cross opens the title, not a blind play: the details screen carries the
	// synopsis, the resume state and the one action that fits (play or the
	// episode list), and Back from it returns to this exact card.
	const jellyfin::Item item = items_[selected_];
	nav_.push(std::unique_ptr<Screen>(new ProviderDetailsScreen(fonts_, nav_, connection_, item, standalone_)));
}

void ProviderScreen::on_show() {
	// Resume positions changed on the server while a details page or the
	// player covered this grid; refresh exactly the window already loaded so
	// the selected card and scroll survive on a multi-page library.
	if (!loading_items_ && !items_.empty()) load_items(true);
}

void ProviderScreen::update(double dt, uint32_t pressed) {
	toast_.update(dt);
	if (standalone_) {
		if (pressed & platform::BUTTON_BACK) {
			nav_.pop();
			return;
		}
	} else if (bar_.handle_shoulders(pressed, fonts_, nav_)) {
		return;
	}
	const bool rail = focus_on_rail_;
	// Back from the grid focuses this service's rail shortcut.
	if (!standalone_ && (pressed & platform::BUTTON_BACK) && nav::focuses_rail({ rail || cards_.empty() })) {
		focus_on_rail_ = true;
		pressed &= ~platform::BUTTON_BACK;
	}
	if (focus_on_rail_) {
		if (bar_.handle_focused(pressed, fonts_, nav_)) return;
		if ((pressed & platform::BUTTON_RIGHT) && !cards_.empty()) {
			focus_on_rail_ = false;
			return;
		}
		if ((pressed & platform::BUTTON_UP) && !cards_.empty()) {
			// keep the rail
		}
		if (!standalone_) bar_.update(dt, true);
		return;
	}
	if (!rail && !libraries_.empty() && (pressed & (platform::BUTTON_L1 | platform::BUTTON_R1))) {
		select_library((library_ + ((pressed & platform::BUTTON_R1) ? 1 : -1) + (int)libraries_.size()) %
				(int)libraries_.size());
		return;
	}
	if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT | platform::BUTTON_UP | platform::BUTTON_DOWN)) {
		move((pressed & platform::BUTTON_LEFT) ? -1 : (pressed & platform::BUTTON_RIGHT) ? 1 : 0,
				(pressed & platform::BUTTON_UP) ? -1 : (pressed & platform::BUTTON_DOWN) ? 1 : 0);
		if (!no_more_ && selected_ + 8 >= (int)items_.size()) load_more();
	}
	if (pressed & platform::BUTTON_ACCEPT) open_selected();
	if (pressed & platform::BUTTON_TRIANGLE) {
		// A refused token cannot be refreshed away; renew it instead.
		if (auth_error_) begin_reauth();
		else load_items();
	}
	for (int i = 0; i < (int)cards_.size(); i++) {
		cards_[i].focus = ui::approach(cards_[i].focus, i == selected_ ? 1.0f : 0.0f, dt);
	}
	if (!cards_.empty()) {
		scroll_ = ui::follow(scroll_, (selected_ / columns()) * pitch(), cell_h(), view_h(), dt);
	}
	if (!standalone_) bar_.update(dt, false);
}

void ProviderScreen::draw(Renderer &r) {
	prism::empty_backdrop(r);
	// Header: the service, the library, and how much of it is here.
	const std::string label = libraries_.empty() ? "Jellyfin" : libraries_[library_].name;
	r.text(fonts_.page_header, "Jellyfin", margin_x(standalone_), title_y(), theme::BASE_CONTENT);
	const float w = fonts_.page_header.measure("Jellyfin");
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(connection_.label, S(620)), margin_x(standalone_) + w + S(22), title_y(),
			theme::PRIMARY);
	r.text(fonts_.small, label + "  \xC2\xB7  " + std::to_string(items_.size()) +
					(items_.size() == 1 ? " title" : " titles"), margin_x(standalone_), count_y(),
			theme::BASE_CONTENT_MUTED);

	if (!error_.empty()) {
		r.text(fonts_.body, fonts_.body.ellipsize(error_, view_w(standalone_)), margin_x(standalone_), grid_top() + S(60), theme::ERROR);
	} else if (!status_.empty()) {
		r.text(fonts_.body, status_, margin_x(standalone_), grid_top() + S(60), theme::BASE_CONTENT_MUTED);
	} else if (cards_.empty()) {
		r.text(fonts_.body, "This library is empty.", margin_x(standalone_), grid_top() + S(60), theme::BASE_CONTENT_MUTED);
	}

	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < (int)cards_.size(); i++) {
			if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
			const float x = margin_x(standalone_) + (i % columns()) * (card_w() + gap());
			const float y = grid_top() + (i / columns()) * pitch() - scroll_;
			if (y > tabs::content_bottom() || y + cell_h() < 0) continue;
			draw_poster(r, fonts_, cards_[i], x, y, card_w(), card_h());
		}
	}

	std::vector<ui::Hint> hints = { { "\xC3\x97", "Open" },
		auth_error_ ? ui::Hint{ "\xE2\x96\xB3", "Sign in again" } : ui::Hint{ "\xE2\x96\xB3", "Refresh" } };
	if (libraries_.size() > 1) hints.push_back({ "\xE2\x86\xBA\xE2\x86\xBB", "Library" });
	hints.push_back(standalone_ ? ui::Hint{ "\xE2\x97\x8B", "Back" } : ui::Hint{ "\xE2\x97\x8B", "Rail" });
	ui::hints(r, fonts_.small, hints, margin_x(standalone_), 1080 - S(46));
	toast_.draw(r, fonts_.body, W / 2, 1080 - S(120));
	if (!standalone_) bar_.draw(r, fonts_);
}
