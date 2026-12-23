#include "jellyfin_quick_connect_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "theme.h"

using theme::S;

JellyfinQuickConnectScreen::JellyfinQuickConnectScreen(Fonts &fonts, Navigator &nav,
                providers::Connection connection, Done done)
        : fonts_(fonts), nav_(nav), done_(std::move(done)), connection_(std::move(connection)) {
        start();
}

void JellyfinQuickConnectScreen::start() {
        phase_ = Phase::STARTING;
        status_ = "Asking " + connection_.base_url + " for a Quick Connect code\xE2\x80\xA6";
        status_error_ = false;
        state_ = jellyfin::QuickConnect();
        polling_ = false;
        poll_timer_ = 0;
        std::weak_ptr<int> alive = alive_;
        jellyfin::quick_connect_start(connection_, [this, alive](bool ok, const jellyfin::QuickConnect &state,
                                                                                 const std::string &error) {
                if (alive.expired()) return;
                if (!ok) {
                        fail(error);
                        return;
                }
                state_ = state;
                phase_ = Phase::CODE;
                status_ = "Waiting for approval\xE2\x80\xA6";
                status_error_ = false;
        });
}

void JellyfinQuickConnectScreen::poll() {
        if (polling_ || state_.secret.empty()) return;
        polling_ = true;
        std::weak_ptr<int> alive = alive_;
        jellyfin::quick_connect_poll(connection_, state_.secret,
                        [this, alive](bool ok, const jellyfin::QuickConnect &state, const std::string &error) {
                                if (alive.expired()) return;
                                polling_ = false;
                                if (!ok) {
                                        fail(error);
                                        return;
                                }
                                state_ = state;
                                if (state_.authenticated) authenticate();
                        });
}

void JellyfinQuickConnectScreen::authenticate() {
        phase_ = Phase::CONNECTING;
        status_ = "Approved. Signing in\xE2\x80\xA6";
        status_error_ = false;
        std::weak_ptr<int> alive = alive_;
        jellyfin::quick_connect_authenticate(connection_, state_.secret,
                        [this, alive](bool ok, const jellyfin::Auth &auth, const std::string &error) {
                                if (alive.expired()) return;
                                if (!ok) {
                                        fail(error);
                                        return;
                                }
                                Done done = std::move(done_);
                                nav_.pop();
                                done(true, auth, std::string(), false);
                        });
}

void JellyfinQuickConnectScreen::fallback() {
        Done done = std::move(done_);
        nav_.pop();
        done(false, jellyfin::Auth(), std::string(), true);
}

void JellyfinQuickConnectScreen::fail(const std::string &message) {
        phase_ = Phase::ERROR;
        status_ = message;
        status_error_ = true;
        polling_ = false;
}

void JellyfinQuickConnectScreen::update(double dt, uint32_t pressed) {
#if !defined(STREMIO_PS4)
        if (queued_) {
                pressed |= queued_;
                queued_ = 0;
        }
#endif
        if (pressed & platform::BUTTON_BACK) {
                nav_.pop();
                return;
        }
        switch (phase_) {
                case Phase::STARTING:
                        break;
                case Phase::CODE:
                        if (pressed & platform::BUTTON_SQUARE) {
                                fallback();
                                return;
                        }
                        poll_timer_ += dt;
                        if (poll_timer_ >= 2.0) {
                                poll_timer_ = 0;
                                poll();
                        }
                        break;
                case Phase::ERROR:
                        if (pressed & platform::BUTTON_ACCEPT) {
                                fallback();
                                return;
                        }
                        if (pressed & platform::BUTTON_SQUARE) start();
                        break;
                case Phase::CONNECTING:
                        break;
        }
}

void JellyfinQuickConnectScreen::draw(Renderer &r) {
        const float x = S(240);
        float y = S(170);
        r.text(fonts_.page_header, "Connect Jellyfin", x, y, theme::BASE_CONTENT);
        y += S(72);

        if (phase_ == Phase::CODE) {
                r.text(fonts_.body, "On your Jellyfin server, open Settings \xE2\x86\x92 Quick Connect and enter:", x, y,
                                theme::BASE_CONTENT_MUTED);
                y += S(96);
                r.text(fonts_.page_header, state_.code.empty() ? "\xE2\x80\xA6" : state_.code, x, y, theme::BASE_CONTENT);
                y += S(88);
                r.text(fonts_.body, status_, x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
                y += S(60);
                r.text(fonts_.small, "No password is typed on the console. The code expires automatically.", x, y,
                                theme::BASE_CONTENT_MUTED);
        } else {
                r.text(fonts_.section, phase_ == Phase::ERROR ? "Quick Connect unavailable" : "Connecting\xE2\x80\xA6",
                                x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT);
                y += S(56);
                r.text(fonts_.body, status_, x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
                if (phase_ == Phase::ERROR) {
                        y += S(48);
#if defined(STREMIO_PS4)
                        r.text(fonts_.small, "Press " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " to sign in with a password instead, or " + ui::prompt_name(ui::Prompt::Square) + " to try Quick Connect again.",
                                        x, y, theme::BASE_CONTENT_MUTED);
#else
                        r.text(fonts_.small, "Press " + ui::prompt_name(ui::Prompt::Accept) +
                                        " to sign in with a password instead, or " + ui::prompt_name(ui::Prompt::Square) +
                                        " to try Quick Connect again.", x, y, theme::BASE_CONTENT_MUTED);
#endif
                }
        }

#if defined(STREMIO_PS4)
        std::vector<ui::Hint> hints;
        switch (phase_) {
                case Phase::CODE:
                        hints = { { "\xE2\x96\xA1", "Password instead" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                case Phase::ERROR:
                        hints = { { "\xC3\x97", "Password instead" }, { "\xE2\x96\xA1", "Retry" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                default:
                        hints = { { "\xE2\x97\x8B", "Back" } };
                        break;
        }
        ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
#else
        std::vector<ui::Hint> hints;
        hint_keys_.clear();
        auto add = [&](ui::Prompt prompt, const char *label, uint32_t button) {
                hints.push_back(ui::Hint(prompt, label));
                hint_keys_.push_back(button);
        };
        switch (phase_) {
                case Phase::CODE:
                        add(ui::Prompt::Square, "Password instead", platform::BUTTON_SQUARE);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                case Phase::ERROR:
                        add(ui::Prompt::Accept, "Password instead", platform::BUTTON_ACCEPT);
                        add(ui::Prompt::Square, "Retry", platform::BUTTON_SQUARE);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                default:
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
        }
        ui::hint_buttons(r, fonts_.small, hints, x, theme::canvas_h() - S(46), ui::MOUSE_HINTS, hint_hover_);
#endif
}

#if !defined(STREMIO_PS4)
void JellyfinQuickConnectScreen::mouse_hover(int target) {
        hint_hover_ = target >= ui::MOUSE_HINTS ? target - ui::MOUSE_HINTS : -1;
}

bool JellyfinQuickConnectScreen::mouse_click(int target) {
        const int index = target - ui::MOUSE_HINTS;
        if (index < 0 || index >= (int)hint_keys_.size()) return false;
        queued_ = hint_keys_[index];
        return false;
}
#endif
