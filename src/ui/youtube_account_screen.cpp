#include "youtube_account_screen.h"
#include "../core/profile_controls.h"
#include "../core/access_policy.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "card.h"
#include "keyboard_screen.h"
#include "qr_code.h"
#include "search_screen.h"
#include "theme.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace youtube_account;
using theme::S;

YouTubeAccountScreen::YouTubeAccountScreen(Fonts &fonts, Navigator &nav, bool standalone)
    : fonts_(fonts), nav_(nav), profile_(profile_controls::current().profile_id),
      client_(configured_client()), standalone_(standalone) {
    if (!account_permitted()) { status_ = "Guest search only for this profile."; return; }
    token_ = session(profile_);
    if (!token_.access.empty()) load();
    else status_ = "Cross: sign in with Google and scan the QR code.";
#ifdef STREMIO_DEV
    if (std::getenv("STREMIO_PS4_FAKE_YOUTUBE_ACCOUNT")) {
        token_.access = "dev";
        token_.expires_at = platform::unix_time() + 3600;
        list_ = List::PlaylistItems;
        collection_title_ = "Prism QA playlist";
        page_.items = {{"dQw4w9WgXcQ", "QA video one"}, {"aqz-KE-bpKQ", "QA video two"}};
        busy_ = false;
        status_ = "Read-only account data; no playback tokens are shared.";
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
    status_ = "Requesting Google's device code...";
    std::weak_ptr<int> guard = alive_;
    start(client_, [this, guard](bool ok, Code code, std::string message) {
        if (guard.expired() || !account_permitted()) return;
        busy_ = false;
        if (!ok) { fail(message); return; }
        code_ = std::move(code);
        interval_ = code_.interval;
        expires_ = platform::now() + code_.expires;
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
    if (now >= expires_) { fail("Device code expired. Press Cross to request a new one."); return; }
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
            code_ = {};
            qr_text_.clear(); qr_modules_.clear(); qr_size_ = 0;
            load();
        } else if (result == Poll::Pending || result == Poll::SlowDown || result == Poll::Retry) {
            if (result != Poll::Pending) interval_ = interval_ + 5;
            next_poll_ = platform::now() + interval_;
        } else {
            fail(result == Poll::Denied ? "Google authorization was declined." :
                 result == Poll::Expired ? "Device code expired. Press Cross to retry." : "Google sign-in failed.");
        }
    });
}
void YouTubeAccountScreen::load(std::string cursor) {
    if (!account_permitted() || busy_) return;
    if (token_.access.empty()) return;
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
        if (busy_ || !code_.device.empty()) {
            alive_ = std::make_shared<int>(0); code_ = {}; busy_ = false;
            status_ = "Request cancelled."; return;
        }
        if (!token_.access.empty() && list_ == List::PlaylistItems) { switch_list(List::Playlists); return; }
        if (!token_.access.empty() && list_ == List::ChannelUploads) { switch_list(List::Subscriptions); return; }
        if (standalone_) nav_.pop(); else rail_focus_ = true;
        return;
    }
    if (pressed & platform::BUTTON_LEFT) {
        if (!busy_ && !page_.previous.empty()) { load(page_.previous); return; }
        if (!standalone_) rail_focus_ = true;
        return;
    }
    if (busy_ || !code_.device.empty()) return;
    if (pressed & platform::BUTTON_SQUARE) { guest_search(); return; }
    if (token_.access.empty()) {
        if (pressed & platform::BUTTON_OPTIONS) { ask_client_id(); return; }
        if (pressed & platform::BUTTON_ACCEPT) {
            if (account_permitted()) begin_setup(); else guest_search();
        }
        return;
    }
    if (pressed & platform::BUTTON_TRIANGLE) {
        unlink(profile_); token_ = {}; page_ = {};
        qr_text_.clear(); qr_modules_.clear(); qr_size_ = 0;
        list_ = List::Subscriptions; playlist_.clear(); collection_title_.clear();
        status_ = "Signed out locally; Google revocation requested."; return;
    }
    if (pressed & platform::BUTTON_L1) { switch_list(List::Subscriptions); return; }
    if (pressed & platform::BUTTON_R1) { switch_list(List::Playlists); return; }
    if (pressed & platform::BUTTON_OPTIONS) { switch_list(List::Channel); return; }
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
    r.rect(0, 0, 1920, 1080, theme::BASE_100);
    r.text(fonts_.page_header, "YouTube", x, S(112), theme::BASE_CONTENT);
    auto line = [&](const std::string &text, float y) {
        r.text(fonts_.small, fonts_.small.ellipsize(text, room), x, S(y), theme::BASE_CONTENT_MUTED);
    };
    auto line_at = [&](const std::string &text, float y) {
        r.text(fonts_.small, fonts_.small.ellipsize(text, room), x, y, theme::BASE_CONTENT_MUTED);
    };
    const float status_y = 1080 - S(170);
    const float footer_y = 1080 - S(100);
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
        r.text(fonts_.small, fonts_.small.ellipsize("Scan the QR code or open https://www.google.com/device", text_room), x, S(216), theme::BASE_CONTENT_MUTED);
        r.text(fonts_.page_header, code_.user, x, S(340), theme::PRIMARY);
        r.text(fonts_.small, "Expires in " + std::to_string(std::max(0, (int)(expires_ - platform::now()))) + " seconds", x, S(408), theme::BASE_CONTENT_MUTED);
    } else if (account_permitted() && !token_.access.empty()) {
        line("Signed in  |  L1 Subscriptions    R1 Playlists    Options My channel", 156);
        const char *title = list_ == List::Subscriptions ? "Subscriptions" :
            list_ == List::Playlists ? "Playlists" : list_ == List::Channel ? "Your channel" :
            list_ == List::ChannelUploads ? "Channel uploads" : "Playlist videos";
        r.text(fonts_.section, fonts_.section.ellipsize(collection_title_.empty() ? title : collection_title_, room), x, S(200), theme::BASE_CONTENT);
        const float list_top = S(225), row_step = S(74);
        const int total = (int)page_.items.size();
        const int max_rows = std::clamp((int)((status_y - S(60) - list_top) / row_step), 1, 6);
        const int first = std::clamp(index_ - max_rows + 1, 0, std::max(0, total - max_rows));
        for (int i = first; i < total && i < first + max_rows; ++i) {
            const float y = list_top + (i-first)*row_step;
            r.rounded_rect(x, y, room, S(66), theme::radius_field(), i == index_ && !rail_focus_ ? theme::BASE_300 : theme::BASE_200);
            r.text(fonts_.body, fonts_.body.ellipsize(page_.items[i].title, room-S(40)), x+S(20), y+S(43), theme::BASE_CONTENT);
        }
        line_at(std::string(page_.previous.empty() ? "" : "Left Previous page    ") + (page_.next.empty() ? "" : "Right Next page"), status_y - S(28));
        line_at("Triangle Sign out    Cross Open / retry    Circle Back", footer_y);
    } else {
        r.rounded_rect(x, S(200), room, S(112), theme::radius_field(), theme::BASE_200);
        r.text(fonts_.section, "Search YouTube", x+S(24), S(248), theme::BASE_CONTENT);
        r.text(fonts_.small, "Square: search and play available public videos", x+S(24), S(287), theme::BASE_CONTENT_MUTED);
        r.rounded_rect(x, S(332), room, S(150), theme::radius_field(), theme::BASE_200);
        r.text(fonts_.section, "Link your Google account", x+S(24), S(380), theme::BASE_CONTENT);
        r.text(fonts_.small, fonts_.small.ellipsize(account_permitted() ? "Cross: show a QR code and sign in on your phone" : "Account linking unavailable on restricted profiles.", room-S(48)), x+S(24), S(419), theme::BASE_CONTENT_MUTED);
        r.text(fonts_.small, fonts_.small.ellipsize("No Google Cloud setup needed; Options can use a custom client", room-S(48)), x+S(24), S(455), theme::BASE_CONTENT_MUTED);
    }
    if (permitted()) line_at(status_, status_y);
    std::string footer = account_permitted() && token_.access.empty() ? "Cross Link account    Options Client    " : "";
    footer += standalone_ ? "Square Guest search    Circle Back" : "Square Guest search    Circle / Left Sidebar";
    line_at(footer, footer_y);
    if (!standalone_) bar_.draw(r, fonts_);
}
