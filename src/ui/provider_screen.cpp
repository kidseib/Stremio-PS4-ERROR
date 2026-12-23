#include "provider_screen.h"

#include "chip_window.h"

#include "../core/profile_controls.h"
#include "../platform/platform.h"
#include "../providers/provider.h"
#include "../core/access_policy.h"
#include "components.h"
#include "keyboard_screen.h"
#include "nav_policy.h"
#include "player_screen.h"
#include "details_screen.h"
#include "provider_play.h"
#include "prism.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

using theme::S;
const int ITEMS_PER_PAGE = 120;
const int HOME_ROW_ITEMS = 12;
const int HOME_MAX_LIBRARY_ROWS = 4;
using namespace poster_grid;

#define W (theme::canvas_w())
#define H (theme::canvas_h())
#if !defined(STREMIO_PS4)
const int PROVIDER_MOUSE_CHIP_BASE = 100;
const int PROVIDER_MOUSE_HOME_BASE = 10000; // + row * 1000 + card
const int PROVIDER_MOUSE_GRID_BASE = 20000;
#endif
float margin_x(bool standalone) { return standalone ? theme::S(96) : tabs::content_left(); }
float view_w(bool standalone) { return standalone ? theme::canvas_w() - theme::S(96) - theme::S(52) : tabs::content_right() - tabs::content_left(); }
float title_y() { return S(56); }
float count_y() { return S(98); }
float chips_y() { return S(124); }
float chips_h() { return S(44); }
float content_top() { return S(198); }
float view_bottom() { return tabs::content_bottom(); }
float grid_view_h() { return view_bottom() - content_top(); }

float home_gap() { return S(22); }
float home_title_h() { return S(34); }
float shelf_caption_h() { return S(82); }
float shelf_gap() { return S(9); }

// One shelf metric drives drawing *and* scrolling, so a row can never be sized
// one way and moved another. The pitch is half the usable band, so exactly two
// shelves are always fully visible; the poster width follows from the pitch and
// the column count from the width, which keeps the layout sane at 100% and at
// 130% UI scale.
struct Shelf {
	float card_w = 0;
	float card_h = 0;
	float pitch = 0;
	int columns = 1;
	int rows = 2; // how many shelves are fully visible at once
};

float shelf_bottom() { return view_bottom() - S(36); } // keep the footer hints clear

Shelf shelf_metrics(float content_w) {
	const float band = shelf_bottom() - content_top();
	Shelf shelf;
	// Try two shelves first. If the captions and posters would become too small
	// for the current UI scale, show one large shelf at a time instead of two
	// postage stamps: the row scroll then moves a whole shelf per press.
	const float two_row_h = band / 2.0f - home_title_h() - shelf_caption_h() - shelf_gap();
	shelf.rows = two_row_h >= S(150) ? 2 : 1;
	shelf.pitch = band / shelf.rows;
	shelf.card_h = std::max(S(140), shelf.pitch - home_title_h() - shelf_caption_h() - shelf_gap());
	shelf.card_w = shelf.card_h / 1.5f;
	shelf.columns = std::clamp((int)((content_w + home_gap()) / (shelf.card_w + home_gap())), 3, 12);
	return shelf;
}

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
	if (!item.backdrop_tag.empty()) {
		card.backdrop.push_back(jellyfin::artwork_url(c.base_url, item.id, item.backdrop_tag, 1280, true, c.id));
		card.backdrop_headers = jellyfin::auth_headers(c);
	}
	card.meta_id = !item.imdb_id.empty() ? item.imdb_id : item.id;
	card.imdb_id = item.imdb_id;
	card.type = item.is_series() ? "series" : item.is_episode() ? "episode" : "movie";
	card.age_rating = item.official_rating;
	card.overview = item.overview;
	card.library_id = item.library_id;
	if (item.year > 0) card.release_info = std::to_string(item.year);
	CardSource source;
	source.provider_id = c.id;
	source.item_id = item.id;
	source.label = c.label.empty() ? jellyfin::server_label(c.base_url) : c.label;
	source.type = card.type;
	source.meta_id = item.id;
	source.season = item.season;
	source.episode = item.episode;
	source.series_id = item.is_series() ? item.id : item.series_id;
	source.series_name = item.series_name;
	source.rating = item.official_rating;
	source.library_id = item.library_id;
	source.resume_ticks = item.position_ticks;
	card.sources.push_back(std::move(source));
	return card;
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
					self->episodes_.clear();
					for (const jellyfin::Item &item : items) {
						if (access_policy::rating_allowed(profile_controls::current(), item.official_rating))
							self->episodes_.push_back(item);
					}
					self->status_.clear();
					if (items.empty()) self->status_ = "This show has no episodes on this server.";
				});
	}

	void update(double dt, uint32_t pressed) override {
		if (menu_.active()) {
			const int choice = menu_.update(dt, pressed);
			if (choice >= 0 && choice < (int)menu_items_.size()) {
				const ui::QuickMenu::Action action = menu_items_[choice].action;
				const std::string message = card_actions::run(action, menu_card_, fonts_, nav_);
				if (!message.empty()) toast_.show(message);
				if (action == ui::QuickMenu::Action::RemoveProgress) refresh_in_ = 0.01f;
			}
			return;
		}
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
							if (ok) {
							self->episodes_.clear();
							for (const jellyfin::Item &item : items) {
								if (access_policy::rating_allowed(profile_controls::current(), item.official_rating))
									self->episodes_.push_back(item);
							}
						}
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
			provider_play::play(fonts_, nav_, connection_, episode, alive_, [this] { pending_ = -1; },
					[this](const std::string &error) {
						pending_ = -1;
						toast_.show(error, true);
					});
		}
		if (pressed & platform::BUTTON_TRIANGLE) {
			const jellyfin::Item &episode = episodes_[selected_];
			menu_card_ = card_for(connection_, episode);
			menu_card_.title = series_.name;
			menu_card_.type = "series";
			menu_card_.meta_id = !series_.imdb_id.empty() ? series_.imdb_id : series_.id;
			menu_card_.imdb_id = series_.imdb_id;
			menu_items_ = card_actions::menu(menu_card_);
			menu_.open(menu_items_);
		}
		if (pressed & platform::BUTTON_SQUARE) {
			// Refresh the resume positions after watching something.
			loading_ = true;
			status_ = "Refreshing\xE2\x80\xA6";
			std::weak_ptr<int> alive = alive_;
			EpisodesScreen *self = this;
			jellyfin::fetch_episodes(connection_, series_.id,
					[alive, self](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
						if (alive.expired()) return;
						self->loading_ = false;
						if (ok) {
						self->episodes_.clear();
						for (const jellyfin::Item &item : items) {
							if (access_policy::rating_allowed(profile_controls::current(), item.official_rating))
								self->episodes_.push_back(item);
						}
					}
						else self->error_ = error;
						self->status_.clear();
					});
		}
	}

	void draw(Renderer &r) override {
		r.vertical_fade(0, 0, W, H, theme::BASE_100, 0.0f, 0.42f);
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
		const std::vector<ui::Hint> hints = { { "\xC3\x97", "Play" }, { "\xE2\x96\xB3", "Actions" },
			{ "\xE2\x96\xA1", "Refresh" }, { "\xE2\x97\x8B", "Back" } };
		ui::hints(r, fonts_.small, hints, margin_x(standalone_), theme::canvas_h() - S(46));
		toast_.draw(r, fonts_.body, W / 2, theme::canvas_h() - S(120));
		if (!standalone_) bar_.draw(r, fonts_);
		menu_.draw(r, fonts_);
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
	ui::QuickMenu menu_;
	Card menu_card_;
	std::vector<ui::QuickMenu::Item> menu_items_;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	tabs::TabBar bar_;
};

} // namespace

void play_provider_item(Fonts &fonts, Navigator &nav, const providers::Connection &connection,
		const jellyfin::Item &item, std::weak_ptr<int> alive, std::function<void()> opened,
		std::function<void(const std::string &error)> failed) {
	provider_play::play(fonts, nav, connection, item, alive, std::move(opened), std::move(failed));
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
	// A Blocked service is refused at the door, not merely left out of the rail:
	// no path may open it for this profile.
	if (!profile_controls::current().can_open_service(connection_id_)) {
		error_ = "This profile is not allowed to open this service. A parent can change that in Settings.";
		return;
	}
	if (!providers::supports(*found, providers::CAP_BROWSE)) {
		error_ = "This service cannot be browsed by Prism yet.";
		return;
	}
	connection_ = *found;
	load_libraries();
}

#if !defined(STREMIO_PS4)
// The pointer picks a chip, a shelf card or a grid card; the wheel moves the
// same selection the pad moves. The rail keeps its own targets.
void ProviderScreen::mouse_hover(int target) {
	if (card_menu_.active()) {
		card_menu_.mouse_hover(target);
		return;
	}
	hint_hover_ = target >= ui::MOUSE_HINTS ? target - ui::MOUSE_HINTS : -1;
	if (!standalone_ && target >= tabs::TabBar::MOUSE_BASE) {
		focus_on_rail_ = true;
		zone_ = RAIL;
		bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
		return;
	}
	if (target >= PROVIDER_MOUSE_CHIP_BASE && target < PROVIDER_MOUSE_HOME_BASE) {
		const int i = target - PROVIDER_MOUSE_CHIP_BASE;
		if (i >= 0 && i <= (int)libraries_.size()) {
			focus_on_rail_ = false;
			zone_ = CHIPS;
			chip_ = i;
		}
		return;
	}
	if (target >= PROVIDER_MOUSE_HOME_BASE && target < PROVIDER_MOUSE_GRID_BASE) {
		const int r = (target - PROVIDER_MOUSE_HOME_BASE) / 1000;
		const int i = (target - PROVIDER_MOUSE_HOME_BASE) % 1000;
		if (r >= 0 && r < (int)rows_.size() && i >= 0 && i < (int)rows_[r].cards.size()) {
			focus_on_rail_ = false;
			view_ = HOME;
			zone_ = CONTENT;
			row_ = r;
			rows_[r].selected = i;
		}
		return;
	}
	if (target >= PROVIDER_MOUSE_GRID_BASE) {
		const int i = target - PROVIDER_MOUSE_GRID_BASE;
		if (i >= 0 && i < (int)cards_.size()) {
			focus_on_rail_ = false;
			view_ = GRID;
			zone_ = CONTENT;
			selected_ = i;
		}
	}
}

bool ProviderScreen::mouse_click(int target) {
	if (card_menu_.active()) {
		card_menu_.mouse_click(target);
		return false;
	}
	if (target >= ui::MOUSE_HINTS) {
		const uint32_t button = ui::pc_hint_button_at(target - ui::MOUSE_HINTS);
		if (!button) return false;
		queued_ = button;
		return false;
	}
	if (!standalone_ && target >= tabs::TabBar::MOUSE_BASE) {
		mouse_hover(target);
		// Open the page on the click itself, exactly as Library does. The old
		// path returned true and waited for the main loop to replay the click
		// as Select, which only worked when this page already treated the rail
		// as focused.
		bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, nav_);
		return false;
	}
	if (target >= PROVIDER_MOUSE_CHIP_BASE && target < PROVIDER_MOUSE_HOME_BASE) {
		const int i = target - PROVIDER_MOUSE_CHIP_BASE;
		if (i < 0 || i > (int)libraries_.size()) return false;
		mouse_hover(target);
		// A clicked library tab says which one it is, so the click can be proven
		// from the log the same way a card click is.
		if (i < (int)chip_labels_.size()) {
			platform::log("provider tab click: tab=%d label='%s'", i, chip_labels_[i].c_str());
		}
		// The click is the action: the tab opens here, once. Replaying it as
		// Select reopened the tab that was already open, which cleared the grid
		// and asked the server for it again.
		open_chip();
		return false;
	}
	if (target >= PROVIDER_MOUSE_HOME_BASE && target < PROVIDER_MOUSE_GRID_BASE) {
		mouse_hover(target);
		return view_ == HOME && zone_ == CONTENT;
	}
	if (target >= PROVIDER_MOUSE_GRID_BASE) {
		mouse_hover(target);
		return view_ == GRID && zone_ == CONTENT;
	}
	return false;
}

void ProviderScreen::mouse_wheel(float delta) {
	if (delta == 0 || focus_on_rail_) return;
	const int step = delta > 0 ? -1 : 1;
	if (zone_ == CHIPS) {
		chip_ = std::clamp(chip_ + step, 0, (int)libraries_.size());
		return;
	}
	if (view_ == HOME) {
		if (!rows_.empty()) row_ = std::clamp(row_ + step, 0, (int)rows_.size() - 1);
	} else if (!cards_.empty()) {
		const int cols = columns();
		selected_ = std::clamp(selected_ + step * cols, 0, (int)cards_.size() - 1);
	}
}
#endif

ProviderScreen::~ProviderScreen() = default;

void ProviderScreen::load_libraries() {
	loading_libraries_ = true;
	status_ = "Connecting to " + connection_.label + "\xE2\x80\xA6";
	error_.clear();
	std::weak_ptr<int> alive = alive_;
	const int gen = ++request_gen_;
	jellyfin::fetch_views(connection_, [this, alive, gen](bool ok, std::vector<jellyfin::Library> &views,
			const std::string &error) {
		if (alive.expired() || gen != request_gen_) return;
		loading_libraries_ = false;
		status_.clear();
		auth_error_ = false;
		if (!ok) {
			error_ = error;
			auth_error_ = jellyfin::session_rejected(error);
			return;
		}
		// Every library this client can browse, in the server's own order, under
		// the server's own names: Movies, TV Shows, and the mixed library that has
		// no CollectionType at all (1.6.3 dropped that one). A Music or Photos
		// library is not a movie/TV grid, so it is left out rather than opening
		// empty.
		std::vector<jellyfin::Library> browsable;
		const profile_controls::Settings &rules = profile_controls::current();
		for (const jellyfin::Library &library : views) {
			if (!library.browsable()) continue;
			if (!access_policy::library_allowed(rules, access_policy::library_key(connection_.id, library.id))) continue;
			browsable.push_back(library);
		}
		libraries_.swap(browsable);
		// The chip row is keyed by library id, so the layout is rebuilt wherever
		// the list changes, not by comparing counts: a server can rename or
		// reorder libraries without changing how many there are.
		rebuild_chip_layout();
		error_.clear();
		if (libraries_.empty()) {
			status_ = views.empty() ? "This account has no libraries on that server."
									: "This server has no movie or TV libraries Prism can browse yet.";
			chip_ = 0;
			view_ = HOME;
			return;
		}
		// Stay on the same library across a refresh when it still exists.
		int keep = -1;
		for (int i = 0; i < (int)libraries_.size(); i++) {
			if (i == library_) keep = i;
		}
		library_ = keep < 0 ? 0 : keep;
		chip_ = view_ == HOME ? 0 : library_ + 1;
		focus_on_rail_ = false;
		load_home();
	});
}

void ProviderScreen::load_home() {
	rows_.clear();
	rows_scroll_ = 0;
	row_ = 0;
	++home_gen_;
	HomeRow resume;
	resume.key = "resume";
	resume.title = "Continue watching";
	resume.library_id.clear();
	rows_.push_back(std::move(resume));
	const int count = std::min((int)libraries_.size(), HOME_MAX_LIBRARY_ROWS);
	for (int i = 0; i < count; i++) {
		HomeRow row;
		row.key = "library-" + libraries_[i].id;
		row.title = libraries_[i].name + "  \xC2\xB7  Recently added";
		row.library_id = libraries_[i].id;
		rows_.push_back(std::move(row));
	}
	load_rows();
}

void ProviderScreen::load_rows() {
	for (int i = 0; i < (int)rows_.size(); i++) refresh_home_row(i);
}

void ProviderScreen::refresh_home_row(int index) {
	if (index < 0 || index >= (int)rows_.size()) return;
	HomeRow &row = rows_[index];
	row.loading = true;
	row.error = false;
	row.status = "Loading\xE2\x80\xA6";
	++home_gen_;
	const int row_gen = ++row.gen;
	std::weak_ptr<int> alive = alive_;
	auto done = [this, alive, row_gen, index](bool ok, std::vector<jellyfin::Item> &items, const std::string &error) {
		// Only this row's newest request may answer. A batch counter here would
		// be bumped by every row and would leave all but the last one loading.
		if (alive.expired() || row_gen != rows_[index].gen) return;
		HomeRow &row = rows_[index];
		row.loading = false;
		if (!ok) {
			row.error = true;
			row.status = error;
			return;
		}
		row.items.clear();
		for (const jellyfin::Item &item : items) {
			if (access_policy::rating_allowed(profile_controls::current(), item.official_rating))
				row.items.push_back(item);
		}
		row.cards.clear();
		for (const jellyfin::Item &item : row.items) row.cards.push_back(card_for(connection_, item));
		row.selected = std::min(row.selected, std::max(0, (int)row.cards.size() - 1));
		row.status.clear();
		if (items.empty()) {
			row.status = row.library_id.empty() ? "Nothing in progress on this server."
												: "No titles in this library yet.";
		}
	};
	if (row.library_id.empty()) {
		jellyfin::fetch_resume(connection_, HOME_ROW_ITEMS, done);
	} else {
		jellyfin::fetch_latest(connection_, row.library_id, HOME_ROW_ITEMS, done);
	}
}

void ProviderScreen::select_library(int index, bool show_grid) {
	if (libraries_.empty()) return;
	const int next = std::clamp(index, 0, (int)libraries_.size() - 1);
	// Choosing the tab that is already open keeps the grid it already loaded.
	// Clearing it and fetching it again made a click on the active tab look like
	// the list had broken, and lost the place in a long library.
	if (next == library_ && view_ == (show_grid ? GRID : HOME) && !items_.empty()) {
		chip_ = next + 1;
		return;
	}
	library_ = next;
	chip_ = library_ + 1;
	selected_ = 0;
	scroll_ = 0;
	items_.clear();
	cards_.clear();
	error_.clear();
	view_ = show_grid ? GRID : HOME;
	zone_ = CONTENT;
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
				const profile_controls::Settings &rules = profile_controls::current();
				items_.erase(std::remove_if(items_.begin(), items_.end(),
									 [&rules](const jellyfin::Item &item) {
										 return !access_policy::rating_allowed(rules, item.official_rating);
									 }),
						items_.end());
				no_more_ = items.size() < static_cast<size_t>(limit);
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
				const profile_controls::Settings &rules = profile_controls::current();
				for (const jellyfin::Item &item : items) {
					if (access_policy::rating_allowed(rules, item.official_rating)) items_.push_back(item);
				}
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
		if (row > 0) {
			selected_ -= cols;
		} else {
			zone_ = CHIPS; // up from the first row reaches the categories
		}
	} else if (dy > 0) {
		if (row < last) selected_ = std::min(selected_ + cols, (int)cards_.size() - 1);
	}
}

void ProviderScreen::move_home(int dx, int dy) {
	if (rows_.empty()) return;
	HomeRow &row = rows_[row_];
	if (dx != 0) {
		if (row.cards.empty()) return;
		row.selected = std::clamp(row.selected + dx, 0, (int)row.cards.size() - 1);
		return;
	}
	if (dy < 0) {
		if (row_ == 0) {
			zone_ = CHIPS;
		} else {
			row_--;
		}
	} else if (dy > 0 && row_ + 1 < (int)rows_.size()) {
		row_++;
	}
}

void ProviderScreen::cycle_chip(int step) {
	if (libraries_.empty()) return;
	const int count = (int)libraries_.size() + 1;
	chip_ = (chip_ + step + count * 2) % count;
	if (chip_ == 0) {
		view_ = HOME;
		zone_ = CONTENT;
		row_ = 0;
		load_rows();
	} else {
		select_library(chip_ - 1, true);
	}
}

bool ProviderScreen::open_chip() {
	if (chip_ == 0) {
		view_ = HOME;
		zone_ = CONTENT;
		if (rows_.empty()) load_home();
		return true;
	}
	select_library(chip_ - 1, true);
	return true;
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

void ProviderScreen::open_item(const jellyfin::Item &item) {
	// The server's own browser is a shortcut, not a second details page. Its
	// titles open the same universal screen as every other entry point.
	Card card = card_for(connection_, item);
	// Pin the card to the item the server listed. The details page loads by
	// this id and refuses any other, so a title that shares the card's name or
	// its IMDb id can never open in its place.
	CardSource pinned;
	pinned.provider_id = connection_.id;
	pinned.item_id = item.id;
	pinned.label = connection_.label;
	pinned.type = card.type;
	pinned.library_id = item.library_id;
	pinned.series_id = item.series_id;
	pinned.series_name = item.series_name;
	pinned.season = item.season;
	pinned.episode = item.episode;
	card.sources.insert(card.sources.begin(), pinned);
	platform::log("open card: name='%s' id='%s' server='%s'", item.name.c_str(), item.id.c_str(),
			connection_.id.c_str());
	open_details(card, fonts_, nav_);
}

void ProviderScreen::open_selected() {
	if (selected_ < 0 || selected_ >= (int)items_.size()) return;
	open_item(items_[selected_]);
}

void ProviderScreen::open_home_item() {
	if (row_ < 0 || row_ >= (int)rows_.size()) return;
	const HomeRow &row = rows_[row_];
	if (row.selected < 0 || row.selected >= (int)row.items.size()) return;
	open_item(row.items[row.selected]);
}

void ProviderScreen::on_show() {
	if (first_show_) {
		first_show_ = false;
		return;
	}
	// Resume positions changed on the server while a details page or the player
	// covered this page. Refresh what the user is looking at, not the whole
	// page: the grid keeps its loaded window so focus and scroll survive.
	if (view_ == GRID && !loading_items_ && !items_.empty()) {
		load_items(true);
	} else if (view_ == HOME) {
		load_rows();
	}
}

// The chip row depends on the library list and the UI scale only; measuring it
// per frame would shape every label 60 times a second for nothing.
void ProviderScreen::rebuild_chip_layout() {
	chip_labels_.clear();
	chip_widths_.clear();
	for (int i = 0; i < (int)libraries_.size() + 1; i++) {
		const std::string full = i == 0 ? "Home" : libraries_[i - 1].name;
		chip_labels_.push_back(fonts_.small.ellipsize(full, S(260)));
		chip_widths_.push_back(std::min(ui::chip_width(fonts_.small, full), ui::chip_width(fonts_.small, chip_labels_.back())));
	}
	chip_scale_ = theme::ui_scale_percent();
}

void ProviderScreen::update(double dt, uint32_t pressed) {
#if !defined(STREMIO_PS4)
	if (queued_) {
		pressed |= queued_;
		queued_ = 0;
	}
#endif
	toast_.update(dt);
	if (card_menu_.active()) {
		const int choice = card_menu_.update(dt, pressed);
		if (choice >= 0 && choice < (int)card_menu_items_.size()) {
			const ui::QuickMenu::Action action = card_menu_items_[choice].action;
			const std::string message = card_actions::run(action, card_menu_card_, fonts_, nav_);
			if (!message.empty()) toast_.show(message);
			if (action == ui::QuickMenu::Action::RemoveProgress) {
				if (view_ == HOME) load_home();
				else load_items(true);
			}
		}
		return;
	}
	// The UI scale can change while this screen is mounted (Settings), so the
	// measured widths are refreshed here; the library list itself rebuilds the
	// layout where it is assigned.
	if (chip_scale_ != theme::ui_scale_percent()) rebuild_chip_layout();
	if (standalone_) {
		if ((pressed & platform::BUTTON_BACK) && zone_ != CHIPS && view_ == HOME) {
			nav_.pop();
			return;
		}
	}
	if (focus_on_rail_) {
		if (bar_.handle_focused(pressed, fonts_, nav_)) return;
		if (pressed & platform::BUTTON_RIGHT) {
			focus_on_rail_ = false;
			zone_ = CONTENT;
			return;
		}
		bar_.update(dt, true);
		return;
	}

	// Back: categories are not a level; from the grid Back returns to the
	// server home, and from the home Back focuses the rail (or pops the
	// standalone server page).
	if (pressed & platform::BUTTON_BACK) {
		if (view_ == GRID) {
			view_ = HOME;
			zone_ = CONTENT;
			if (rows_.empty()) load_home();
			return;
		}
		if (standalone_) {
			nav_.pop();
			return;
		}
		if (nav::focuses_rail({ zone_ == RAIL })) {
			focus_on_rail_ = true;
			zone_ = RAIL;
			return;
		}
	}

	// L1/R1 are library keys on a provider page. This runs before the rail's
	// tab switch; 1.6.3 handed the press to the rail, so L1/R1 never changed
	// library and every server looked stuck on its first category.
	if (!libraries_.empty() && (pressed & (platform::BUTTON_L1 | platform::BUTTON_R1))) {
		cycle_chip((pressed & platform::BUTTON_R1) ? 1 : -1);
		return;
	}
	if (!standalone_ && bar_.handle_shoulders(pressed, fonts_, nav_)) return;

	if (zone_ == CHIPS) {
		if (pressed & platform::BUTTON_LEFT) chip_ = std::max(0, chip_ - 1);
		if (pressed & platform::BUTTON_RIGHT) chip_ = std::min((int)libraries_.size(), chip_ + 1);
		if (pressed & platform::BUTTON_DOWN) {
			zone_ = CONTENT;
			if (chip_ > 0 || view_ == HOME) {
				row_ = 0;
			}
		}
		if (pressed & platform::BUTTON_ACCEPT) open_chip();
		if (pressed & platform::BUTTON_TRIANGLE) {
			if (auth_error_) begin_reauth();
			else load_libraries();
		}
		if (chip_focus_.size() != chip_labels_.size()) chip_focus_.resize(chip_labels_.size(), 0.0f);
		for (int i = 0; i < (int)chip_focus_.size(); i++) {
			chip_focus_[i] = ui::approach(chip_focus_[i], i == chip_ ? 1.0f : 0.0f, dt);
		}
		if (!standalone_) bar_.update(dt, false);
		return;
	}

	// Content.
	if (view_ == HOME) {
		if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT | platform::BUTTON_UP | platform::BUTTON_DOWN)) {
			move_home((pressed & platform::BUTTON_LEFT) ? -1 : (pressed & platform::BUTTON_RIGHT) ? 1 : 0,
					(pressed & platform::BUTTON_UP) ? -1 : (pressed & platform::BUTTON_DOWN) ? 1 : 0);
		}
		if (pressed & platform::BUTTON_ACCEPT) open_home_item();
		if (pressed & platform::BUTTON_OPTIONS) {
			// "All titles" for the row in focus; the resume row has no library.
			if (row_ >= 0 && row_ < (int)rows_.size() && !rows_[row_].library_id.empty()) {
				for (int i = 0; i < (int)libraries_.size(); i++) {
					if (libraries_[i].id == rows_[row_].library_id) select_library(i, true);
				}
			}
		}
		if (pressed & platform::BUTTON_SQUARE) load_rows();
		if (pressed & platform::BUTTON_TRIANGLE) {
			if (auth_error_) begin_reauth();
			else if (row_ >= 0 && row_ < (int)rows_.size() && rows_[row_].selected >= 0 &&
					rows_[row_].selected < (int)rows_[row_].cards.size()) {
				card_menu_card_ = rows_[row_].cards[rows_[row_].selected];
				card_menu_items_ = card_actions::menu(card_menu_card_);
				card_menu_.open(card_menu_items_);
			} else if (!libraries_.empty()) load_rows();
			else load_libraries();
		}
	} else {
		if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_RIGHT | platform::BUTTON_UP | platform::BUTTON_DOWN)) {
			move((pressed & platform::BUTTON_LEFT) ? -1 : (pressed & platform::BUTTON_RIGHT) ? 1 : 0,
					(pressed & platform::BUTTON_UP) ? -1 : (pressed & platform::BUTTON_DOWN) ? 1 : 0);
			if (!no_more_ && selected_ + 8 >= (int)items_.size()) load_more();
		}
		if (pressed & platform::BUTTON_ACCEPT) open_selected();
		if (pressed & platform::BUTTON_TRIANGLE) {
			// A refused token cannot be refreshed away; renew it instead.
			if (auth_error_) begin_reauth();
			else if (selected_ >= 0 && selected_ < (int)cards_.size()) {
				card_menu_card_ = cards_[selected_];
				card_menu_items_ = card_actions::menu(card_menu_card_);
				card_menu_.open(card_menu_items_);
			}
		}
		if (pressed & platform::BUTTON_SQUARE) {
			view_ = HOME;
			zone_ = CONTENT;
			if (rows_.empty()) load_home();
		}
		if (pressed & platform::BUTTON_OPTIONS) {
			chip_ = library_ + 1;
			zone_ = CHIPS;
		}
	}

	// Focus/scroll animation (all rows are cheap; only visible ones draw).
	if (chip_focus_.size() != chip_labels_.size()) chip_focus_.resize(chip_labels_.size(), 0.0f);
	for (float &focus : chip_focus_) focus = ui::approach(focus, 0.0f, dt);
	if (view_ == HOME) {
		const float content_w = view_w(standalone_);
		const Shelf shelf = shelf_metrics(content_w);
		for (int r = 0; r < (int)rows_.size(); r++) {
			HomeRow &row = rows_[r];
			const bool focused = r == row_;
			for (int i = 0; i < (int)row.cards.size(); i++) {
				row.cards[i].focus = ui::approach(row.cards[i].focus, focused && i == row.selected ? 1.0f : 0.0f, dt);
			}
			if (focused && !row.cards.empty()) {
				row.scroll = ui::follow(row.scroll, row.selected * (shelf.card_w + home_gap()), shelf.card_w, content_w, dt);
			}
		}
		// Scroll a window of two whole shelves, never a fraction: a partially
		// visible row cannot be drawn (no scissor) and would leave a blank band.
		const float total = rows_.size() * shelf.pitch;
		const float limit = std::max(0.0f, total - shelf.rows * shelf.pitch);
		const float target = std::clamp(std::max(0, row_ - (shelf.rows - 1)) * shelf.pitch, 0.0f, limit);
		rows_scroll_ = ui::approach(rows_scroll_, target, dt);
	} else {
		for (int i = 0; i < (int)cards_.size(); i++) {
			cards_[i].focus = ui::approach(cards_[i].focus, i == selected_ ? 1.0f : 0.0f, dt);
		}
		if (!cards_.empty()) {
			scroll_ = ui::follow(scroll_, (selected_ / columns()) * pitch(), cell_h(), grid_view_h(), dt);
		}
	}
	if (!standalone_) bar_.update(dt, false);
}

void ProviderScreen::draw(Renderer &r) {
	const Card *focused = nullptr;
	if (view_ == GRID && selected_ >= 0 && selected_ < (int)cards_.size()) focused = &cards_[selected_];
	if (view_ == HOME && row_ >= 0 && row_ < (int)rows_.size()) {
		const HomeRow &row = rows_[row_];
		if (row.selected >= 0 && row.selected < (int)row.cards.size()) focused = &row.cards[row.selected];
	}
	if (focused && !focused->backdrop.empty()) prism::backdrop(r, focused->backdrop, margin_x(standalone_), 1, focused->backdrop_headers);
	else prism::empty_backdrop(r);
	const float x = margin_x(standalone_);
	const float w = view_w(standalone_);
	const std::string provider = providers::kind_name(connection_.kind);

	// Header: the provider, the server, and where in it the user is.
	r.text(fonts_.page_header, provider, x, title_y(), theme::BASE_CONTENT);
	const float provider_w = fonts_.page_header.measure(provider);
	r.text(fonts_.page_header, fonts_.page_header.ellipsize(connection_.label, S(620)), x + provider_w + S(22), title_y(),
			theme::PRIMARY);
	std::string subtitle;
	if (loading_libraries_) {
		subtitle = status_;
	} else if (!libraries_.empty()) {
		subtitle = std::to_string(libraries_.size()) + (libraries_.size() == 1 ? " library" : " libraries");
		if (view_ == GRID) {
			subtitle += "  \xC2\xB7  " + libraries_[library_].name + "  \xC2\xB7  " + std::to_string(items_.size()) +
					(items_.size() == 1 ? " title" : " titles");
		} else {
			subtitle += "  \xC2\xB7  Server home";
		}
	} else {
		subtitle = status_;
	}
	r.text(fonts_.small, fonts_.small.ellipsize(subtitle, w), x, count_y(), theme::BASE_CONTENT_MUTED);

	// Category chips: Home, then every browsable library under its real name.
	if (!libraries_.empty()) {
		const float cy = chips_y();
		// Keep the focused chip on screen when a server has many libraries: the
		// row scrolls horizontally by whole chips (ui::chip_window), never by
		// clipping a pill or leaving the focused library off-screen.
		const float gap = S(10);
		// Drawn from the cached layout; the library callback and a UI-scale change
		// rebuild it. The size check is a belt-and-braces guard against an
		// out-of-range index, not the invalidation itself.
		if ((int)chip_labels_.size() == (int)libraries_.size() + 1) {
			const ui::ChipWindow window = ui::chip_window(chip_widths_, gap, w, chip_);
			float cx = x;
			for (int i = window.first; i <= window.last; i++) {
				const bool active = (i == 0 && view_ == HOME) || (i > 0 && view_ == GRID && library_ == i - 1);
				const float focus = i < (int)chip_focus_.size() ? chip_focus_[i] : 0.0f;
				ui::chip(r, fonts_.small, chip_labels_[i], cx, cy, chip_widths_[i], chips_h(), active, focus,
						theme::BASE_100);
#if !defined(STREMIO_PS4)
				ui::mouse_target(PROVIDER_MOUSE_CHIP_BASE + i, cx, cy, chip_widths_[i], chips_h());
#endif
				cx += chip_widths_[i] + gap;
			}
		}
	}

	if (!error_.empty() && libraries_.empty()) {
		r.text(fonts_.body, fonts_.body.ellipsize(error_, w), x, content_top() + S(40), theme::ERROR);
		const std::vector<ui::Hint> hints = { { "\xE2\x96\xB3", auth_error_ ? "Sign in again" : "Retry" },
			{ standalone_ ? "\xE2\x97\x8B" : "\xE2\x97\x8B", standalone_ ? "Back" : "Rail" } };
#if defined(STREMIO_PS4)
		ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
#else
		ui::pc_hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46), ui::MOUSE_HINTS, hint_hover_);
#endif
		toast_.draw(r, fonts_.body, W / 2, theme::canvas_h() - S(120));
		if (!standalone_) bar_.draw(r, fonts_);
		return;
	}

	if (view_ == HOME) {
		const float content_w = w;
		const Shelf shelf = shelf_metrics(content_w);
		const float card_w = shelf.card_w;
		const float card_h = shelf.card_h;
		for (int ri = 0; ri < (int)rows_.size(); ri++) {
			HomeRow &row = rows_[ri];
			const float y = content_top() + ri * shelf.pitch - rows_scroll_;
			// Without a scissor, only a shelf that sits entirely inside the band
			// is drawn; the two-row scroll window guarantees the focused one does.
			if (y < content_top() - S(4) || y + shelf.pitch > shelf_bottom() + S(4)) continue;
			r.rounded_rect(x - S(14), y + S(4), S(3), S(20), S(1.5f), theme::PRIMARY);
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(row.title, content_w - S(30)), x, y + S(24),
					theme::BASE_CONTENT);
			if (row.cards.empty()) {
				r.text(fonts_.small, fonts_.small.ellipsize(row.status, content_w), x, y + home_title_h() + S(28),
						row.error ? theme::ERROR : theme::BASE_CONTENT_MUTED);
			} else {
				const float cards_y = y + home_title_h() + S(8);
				for (int pass = 0; pass < 2; pass++) {
					for (int i = 0; i < (int)row.cards.size(); i++) {
						if ((pass == 0) == (row.cards[i].focus > 0.5f)) continue;
						const float cx = x + i * (card_w + home_gap()) - row.scroll;
						// The renderer has no scissor, so a card that would cross
						// either content edge is not drawn at all.
						if (cx < x - S(2) || cx + card_w > tabs::content_right() + S(2)) continue;
						draw_poster(r, fonts_, row.cards[i], cx, cards_y, card_w, card_h, true);
#if !defined(STREMIO_PS4)
						ui::mouse_target(PROVIDER_MOUSE_HOME_BASE + ri * 1000 + i, cx, cards_y, card_w, card_h);
#endif
					}
				}
			}
		}
	} else {
		if (!error_.empty()) {
			r.text(fonts_.body, fonts_.body.ellipsize(error_, w), x, content_top() + S(40), theme::ERROR);
		} else if (!status_.empty()) {
			r.text(fonts_.body, status_, x, content_top() + S(40), theme::BASE_CONTENT_MUTED);
		} else if (cards_.empty()) {
			r.text(fonts_.body, "This library is empty.", x, content_top() + S(40), theme::BASE_CONTENT_MUTED);
		}
		for (int pass = 0; pass < 2; pass++) {
			for (int i = 0; i < (int)cards_.size(); i++) {
				if ((pass == 0) == (cards_[i].focus > 0.5f)) continue;
				const float px = x + (i % columns()) * (card_w() + gap());
				const float py = content_top() + (i / columns()) * pitch() - scroll_;
				if (py > view_bottom() || py + cell_h() < content_top()) continue;
				if (px + card_w() > tabs::content_right() + S(2)) continue;
				draw_poster(r, fonts_, cards_[i], px, py, card_w(), card_h());
#if !defined(STREMIO_PS4)
				ui::mouse_target(PROVIDER_MOUSE_GRID_BASE + i, px, py, card_w(), card_h());
#endif
			}
		}
	}

	// Footer hints: the library keys are L1/R1 on both views; Options is the
	// way from a shelf to the full library grid.
	std::vector<ui::Hint> hints = { { "\xC3\x97", "Open" } };
	if (view_ == HOME) {
		if (row_ >= 0 && row_ < (int)rows_.size() && !rows_[row_].library_id.empty()) {
			hints.push_back({ "Options", "All titles" });
		}
		hints.push_back({ "\xE2\x96\xB3", "Actions" });
		hints.push_back({ "\xE2\x96\xA1", "Refresh" });
	} else {
		hints.push_back({ "\xE2\x96\xB3", auth_error_ ? "Sign in again" : "Actions" });
		hints.push_back({ "\xE2\x96\xA1", "Home" });
	}
	if (libraries_.size() > 1) hints.push_back({ "L1/R1", "Library" });
	hints.push_back({ "\xE2\x97\x8B", standalone_ ? "Back" : "Rail" });
#if defined(STREMIO_PS4)
	ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
#else
	ui::pc_hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46), ui::MOUSE_HINTS, hint_hover_);
#endif
	toast_.draw(r, fonts_.body, W / 2, theme::canvas_h() - S(120));
	if (!standalone_) bar_.draw(r, fonts_);
	card_menu_.draw(r, fonts_);
}
