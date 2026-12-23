#include "youtube_account_screen.h"
#include "../core/profile_controls.h"
#include "../core/access_policy.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "card.h"
#include "components.h"
#include "keyboard_screen.h"
#include "qr_code.h"
#include "search_screen.h"
#include "theme.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

using namespace youtube_account;
using theme::S;

namespace {
// The subscriptions grid has its own top and bottom. It stops above the status
// line, so a card never covers the words that say how many videos there are,
// and it stops below the header.
float grid_top() { return theme::S(232); }
float grid_bottom() { return theme::canvas_h() - theme::S(200); }
} // namespace

YouTubeAccountScreen::YouTubeAccountScreen(Fonts &fonts, Navigator &nav, bool standalone)
    : fonts_(fonts), nav_(nav), profile_(profile_controls::current().profile_id),
      client_(configured_client()), standalone_(standalone) {
    if (!account_permitted()) { status_ = "Guest search only for this profile."; return; }
    token_ = session(profile_);
    if (!token_.access.empty()) load();
#if defined(STREMIO_PS4)
    else status_ = "Cross: sign in with Google and scan the QR code.";
#else
    else status_ = "Sign in with Google and scan the QR code.";
#endif
#ifdef STREMIO_DEV
    // Test hook: start asking Google for a device code as the page opens, so a
    // hands-off run shows the real code without a click.
    if (std::getenv("PRISM_YOUTUBE_LINK")) begin_setup();
    if (std::getenv("STREMIO_PS4_FAKE_YOUTUBE_ACCOUNT")) {
        token_.access = "dev";
        token_.expires_at = platform::unix_time() + 3600;
        list_ = List::Subscriptions;
        // A fixed set of cards, so the subscriptions grid can be looked at
        // without an account. Titles say QA: they are not real videos.
        for (int i = 1; i <= 12; i++) {
            Card card;
            card.title = "QA subscription video " + std::to_string(i);
            card.subtitle = "QA channel";
            card.type = "video";
            card.meta_id = "youtube:QA" + std::to_string(i);
            feed_cards_.push_back(std::move(card));
        }
        busy_ = false;
        status_ = "12 videos from your subscriptions.";
    }
    if (const char *fake = std::getenv("STREMIO_PS4_FAKE_YOUTUBE_CODE"); fake && *fake) {
        code_.device = "dev";
        code_.user = fake;
        expires_ = platform::now() + 600;
        interval_ = 600;
        next_poll_ = platform::now() + 600;
        build_qr();
        status_ = "Waiting for approval on your phone.";
    }
#endif
}
bool YouTubeAccountScreen::permitted() const {
    const auto &rules = profile_controls::current();
    return rules.profile_id == profile_ && access_policy::youtube_visible(rules);
}
bool YouTubeAccountScreen::account_permitted() const {
    return permitted() && !profile_.empty() && access_policy::youtube_account_allowed(profile_controls::current());
}
void YouTubeAccountScreen::fail(const std::string &message) {
    busy_ = false;
    failed_ = true;
    code_ = {};
    qr_text_.clear();
    qr_modules_.clear();
    qr_size_ = 0;
    status_ = message;
}
void YouTubeAccountScreen::begin_setup() {
    if (!account_permitted()) return;
    if (client_.configured()) { start_link(); return; }
    ask_client_id();
}
void YouTubeAccountScreen::ask_client_id() {
    std::weak_ptr<int> guard = alive_;
    nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "YouTube OAuth client",
        "Optional: a TV OAuth client ID to replace the built-in one.", std::string(), false,
        [this, guard](bool accepted, const std::string &text) {
            if (!accepted || guard.expired()) return;
            if (text.empty()) { fail("Enter the OAuth client ID."); return; }
            ask_client_secret(text);
        }));
}
void YouTubeAccountScreen::ask_client_secret(std::string id) {
    std::weak_ptr<int> guard = alive_;
    nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "YouTube OAuth secret",
        "Paste the client secret for this OAuth client.", std::string(), true,
        [this, guard, id = std::move(id)](bool accepted, const std::string &text) {
            if (!accepted || guard.expired()) return;
            Client client{id, text};
            std::string error;
            if (!save_client(client, error)) { fail(error); return; }
            client_ = std::move(client);
            status_ = "OAuth client saved. Requesting Google's device code...";
            start_link();
        }));
}
void YouTubeAccountScreen::start_link() {
    if (!account_permitted() || !client_.configured() || busy_) return;
    busy_ = true;
    failed_ = false;
    status_ = "Requesting Google's device code...";
    std::weak_ptr<int> guard = alive_;
    start(client_, [this, guard](bool ok, Code code, std::string message) {
        if (guard.expired() || !account_permitted()) return;
        busy_ = false;
        if (!ok) { fail(message); return; }
        code_ = std::move(code);
        failed_ = false;
        interval_ = code_.interval;
        expires_ = platform::now() + code_.expires;
#if defined(STREMIO_DEV)
        // Developer tools only: a test can shorten the code's life so the expiry
        // words can be seen in one sitting. A release build never reads this.
        if (const char *ttl = getenv("PRISM_DEVICE_CODE_TTL")) {
            const double seconds = atof(ttl);
            if (seconds > 0) expires_ = platform::now() + seconds;
        }
#endif
        next_poll_ = platform::now() + interval_;
        build_qr();
        status_ = "Waiting for approval on your phone.";
    });
}
void YouTubeAccountScreen::build_qr() {
    const std::string text = "https://www.google.com/device?user_code=" + urls::encode_unreserved(code_.user);
    if (text == qr_text_) return;
    qr_text_ = text;
    qr_modules_.clear();
    qr_size_ = 0;
    if (!qr_encode(text, qr_modules_, qr_size_)) qr_text_.clear();
}
void YouTubeAccountScreen::check_code() {
    if (busy_ || code_.device.empty() || !account_permitted()) return;
    const double now = platform::now();
    if (now >= expires_) {
        code_expired_ = true;
        fail("That code has run out. Press Enter for a new code.");
        return;
    }
    if (now < next_poll_) return;
    busy_ = true;
    std::weak_ptr<int> guard = alive_;
    poll(client_, code_, [this, guard](Poll result, Token token) {
        if (guard.expired() || !account_permitted()) return;
        busy_ = false;
        if (result == Poll::Authorized) {
            if (platform::now() >= expires_) { fail("Device code expired. Try again."); return; }
            token_ = std::move(token);
            remember(profile_, token_);
            failed_ = false;
            code_ = {};
            qr_text_.clear(); qr_modules_.clear(); qr_size_ = 0;
            status_ = "Signed in to YouTube. Loading your subscriptions...";
            load();
        } else if (result == Poll::Pending || result == Poll::SlowDown || result == Poll::Retry) {
            if (result != Poll::Pending) interval_ = interval_ + 5;
            next_poll_ = platform::now() + interval_;
        } else {
#if defined(STREMIO_PS4)
            fail(result == Poll::Denied ? "Google authorization was declined." :
                 result == Poll::Expired ? "Device code expired. Press " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " to retry." : "Google sign-in failed.");
#else
            fail(result == Poll::Denied
                             ? std::string("Google authorization was declined.")
                             : result == Poll::Expired
                             ? "Device code expired. Press " + std::string(ui::prompt_name(ui::Prompt::Accept)) +
                             " to retry."
                             : std::string("Google sign-in failed."));
#endif
        }
    });
}
void YouTubeAccountScreen::load(std::string cursor) {
    if (!account_permitted() || busy_) return;
    if (token_.access.empty()) return;
    // Subscriptions are videos, shown as cards; the other lists stay rows.
    if (list_ == List::Subscriptions) { load_feed(); return; }
    if (token_.expires_at <= platform::unix_time() + 30) {
        busy_ = true;
        status_ = "Refreshing account session...";
        std::weak_ptr<int> guard = alive_;
        refresh(client_, token_, [this, guard, cursor](Poll result, Token token) {
            if (guard.expired() || !account_permitted()) return;
            busy_ = false;
            if (result != Poll::Authorized) {
                if (result != Poll::Retry) { unlink(profile_); token_ = {}; page_ = {}; }
                fail("Cannot refresh account. Retry or unlink and sign in again."); return;
            }
            token_ = std::move(token);
            remember(profile_, token_);
            request_page(cursor);
        });
    } else request_page(cursor);
}
void YouTubeAccountScreen::request_page(std::string cursor) {
    busy_ = true;
    page_ = {};
    index_ = 0;
    status_ = "Loading your account...";
    std::weak_ptr<int> guard = alive_;
    list(token_, list_, cursor, playlist_, [this, guard](bool ok, Page page, std::string message) {
        if (guard.expired() || !account_permitted()) return;
        busy_ = false;
        if (!ok) { fail(message); return; }
        page_ = std::move(page);
        status_ = page_.items.empty() ? "No items on this page." : "Read-only account data; no playback tokens are shared.";
    });
}
// Home's poster geometry, computed from the room that is left. A resize needs
// no refresh: the columns, the card size and the pitch follow the window.
float YouTubeAccountScreen::feed_left() const {
    return standalone_ ? S(160) : tabs::content_left();
}
float YouTubeAccountScreen::feed_room() const {
    return tabs::content_right() - feed_left();
}
int YouTubeAccountScreen::feed_columns() const {
    const float gap = S(18), target = S(200);
    return std::clamp((int)std::lround((feed_room() + gap) / (target + gap)), 2, 8);
}
float YouTubeAccountScreen::feed_card_w() const {
    const float gap = S(18);
    return (feed_room() - (feed_columns() - 1) * gap) / feed_columns();
}
float YouTubeAccountScreen::feed_card_h() const { return feed_card_w() * 1.5f; }
float YouTubeAccountScreen::feed_pitch() const { return feed_card_h() + poster_tile_caption_h() + S(22); }

void YouTubeAccountScreen::load_feed() {
    if (!account_permitted() || feed_busy_) return;
    if (token_.access.empty()) return;
    if (token_.expires_at <= platform::unix_time() + 30) {
        feed_busy_ = true;
        status_ = "Refreshing account session\xE2\x80\xA6";
        std::weak_ptr<int> guard = alive_;
        refresh(client_, token_, [this, guard](Poll result, Token token) {
            if (guard.expired() || !account_permitted()) return;
            feed_busy_ = false;
            if (result != Poll::Authorized) {
                if (result != Poll::Retry) { unlink(profile_); token_ = {}; feed_cards_.clear(); }
                fail("Cannot refresh account. Retry or sign out and sign in again.");
                return;
            }
            token_ = std::move(token);
            remember(profile_, token_);
            load_feed();
        });
        return;
    }
    feed_busy_ = true;
    failed_ = false;
    feed_status_ = "Loading your subscriptions\xE2\x80\xA6";
    std::weak_ptr<int> guard = alive_;
    feed(token_, 60, [this, guard](bool ok, std::vector<youtube_account::Video> &videos, const std::string &message) {
        if (guard.expired() || !account_permitted()) return;
        feed_busy_ = false;
        feed_cards_.clear();
        feed_status_.clear();
        if (!ok) { fail(message); return; }
        for (const youtube_account::Video &video : videos) {
            Card card;
            card.title = video.title;
            card.subtitle = video.channel;
            card.type = "video";
            card.meta_id = "youtube:" + video.id;
            if (!video.thumbnail.empty()) card.images.push_back(video.thumbnail);
            CardSource source;
            source.provider_id = "youtube";
            source.item_id = video.id;
            source.label = "YouTube";
            source.type = "video";
            card.sources.push_back(std::move(source));
            feed_cards_.push_back(std::move(card));
        }
        index_ = 0;
        feed_scroll_ = 0;
        status_ = feed_cards_.empty() ? std::string("No videos in your subscriptions yet.")
            : std::to_string(feed_cards_.size()) + (feed_cards_.size() == 1 ? " video" : " videos") + " from your subscriptions.";
    });
}

void YouTubeAccountScreen::open_video(int index) {
    if (index < 0 || index >= (int)feed_cards_.size()) return;
    // The card opens its own details page; the shared resolver plays it.
    open_details(feed_cards_[(size_t)index], fonts_, nav_);
}

void YouTubeAccountScreen::guest_search() {
    if (permitted()) nav_.push(std::make_unique<SearchScreen>(fonts_, nav_, true));
}
void YouTubeAccountScreen::switch_list(List next) {
    list_ = next;
    playlist_.clear(); collection_title_.clear();
    load();
}
void YouTubeAccountScreen::update(double dt, uint32_t pressed) {
    if (!standalone_) bar_.update(dt, rail_focus_);
    if (!permitted()) {
        token_ = {}; page_ = {}; code_ = {}; alive_ = std::make_shared<int>(0); busy_ = false;
        if (standalone_) nav_.pop();
        else { rail_focus_ = true; bar_.handle_focused(pressed, fonts_, nav_); }
        return;
    }
    if (!account_permitted() && (!token_.access.empty() || !code_.device.empty() || busy_)) {
        token_ = {}; code_ = {}; page_ = {}; alive_ = std::make_shared<int>(0); busy_ = false;
        status_ = "Guest search only for this profile.";
    }
    if (!code_.device.empty()) check_code();
    if (rail_focus_) {
        if (pressed & platform::BUTTON_RIGHT) rail_focus_ = false;
        else bar_.handle_focused(pressed, fonts_, nav_);
        return;
    }
    if (pressed & platform::BUTTON_BACK) {
        // A pending code must never hold the page shut: cancel it and leave.
        if (busy_ || !code_.device.empty()) {
            alive_ = std::make_shared<int>(0); code_ = {}; busy_ = false;
            status_ = "Request cancelled.";
        }
        if (!token_.access.empty() && list_ == List::PlaylistItems) { switch_list(List::Playlists); return; }
        if (!token_.access.empty() && list_ == List::ChannelUploads) { switch_list(List::Subscriptions); return; }
        nav_.pop();
        return;
    }
    if (pressed & platform::BUTTON_LEFT) {
        if (!busy_ && !page_.previous.empty()) { load(page_.previous); return; }
        if (!standalone_) rail_focus_ = true;
        return;
    }
    if (busy_ || !code_.device.empty()) return;
    if (list_ == List::Subscriptions && !token_.access.empty()) {
        // The grid follows the selection every frame, so a resize keeps the
        // focused card in view without another request.
        const int cols = std::max(1, feed_columns());
        for (int i = 0; i < (int)feed_cards_.size(); i++)
            feed_cards_[(size_t)i].focus = ui::approach(feed_cards_[(size_t)i].focus, i == index_ ? 1.0f : 0.0f, dt);
        feed_scroll_ = ui::follow(feed_scroll_, (index_ / cols) * feed_pitch(),
            feed_card_h() + poster_tile_caption_h(), grid_bottom() - grid_top(), dt);
    }
    if (pressed & platform::BUTTON_SQUARE) { guest_search(); return; }
    if (token_.access.empty()) {
        if (pressed & platform::BUTTON_OPTIONS) { ask_client_id(); return; }
        if (pressed & platform::BUTTON_ACCEPT) {
            if (account_permitted()) begin_setup(); else guest_search();
        }
        return;
    }
    if (pressed & platform::BUTTON_TRIANGLE) {
        unlink(profile_); token_ = {}; page_ = {}; feed_cards_.clear(); feed_scroll_ = 0;
        qr_text_.clear(); qr_modules_.clear(); qr_size_ = 0;
        list_ = List::Subscriptions; playlist_.clear(); collection_title_.clear();
        status_ = "Signed out locally; Google revocation requested."; return;
    }
    if (pressed & platform::BUTTON_L1) { switch_list(List::Subscriptions); return; }
    if (pressed & platform::BUTTON_R1) { switch_list(List::Playlists); return; }
    if (pressed & platform::BUTTON_OPTIONS) { switch_list(List::Channel); return; }
    if (list_ == List::Subscriptions) {
        // Cards: left and right step one card, up and down step one row.
        const int count = (int)feed_cards_.size();
        const int cols = std::max(1, feed_columns());
        if (pressed & platform::BUTTON_LEFT) index_ = std::max(0, index_ - 1);
        if (pressed & platform::BUTTON_RIGHT) index_ = std::min(std::max(0, count - 1), index_ + 1);
        if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - cols);
        if (pressed & platform::BUTTON_DOWN) index_ = std::min(std::max(0, count - 1), index_ + cols);
        if ((pressed & platform::BUTTON_ACCEPT) && !feed_busy_) {
            if (count > 0) open_video(index_); else load_feed();
        }
        return;
    }
    if (pressed & platform::BUTTON_DOWN) index_ = std::min(index_+1, std::max(0, (int)page_.items.size()-1));
    if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_-1);
    if (pressed & platform::BUTTON_RIGHT && !page_.next.empty()) { load(page_.next); return; }
    if (pressed & platform::BUTTON_ACCEPT) {
        if (!page_.items.empty()) {
            const Entry &selected = page_.items[index_];
            if (list_ == List::Playlists || list_ == List::Subscriptions || list_ == List::Channel) {
                playlist_ = selected.id; collection_title_ = selected.title;
                list_ = list_ == List::Playlists ? List::PlaylistItems : List::ChannelUploads;
                load(); return;
            }
            Card card;
            card.title = selected.title;
            card.type = "video";
            card.meta_id = "youtube:" + selected.id;
            CardSource source;
            source.provider_id = "youtube";
            source.item_id = selected.id;
            source.label = "YouTube";
            source.type = "video";
            card.sources.push_back(std::move(source));
            open_details(card, fonts_, nav_);
            return;
        }
        load();
    }
}
void YouTubeAccountScreen::draw(Renderer &r) {
    const float x = standalone_ ? S(160) : tabs::content_left();
    const float room = tabs::content_right() - x;
    r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
    r.text(fonts_.page_header, "YouTube", x, S(112), theme::BASE_CONTENT);
    auto line = [&](const std::string &text, float y) {
        r.text(fonts_.small, fonts_.small.ellipsize(text, room), x, S(y), theme::BASE_CONTENT_MUTED);
    };
    auto line_at = [&](const std::string &text, float y) {
        r.text(fonts_.small, fonts_.small.ellipsize(text, room), x, y, theme::BASE_CONTENT_MUTED);
    };
    // A hint chip is a key glyph and its words. The old footer put all of them in
    // one string with fixed spaces, so on a small window the chips ran into each
    // other and the last one was cut. Here every chip is measured first: the gap
    // shrinks when the run is too wide, and only then does it wrap to a second
    // row above, so nothing overlaps and nothing leaves the page.
    auto hint_row = [&](const std::vector<std::pair<std::string, std::string>> &chips, float y) {
        if (chips.empty()) return y;
        float gap = S(30);
        auto chip_text = [](const std::pair<std::string, std::string> &c) {
            return c.second.empty() ? c.first : c.first + " " + c.second;
        };
        float total = 0;
        for (size_t i = 0; i < chips.size(); i++) {
            total += fonts_.small.measure(chip_text(chips[i]));
            if (i + 1 < chips.size()) total += gap;
        }
        const float room_x = std::max(S(40), room);
        if (total > room_x && chips.size() > 1) {
            // Squeeze the gaps before giving up a row: down to 8 units, never 0.
            const float text = total - gap * (chips.size() - 1);
            gap = std::max(S(8), (room_x - text) / (float)(chips.size() - 1));
        }
        float cx = x, cy = y;
        for (const auto &c : chips) {
            const std::string text = chip_text(c);
            const float w = fonts_.small.measure(text);
            if (cx > x && cx + w > x + room_x) {
                cx = x;
                cy -= S(46); // a second row above, still inside the page
            }
            r.text(fonts_.small, text, cx, cy, theme::BASE_CONTENT_MUTED);
            cx += w + gap;
        }
        return cy;
    };
    const float status_y = theme::canvas_h() - S(170);
    const float footer_y = theme::canvas_h() - S(100);
    // The same words the rest of the app uses for a key. On the console these
    // are the pad glyphs it always printed; on the PC they follow the prompt
    // style chosen in Settings, so a keyboard never reads "Cross".
#if defined(STREMIO_PS4)
    const std::string kAccept = "Cross", kBack = "Circle", kSquare = "Square";
    const std::string kOptions = "Options", kTriangle = "Triangle", kL1 = "L1", kR1 = "R1";
#else
    const std::string kAccept = ui::prompt_name(ui::Prompt::Accept);
    const std::string kBack = ui::prompt_name(ui::Prompt::Back);
    const std::string kSquare = ui::prompt_name(ui::Prompt::Square);
    const std::string kOptions = ui::prompt_name(ui::Prompt::Options);
    const std::string kTriangle = ui::prompt_name(ui::Prompt::Triangle);
    const std::string kL1 = ui::prompt_name(ui::Prompt::L1);
    const std::string kR1 = ui::prompt_name(ui::Prompt::R1);
#endif
    if (!permitted()) {
        line("YouTube is unavailable for this profile.", 216);
    } else if (account_permitted() && !code_.device.empty()) {
        float qr_px = 0;
        if (qr_size_ > 0) {
            const int total = qr_size_ + 8; // four-module quiet zone each side
            const float module = std::max(1.0f, (float)std::floor(S(300) / total));
            qr_px = module * total;
            const float qx = x + room - qr_px, qy = S(180);
            r.rect(qx, qy, qr_px, qr_px, rgb(0xFFFFFF));
            for (int row = 0; row < qr_size_; ++row)
                for (int col = 0; col < qr_size_; ++col)
                    if (qr_modules_[(size_t)row * qr_size_ + col])
                        r.rect(qx + module * (col + 4), qy + module * (row + 4), module, module, rgb(0x000000));
            r.text(fonts_.small, fonts_.small.ellipsize("Scan with your phone", qr_px), qx, qy + qr_px + S(24), theme::BASE_CONTENT_MUTED);
        }
        const float text_room = qr_px > 0 ? room - qr_px - S(40) : room;
        r.text(fonts_.small, fonts_.small.ellipsize("Open this address on your phone or another screen:", text_room), x, S(216), theme::BASE_CONTENT_MUTED);
        // The address is a full line of its own, big enough to read from a
        // chair, and it is a click target: a click opens it, a right click
        // copies it.
        const std::string address = "https://www.google.com/device";
        r.text(fonts_.card_title, fonts_.card_title.ellipsize(address, text_room), x, S(258), theme::PRIMARY);
        r.text(fonts_.small, "then enter this code:", x, S(306), theme::BASE_CONTENT_MUTED);
        // The code is the one thing he must read and type elsewhere, so it is
        // drawn at twice the header size, with the time it has left in words.
        Font big = fonts_.page_header;
        big.set_size(theme::size_page_header() * 2.2f);
        r.text(big, code_.user, x, S(392), theme::PRIMARY);
        const int left = std::max(0, (int)(expires_ - platform::now()));
        const std::string countdown = left >= 60
                ? std::to_string(left / 60) + " min " + std::to_string(left % 60) + " s left"
                : std::to_string(left) + " s left";
        r.text(fonts_.body, countdown, x, S(444), left > 60 ? theme::BASE_CONTENT_MUTED : theme::WARNING);
#if !defined(STREMIO_PS4)
        ui::mouse_target(MOUSE_URL, x, S(238), std::min(text_room, fonts_.card_title.measure(address) + S(24)), S(32));
        ui::mouse_target(MOUSE_CODE, x, S(300), std::min(text_room, S(520)), S(104));
        if (hover_ == MOUSE_URL || hover_ == MOUSE_CODE) {
            r.text(fonts_.small, "Click the address to open it  |  click the code to copy it", x, S(474),
                    theme::BASE_CONTENT_MUTED);
        }
#endif
    } else if (account_permitted() && !token_.access.empty()) {
        line("Signed in  |  " + kL1 + " Subscriptions    " + kR1 + " Playlists    " + kOptions + " My channel", 156);
        const char *title = list_ == List::Subscriptions ? "Subscriptions" :
            list_ == List::Playlists ? "Playlists" : list_ == List::Channel ? "Your channel" :
            list_ == List::ChannelUploads ? "Channel uploads" : "Playlist videos";
        r.text(fonts_.section, fonts_.section.ellipsize(collection_title_.empty() ? title : collection_title_, room), x, S(200), theme::BASE_CONTENT);
        if (list_ == List::Subscriptions) {
            // The same poster grid as Home: the column count follows the room,
            // and a resize lays the same cards out again on the next frame.
            const float card_w = feed_card_w(), card_h = feed_card_h(), gap = S(18);
            const float top = grid_top(), bottom = grid_bottom();
            const int cols = feed_columns();
            for (int i = 0; i < (int)feed_cards_.size(); i++) {
                const float cx = x + (i % cols) * (card_w + gap);
                const float cy = top + (i / cols) * feed_pitch() - feed_scroll_;
                if (cy > bottom || cy + card_h + poster_tile_caption_h() < top) continue; // off screen: don't load its art
                draw_poster(r, fonts_, feed_cards_[(size_t)i], cx, cy, card_w, card_h, true);
#if !defined(STREMIO_PS4)
                ui::mouse_target(MOUSE_ROW + i, cx, cy, card_w, card_h + poster_tile_caption_h());
#endif
            }
            // The band under the grid: the count and the hints stay readable
            // even when a row of cards scrolls past them.
            const float band_top = status_y - S(36);
            r.rect(0, band_top, theme::canvas_w(), theme::canvas_h() - band_top, theme::BASE_100);
            if (feed_cards_.empty()) {
                const std::string text = feed_status_.empty() ? status_ : feed_status_;
                r.text(fonts_.body, fonts_.body.ellipsize(text, room), x, top + S(24),
                        failed_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
            }
        } else {
        const float list_top = S(225), row_step = S(74);
        const int total = (int)page_.items.size();
        const int max_rows = std::clamp((int)((status_y - S(60) - list_top) / row_step), 1, 6);
        const int first = std::clamp(index_ - max_rows + 1, 0, std::max(0, total - max_rows));
        for (int i = first; i < total && i < first + max_rows; ++i) {
            const float y = list_top + (i-first)*row_step;
            r.rounded_rect(x, y, room, S(66), theme::radius_field(), i == index_ && !rail_focus_ ? theme::BASE_300 : theme::BASE_200);
            r.text(fonts_.body, fonts_.body.ellipsize(page_.items[i].title, room-S(40)), x+S(20), y+S(43), theme::BASE_CONTENT);
#if !defined(STREMIO_PS4)
            // A click on a row opens it, the same as Accept.
            ui::mouse_target(MOUSE_ROW + i, x, y, room, S(66));
#endif
        }
        line_at(std::string(page_.previous.empty() ? "" : "Left Previous page    ") + (page_.next.empty() ? "" : "Right Next page"), status_y - S(28));
        }
    } else {
        r.rounded_rect(x, S(200), room, S(112), theme::radius_field(), theme::BASE_200);
        r.text(fonts_.section, "Search YouTube", x+S(24), S(248), theme::BASE_CONTENT);
        r.text(fonts_.small, kSquare + ": search and play available public videos", x+S(24), S(287), theme::BASE_CONTENT_MUTED);
        r.rounded_rect(x, S(332), room, S(150), theme::radius_field(), theme::BASE_200);
        r.text(fonts_.section, "Link your Google account", x+S(24), S(380), theme::BASE_CONTENT);
        r.text(fonts_.small, fonts_.small.ellipsize(account_permitted() ? (code_expired_ ? std::string("That code ran out. ") + kAccept + " for a new one." : kAccept + ": show a QR code and sign in on your phone") : "Account linking unavailable on restricted profiles.", room-S(48)), x+S(24), S(419), theme::BASE_CONTENT_MUTED);
        r.text(fonts_.small, fonts_.small.ellipsize("No Google Cloud setup needed; " + kOptions + " for a custom client", room-S(48)), x+S(24), S(455), theme::BASE_CONTENT_MUTED);
#if !defined(STREMIO_PS4)
        // Both cards are click targets: the whole card, not just its text.
        ui::mouse_target(MOUSE_SEARCH, x, S(200), room, S(112));
        ui::mouse_target(MOUSE_LINK, x, S(332), room, S(150));
        if (hover_ == MOUSE_LINK) {
            r.rounded_rect(x, S(332), room, S(150), theme::radius_field(), theme::BASE_300.with_alpha(0.7f));
            r.text(fonts_.section, "Link your Google account", x+S(24), S(380), theme::BASE_CONTENT);
            r.text(fonts_.small, fonts_.small.ellipsize(account_permitted() ? (code_expired_ ? std::string("That code ran out. ") + kAccept + " for a new one." : kAccept + ": show a QR code and sign in on your phone") : "Account linking unavailable on restricted profiles.", room-S(48)), x+S(24), S(419), theme::BASE_CONTENT_MUTED);
        } else if (hover_ == MOUSE_SEARCH) {
            r.rounded_rect(x, S(200), room, S(112), theme::radius_field(), theme::BASE_300.with_alpha(0.7f));
            r.text(fonts_.section, "Search YouTube", x+S(24), S(248), theme::BASE_CONTENT);
            r.text(fonts_.small, kSquare + ": search and play available public videos", x+S(24), S(287), theme::BASE_CONTENT_MUTED);
        }
#endif
    }
    if (permitted()) {
        // A failure is drawn in the error colour and says what to do next, so a
        // refused or expired code is never just one quiet line at the bottom.
        const bool retry = failed_ && code_.device.empty() && !busy_;
        r.text(fonts_.small, fonts_.small.ellipsize(retry ? status_ + "  Press " + kAccept + " to try again." : status_, room),
               x, status_y, failed_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
    }
    // One hint row for the whole page: the signed-out page offers the link,
    // the signed-in page offers sign-out and open, and every page keeps the
    // guest search and Back. Two rows at one y used to draw over each other.
    std::vector<std::pair<std::string, std::string>> footer;
    if (account_permitted() && token_.access.empty()) {
        footer.push_back({kAccept, "Link account"});
        footer.push_back({kOptions, "Client"});
    } else if (account_permitted() && !token_.access.empty()) {
        footer.push_back({kTriangle, "Sign out"});
        footer.push_back({kAccept, feed_busy_ ? "Loading" : "Open / reload"});
    }
    footer.push_back({kSquare, "Guest search"});
    footer.push_back({kBack, standalone_ ? "Back" : "Back / Left Sidebar"});
    hint_row(footer, footer_y);
    if (!standalone_) bar_.draw(r, fonts_);
}

#if !defined(STREMIO_PS4)
// The PC pointer: the two cards, the rows and the hint chips are clickable, so
// signing in needs no key at all. Hover moves the screen's own selection and a
// click returns true, which the main loop turns into its Accept press.
void YouTubeAccountScreen::mouse_hover(int target) {
    hover_ = target;
    if (target >= tabs::TabBar::MOUSE_BASE) {
        // The rail is drawn here too, so it must take focus: otherwise a click
        // meant for the rail ran the page's own Accept and started a sign-in.
        rail_focus_ = true;
        bar_.mouse_hover(target - tabs::TabBar::MOUSE_BASE);
        return;
    }
    rail_focus_ = false;
    // The same ids serve the subscriptions cards and the other lists' rows.
    const int count = list_ == List::Subscriptions ? (int)feed_cards_.size() : (int)page_.items.size();
    if (target >= MOUSE_ROW && target < MOUSE_ROW + 64) {
        const int row = target - MOUSE_ROW;
        if (row >= 0 && row < count) index_ = row;
    }
}

bool YouTubeAccountScreen::mouse_click(int target) {
    if (target >= tabs::TabBar::MOUSE_BASE) {
        mouse_hover(target);
        // Open the row here, as Enter would: a click must change the page even
        // when this screen was not already treating the rail as focused.
        bar_.click_row(target - tabs::TabBar::MOUSE_BASE, fonts_, nav_);
        return false;
    }
    if (target == MOUSE_SEARCH) {
        guest_search();
        return false; // handled here, nothing for the Accept path to do
    }
    if (target == MOUSE_LINK) {
        if (account_permitted() && token_.access.empty() && code_.device.empty() && !busy_) begin_setup();
        return false;
    }
    if (target == MOUSE_URL || target == MOUSE_CODE) {
        // One click: the page in his browser, the code on the clipboard.
        if (!code_.user.empty()) platform::copy_text(code_.user);
        platform::open_url("https://www.google.com/device");
        status_ = code_.user.empty() ? std::string("Opening your browser\xE2\x80\xA6")
                                     : "Opening your browser. The code " + code_.user + " is on the clipboard.";
        return false;
    }
    const int count = list_ == List::Subscriptions ? (int)feed_cards_.size() : (int)page_.items.size();
    if (target >= MOUSE_ROW && target < MOUSE_ROW + 64) {
        const int row = target - MOUSE_ROW;
        if (row < 0 || row >= count) return false;
        index_ = row;
        return true;
    }
    return false;
}

void YouTubeAccountScreen::mouse_wheel(float delta) {
    if (delta == 0 || list_ != List::Subscriptions || feed_cards_.empty()) return;
    const int cols = std::max(1, feed_columns());
    index_ = std::clamp(index_ + (delta > 0 ? -cols : cols), 0, (int)feed_cards_.size() - 1);
}

void YouTubeAccountScreen::mouse_right_click(int target, float x, float y) {
    (void)x;
    (void)y;
    // The address and the code each copy themselves, so neither has to be
    // typed by hand on a phone.
    if (target == MOUSE_URL) {
        platform::copy_text("https://www.google.com/device");
        status_ = "Address copied: https://www.google.com/device";
    } else if (target == MOUSE_CODE && !code_.user.empty()) {
        platform::copy_text(code_.user);
        status_ = "Code copied: " + code_.user;
    }
}
#endif
