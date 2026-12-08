#include "youtube_account_screen.h"
#include "../core/profile_controls.h"
#include "../core/access_policy.h"
#include "../platform/platform.h"
#include "search_screen.h"
#include "theme.h"
#include <algorithm>

using namespace youtube_account;
using theme::S;

YouTubeAccountScreen::YouTubeAccountScreen(Fonts &fonts, Navigator &nav)
    : fonts_(fonts), nav_(nav), profile_(profile_controls::current().profile_id),
      client_(configured_client()) {
    if (!permitted()) { status_ = "Account browsing is disabled for restricted profiles."; return; }
    token_ = session(profile_);
    if (!token_.access.empty()) load();
    else status_ = client_.configured() ? "Cross: link your Google account (read-only)." :
        "Google account linking needs a Prism OAuth client configured by its developer.";
}
bool YouTubeAccountScreen::permitted() const {
    const auto &rules = profile_controls::current();
    return !profile_.empty() && rules.profile_id == profile_ && rules.youtube_enabled && !rules.age_limit;
}
void YouTubeAccountScreen::fail(const std::string &message) {
    busy_ = false;
    code_ = {};
    status_ = message;
}
void YouTubeAccountScreen::start_link() {
    if (!permitted() || !client_.configured() || busy_) return;
    busy_ = true;
    status_ = "Requesting Google's device code...";
    std::weak_ptr<int> guard = alive_;
    start(client_, [this, guard](bool ok, Code code, std::string message) {
        if (guard.expired() || !permitted()) return;
        busy_ = false;
        if (!ok) { fail(message); return; }
        code_ = std::move(code);
        interval_ = code_.interval;
        expires_ = platform::now() + code_.expires;
        next_poll_ = platform::now() + interval_;
        status_ = "Waiting for approval on your phone.";
    });
}
void YouTubeAccountScreen::check_code() {
    if (busy_ || code_.device.empty() || !permitted()) return;
    const double now = platform::now();
    if (now >= expires_) { fail("Device code expired. Press Cross to request a new one."); return; }
    if (now < next_poll_) return;
    busy_ = true;
    std::weak_ptr<int> guard = alive_;
    poll(client_, code_, [this, guard](Poll result, Token token) {
        if (guard.expired() || !permitted()) return;
        busy_ = false;
        if (result == Poll::Authorized) {
            if (platform::now() >= expires_) { fail("Device code expired. Try again."); return; }
            token_ = std::move(token);
            remember(profile_, token_);
            code_ = {};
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
    if (!permitted() || busy_) return;
    if (token_.access.empty()) return;
    if (token_.expires_at <= platform::unix_time() + 30) {
        busy_ = true;
        status_ = "Refreshing account session...";
        std::weak_ptr<int> guard = alive_;
        refresh(client_, token_, [this, guard, cursor](Poll result, Token token) {
            if (guard.expired() || !permitted()) return;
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
        if (guard.expired() || !permitted()) return;
        busy_ = false;
        if (!ok) { fail(message); return; }
        page_ = std::move(page);
        status_ = page_.items.empty() ? "No items on this page." : "Read-only account data; no playback tokens are shared.";
    });
}
void YouTubeAccountScreen::update(double, uint32_t pressed) {
    if (!permitted() || pressed & platform::BUTTON_BACK) { nav_.pop(); return; }
    if (pressed & platform::BUTTON_SQUARE && code_.device.empty() && !busy_) {
        nav_.push(std::make_unique<SearchScreen>(fonts_, nav_, true)); return;
    }
    if (!code_.device.empty()) { check_code(); return; }
    if (busy_) return;
    if (token_.access.empty()) {
        if (pressed & platform::BUTTON_ACCEPT) {
            if (client_.configured()) start_link();
            else nav_.push(std::make_unique<SearchScreen>(fonts_, nav_, true));
        }
        return;
    }
    if (pressed & platform::BUTTON_TRIANGLE) {
        unlink(profile_); token_ = {}; page_ = {};
        status_ = "Signed out locally; Google revocation requested."; return;
    }
    if (pressed & platform::BUTTON_L1) { list_ = List::Subscriptions; playlist_.clear(); load(); return; }
    if (pressed & platform::BUTTON_R1) { list_ = List::Playlists; playlist_.clear(); load(); return; }
    if (pressed & platform::BUTTON_OPTIONS) { list_ = List::Channel; playlist_.clear(); load(); return; }
    if (pressed & platform::BUTTON_DOWN) index_ = std::min(index_+1, std::max(0, (int)page_.items.size()-1));
    if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_-1);
    if (pressed & platform::BUTTON_RIGHT && !page_.next.empty()) { load(page_.next); return; }
    if (pressed & platform::BUTTON_ACCEPT) {
        if (list_ == List::Playlists && !page_.items.empty()) {
            playlist_ = page_.items[index_].id; list_ = List::PlaylistItems;
        }
        load();
    }
}
void YouTubeAccountScreen::draw(Renderer &r) {
    const float x = S(160);
    r.text(fonts_.page_header, "YouTube account", x, S(112), theme::BASE_CONTENT);
    if (!permitted()) {
        r.text(fonts_.body, "Account browsing is disabled for restricted profiles.", x, S(216), theme::BASE_CONTENT_MUTED);
        return;
    }
    if (!code_.device.empty()) {
        r.text(fonts_.body, "On your phone or PC, open https://www.google.com/device", x, S(216), theme::BASE_CONTENT);
        r.text(fonts_.page_header, code_.user, x, S(340), theme::BASE_CONTENT);
        r.text(fonts_.small, "Expires in " + std::to_string(std::max(0, (int)(expires_ - platform::now()))) + " seconds", x, S(408), theme::BASE_CONTENT_MUTED);
    } else if (!token_.access.empty()) {
        const char *title = list_ == List::Subscriptions ? "Subscriptions" :
            list_ == List::Playlists ? "Playlists" : list_ == List::Channel ? "Your channel" : "Playlist videos";
        r.text(fonts_.section, title, x, S(186), theme::BASE_CONTENT);
        const int first = std::max(0, index_-5);
        for (int i = first; i < (int)page_.items.size() && i < first+6; ++i) {
            const float y = S(225 + (i-first)*74);
            r.rounded_rect(x, y, S(1080), S(66), theme::radius_field(), i == index_ ? theme::BASE_300 : theme::BASE_200);
            r.text(fonts_.body, fonts_.body.ellipsize(page_.items[i].title, S(1030)), x+S(20), y+S(43), theme::BASE_CONTENT);
        }
        if (!page_.next.empty()) r.text(fonts_.small, "Right: next page", x, S(700), theme::BASE_CONTENT_MUTED);
    }
    r.text(fonts_.small, fonts_.small.ellipsize(status_, S(1250)), x, S(767), theme::BASE_CONTENT_MUTED);
    r.text(fonts_.small, "Square Guest search    Circle Back", x, S(825), theme::BASE_CONTENT_MUTED);
    if (!token_.access.empty()) r.text(fonts_.small, "L1 Subs    R1 Playlists    Options Channel    Triangle Sign out    Cross Refresh/open", x, S(875), theme::BASE_CONTENT_MUTED);
}
