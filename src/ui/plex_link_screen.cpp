#include "plex_link_screen.h"

#include "../core/profile_controls.h"
#include "../platform/platform.h"
#include "../providers/plex_tokens.h"
#include "components.h"
#include "keyboard_screen.h"
#include "qr_code.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

using theme::S;

PlexLinkScreen::PlexLinkScreen(Fonts &fonts, Navigator &nav, Done done)
        : fonts_(fonts), nav_(nav), done_(std::move(done)),
          device_id_(providers::new_device_id(providers::Kind::PLEX)) {}

void PlexLinkScreen::start_account() {
        phase_ = Phase::CODE;
        status_ = "Requesting a Plex sign-in code\xE2\x80\xA6";
        status_error_ = false;
        code_.clear();
        pin_id_ = 0;
        polling_ = false;
        poll_timer_ = 0;
        std::weak_ptr<int> alive = alive_;
        plex::create_account_pin(device_id_, [this, alive](bool ok, const plex::AccountPin &pin, const std::string &error) {
                if (alive.expired()) return;
                if (!ok) {
                        fail(error);
                        return;
                }
                pin_id_ = pin.id;
                code_ = pin.code;
                status_ = "Waiting for approval\xE2\x80\xA6";
                status_error_ = false;
        });
}

void PlexLinkScreen::build_qr() {
        // The QR carries exactly the code the page shows, so a scan types it.
        // No code means no QR: the link alone would ask for a code nobody can see.
        // plex.tv/link fills its code box from the `pin` parameter.
        const std::string text = code_.empty() ? std::string() : "https://plex.tv/link/?pin=" + code_;
        if (text == qr_text_) return;
        qr_text_ = text;
        qr_modules_.clear();
        qr_size_ = 0;
        if (text.empty() || !qr_encode(text, qr_modules_, qr_size_)) qr_text_.clear();
}

void PlexLinkScreen::poll() {
        if (polling_ || pin_id_ == 0 || code_.empty()) return;
        polling_ = true;
        std::weak_ptr<int> alive = alive_;
        plex::poll_account_pin(device_id_, pin_id_, code_,
                        [this, alive](bool ok, const plex::AccountPin &pin, const std::string &error) {
                                if (alive.expired()) return;
                                polling_ = false;
                                if (!ok) {
                                        status_ = error;
                                        status_error_ = true;
                                        return;
                                }
                                if (pin.token.empty()) return;
                                account_token_ = pin.token;
                                load_servers();
                        });
}

void PlexLinkScreen::load_servers() {
        phase_ = Phase::CONNECTING;
        status_ = "Finding your Plex servers\xE2\x80\xA6";
        status_error_ = false;
        std::weak_ptr<int> alive = alive_;
        plex::fetch_account_servers(account_token_, device_id_,
                        [this, alive](bool ok, std::vector<plex::AccountServer> &servers, const std::string &error) {
                                if (alive.expired()) return;
                                if (!ok) {
                                        fail(error);
                                        return;
                                }
                                servers_ = servers;
                                if (servers_.empty()) {
                                        fail("This Plex account has no server Prism can reach.");
                                        return;
                                }
                                selected_ = 0;
                                phase_ = Phase::SERVERS;
                                status_.clear();
                                status_error_ = false;
                                if (servers_.size() == 1) connect_server(0);
                        });
}

void PlexLinkScreen::connect_server(int index) {
        if (index < 0 || index >= (int)servers_.size()) return;
        const plex::AccountServer server = servers_[index];
        providers::Connection connection;
        connection.kind = providers::Kind::PLEX;
        connection.label = server.name.empty() ? "Plex" : server.name;
        connection.base_url = server.uri;
        connection.username = "Plex";
        connection.user_id = server.client_id;
        connection.token = server.token.empty() ? account_token_ : server.token;
        connection.device_id = device_id_;
        phase_ = Phase::CONNECTING;
        status_ = "Connecting to " + connection.label + "\xE2\x80\xA6";
        status_error_ = false;
        std::weak_ptr<int> alive = alive_;
        plex::validate(connection, [this, alive, connection](bool ok, const std::string &detail) {
                if (alive.expired()) return;
                if (!ok) {
                        phase_ = Phase::SERVERS;
                        status_ = detail;
                        status_error_ = true;
                        return;
                }
                // The token is kept per profile, the way the YouTube sign-in is
                // (plex_token_<profile>.json), and read back before it is used.
                // Two people on one PC can each link their own Plex account.
                providers::Connection linked = connection;
                const std::string profile = profile_controls::active_profile_id();
                if (plex::save_account_token(profile, linked.token, linked.label)) {
                        const std::string saved = plex::account_token(profile);
                        if (!saved.empty()) linked.token = saved;
                }
                done_(true, linked, detail);
                nav_.pop();
        });
}

void PlexLinkScreen::start_token_address() {
        std::weak_ptr<int> alive = alive_;
        nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Plex server address",
                        "Server address, e.g. 192.168.1.5:32400 or https://plex.example", std::string(), false,
                        [this, alive](bool accepted, const std::string &text) {
                                if (!accepted || alive.expired()) return;
                                std::string url, error;
                                if (!providers::normalize_base_url(text, providers::Kind::PLEX, url, error)) {
                                        fail(error);
                                        return;
                                }
                                token_url_ = url;
                                start_token_entry();
                        }));
}

void PlexLinkScreen::start_token_entry() {
        std::weak_ptr<int> alive = alive_;
        nav_.push(std::make_unique<TextEntryScreen>(fonts_, nav_, "Plex token",
                        "Plex Settings \xE2\x86\x92 Troubleshooting \xE2\x86\x92 X-Plex-Token. Leave empty only for a local server with authentication disabled.",
                        std::string(), true,
                        [this, alive](bool accepted, const std::string &text) {
                                if (!accepted || alive.expired()) return;
                                connect_token(token_url_, text);
                        }));
}

void PlexLinkScreen::connect_token(const std::string &url, const std::string &token) {
        providers::Connection connection;
        connection.kind = providers::Kind::PLEX;
        connection.base_url = url;
        connection.username = "Plex";
        connection.user_id = "plex";
        connection.token = token;
        connection.device_id = device_id_;
        phase_ = Phase::CONNECTING;
        status_ = "Connecting to " + url + "\xE2\x80\xA6";
        status_error_ = false;
        std::weak_ptr<int> alive = alive_;
        plex::validate(connection, [this, alive, connection](bool ok, const std::string &detail) {
                if (alive.expired()) return;
                if (!ok) {
                        phase_ = Phase::ERROR;
                        status_ = detail;
                        status_error_ = true;
                        return;
                }
                // A typed token joins the account token in the same per-profile
                // file, so a profile keeps one Plex sign-in either way.
                providers::Connection linked = connection;
                const std::string profile = profile_controls::active_profile_id();
                if (plex::save_account_token(profile, linked.token, linked.label.empty() ? std::string("Plex") : linked.label)) {
                        const std::string saved = plex::account_token(profile);
                        if (!saved.empty()) linked.token = saved;
                }
                done_(true, linked, detail);
                nav_.pop();
        });
}

void PlexLinkScreen::fail(const std::string &message) {
        phase_ = Phase::ERROR;
        status_ = message;
        status_error_ = true;
}

void PlexLinkScreen::update(double dt, uint32_t pressed) {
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
                case Phase::CHOICE:
                        if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) choice_ = 1 - choice_;
                        if (pressed & platform::BUTTON_SQUARE) start_token_address();
                        if (pressed & platform::BUTTON_ACCEPT) {
                                if (choice_ == 0) start_account();
                                else start_token_address();
                        }
                        break;
                case Phase::CODE:
                        if (pressed & platform::BUTTON_SQUARE) {
                                start_token_address();
                                break;
                        }
                        poll_timer_ += dt;
                        if (poll_timer_ >= 2.0) {
                                poll_timer_ = 0;
                                poll();
                        }
                        break;
                case Phase::SERVERS:
                        if (pressed & (platform::BUTTON_UP | platform::BUTTON_DOWN)) {
                                const int step = (pressed & platform::BUTTON_DOWN) ? 1 : -1;
                                selected_ = (selected_ + step + (int)servers_.size()) % (int)servers_.size();
                        }
                        if (pressed & platform::BUTTON_SQUARE) start_token_address();
                        if (pressed & platform::BUTTON_ACCEPT) connect_server(selected_);
                        break;
                case Phase::ERROR:
                        if (pressed & platform::BUTTON_ACCEPT) {
                                phase_ = Phase::CHOICE;
                                choice_ = 0;
                                status_.clear();
                                status_error_ = false;
                        }
                        if (pressed & platform::BUTTON_SQUARE) start_token_address();
                        break;
                case Phase::CONNECTING:
                        break;
        }
}

void PlexLinkScreen::draw_button(Renderer &r, int index, const char *title, const char *subtitle, float &y) {
        const float x = S(240), w = S(760), h = S(92);
        const bool focused = choice_ == index;
        if (focused) ui::begin_focus(r, x, y, w, h, theme::radius_field(), 1.0f, 1.02f);
        r.rounded_rect(x, y, w, h, theme::radius_field(),
                        focused ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
        r.text(fonts_.card_title, title, x + S(28), y + h / 2 + S(9), theme::BASE_CONTENT);
        r.text(fonts_.small, subtitle, x + S(28), y + h / 2 - S(20), theme::BASE_CONTENT_MUTED);
        if (focused) ui::end_focus(r, x, y, w, h, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
        // The row is a click target, so signing in needs no key on the PC.
        ui::mouse_target(MOUSE_BUTTON_BASE + index, x, y, w, h);
        if (card_hover_ == MOUSE_BUTTON_BASE + index) {
                r.rounded_rect(x, y, w, h, theme::radius_field(), theme::BASE_300.with_alpha(0.7f));
                r.text(fonts_.card_title, title, x + S(28), y + h / 2 + S(9), theme::BASE_CONTENT);
                r.text(fonts_.small, subtitle, x + S(28), y + h / 2 - S(20), theme::BASE_CONTENT_MUTED);
        }
#endif
        y += h + S(16);
}

void PlexLinkScreen::draw(Renderer &r) {
        const float x = S(240);
        float y = S(170);
        r.text(fonts_.page_header, "Connect Plex", x, y, theme::BASE_CONTENT);
        y += S(72);

        if (phase_ == Phase::CHOICE) {
                r.text(fonts_.body, "Sign in on plex.tv, or use a server token from Plex settings.",
                                x, y, theme::BASE_CONTENT_MUTED);
                y += S(70);
                draw_button(r, 0, "Sign in with Plex", "Shows a short code for plex.tv/link; no token hunting", y);
                draw_button(r, 1, "Use a server token", "For a server that is not on this Plex account", y);
        } else if (phase_ == Phase::CODE) {
                // The same code as a QR, drawn the way the YouTube screen draws its
                // own: the link opens plex.tv/link with the code already filled in.
                float qr_px = 0;
                build_qr();
                if (qr_size_ > 0) {
                        const int total = qr_size_ + 8; // four-module quiet zone each side
                        const float module = std::max(1.0f, (float)std::floor(S(300) / total));
                        qr_px = module * total;
                        const float qx = x + S(1240) - S(240) - qr_px, qy = S(170);
                        r.rect(qx, qy, qr_px, qr_px, rgb(0xFFFFFF));
                        for (int row = 0; row < qr_size_; ++row)
                                for (int col = 0; col < qr_size_; ++col)
                                        if (qr_modules_[(size_t)row * qr_size_ + col])
                                                r.rect(qx + module * (col + 4), qy + module * (row + 4), module,
                                                                module, rgb(0x000000));
                        r.text(fonts_.small, "Scan with your phone", qx, qy + qr_px + S(24),
                                        theme::BASE_CONTENT_MUTED);
                }
                r.text(fonts_.body, "Open plex.tv/link on your phone or computer and enter:", x, y,
                                theme::BASE_CONTENT_MUTED);
                y += S(96);
                // The code is the largest thing on the page: it is typed by hand.
                r.text(fonts_.subtitle, code_.empty() ? "\xE2\x80\xA6" : code_, x, y, theme::BASE_CONTENT);
                y += S(88);
                r.text(fonts_.body, status_, x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
                y += S(60);
                r.text(fonts_.small, "The code is single use and expires automatically.", x, y, theme::BASE_CONTENT_MUTED);
#if !defined(STREMIO_PS4)
                if (!code_.empty()) {
                        ui::mouse_target(MOUSE_URL, x, y - S(212), S(700), S(44));
                        ui::mouse_target(MOUSE_CODE, x, y - S(160), S(460), S(56));
                        if (hint_hover_ == MOUSE_URL || hint_hover_ == MOUSE_CODE) {
                                r.text(fonts_.small,
                                                "Click: open plex.tv/link  |  right click: copy the code", x,
                                                y + S(34), theme::BASE_CONTENT_MUTED);
                        }
                }
#endif
        } else if (phase_ == Phase::SERVERS) {
                r.text(fonts_.body, "Choose a server to add to Prism:", x, y, theme::BASE_CONTENT_MUTED);
                y += S(64);
                const float w = S(1120), h = S(92);
                for (int i = 0; i < (int)servers_.size(); i++) {
                        const bool focused = i == selected_;
                        if (focused) ui::begin_focus(r, x, y, w, h, theme::radius_field(), 1.0f, 1.02f);
                        r.rounded_rect(x, y, w, h, theme::radius_field(),
                                        focused ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
                        r.text(fonts_.card_title, servers_[i].name, x + S(28), y + h / 2 + S(9), theme::BASE_CONTENT);
                        r.text(fonts_.small, servers_[i].uri, x + S(28), y + h / 2 - S(20), theme::BASE_CONTENT_MUTED);
                        if (focused) ui::end_focus(r, x, y, w, h, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
                        // A server row takes a click, the same as Cross on it.
                        ui::mouse_target(MOUSE_SERVER_BASE + i, x, y, w, h);
                        if (card_hover_ == MOUSE_SERVER_BASE + i) {
                                r.rounded_rect(x, y, w, h, theme::radius_field(), theme::BASE_300.with_alpha(0.7f));
                                r.text(fonts_.card_title, servers_[i].name, x + S(28), y + h / 2 + S(9), theme::BASE_CONTENT);
                        }
#endif
                        y += h + S(14);
                }
                if (!status_.empty()) {
                        y += S(10);
                        r.text(fonts_.body, status_, x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
                }
        } else {
                r.text(fonts_.section, phase_ == Phase::CONNECTING ? "Connecting\xE2\x80\xA6" : "Could not connect",
                                x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT);
                y += S(56);
                r.text(fonts_.body, status_, x, y, status_error_ ? theme::ERROR : theme::BASE_CONTENT_MUTED);
                if (phase_ == Phase::ERROR) {
                        y += S(48);
#if defined(STREMIO_PS4)
                        r.text(fonts_.small, "Press " + std::string(ui::prompt_name(ui::Prompt::Accept)) + " to try the account code again, or " + ui::prompt_name(ui::Prompt::Square) + " for a token.",
                                        x, y, theme::BASE_CONTENT_MUTED);
#else
                        r.text(fonts_.small, "Press " + ui::prompt_name(ui::Prompt::Accept) +
                                        " to try the account code again, or " + ui::prompt_name(ui::Prompt::Square) +
                                        " for a token.", x, y, theme::BASE_CONTENT_MUTED);
#endif
                }
        }

#if defined(STREMIO_PS4)
        std::vector<ui::Hint> hints;
        switch (phase_) {
                case Phase::CHOICE:
                        hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Select" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                case Phase::CODE:
                        hints = { { "\xE2\x96\xA1", "Token instead" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                case Phase::SERVERS:
                        hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Connect" },
                                { "\xE2\x96\xA1", "Token" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                case Phase::ERROR:
                        hints = { { "\xC3\x97", "Retry" }, { "\xE2\x96\xA1", "Token" }, { "\xE2\x97\x8B", "Back" } };
                        break;
                case Phase::CONNECTING:
                        hints = { { "\xE2\x97\x8B", "Back" } };
                        break;
        }
        ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
#else
        // Named by the Settings prompt style and clickable with the pointer.
        std::vector<ui::Hint> hints;
        hint_keys_.clear();
        auto add = [&](ui::Prompt prompt, const char *label, uint32_t button) {
                hints.push_back(ui::Hint(prompt, label));
                hint_keys_.push_back(button);
        };
        switch (phase_) {
                case Phase::CHOICE:
                        add(ui::Prompt::LeftRight, "Choose", 0);
                        // The screen opens the choice on Accept, not on Triangle: a
                        // chip that sent Triangle only highlighted the row.
                        add(ui::Prompt::Accept, "Select", platform::BUTTON_ACCEPT);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                case Phase::CODE:
                        add(ui::Prompt::Square, "Token instead", platform::BUTTON_SQUARE);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                case Phase::SERVERS:
                        add(ui::Prompt::LeftRight, "Choose", 0);
                        add(ui::Prompt::Accept, "Connect", platform::BUTTON_ACCEPT);
                        add(ui::Prompt::Square, "Token", platform::BUTTON_SQUARE);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                case Phase::ERROR:
                        add(ui::Prompt::Accept, "Retry", platform::BUTTON_ACCEPT);
                        add(ui::Prompt::Square, "Token", platform::BUTTON_SQUARE);
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
                case Phase::CONNECTING:
                        add(ui::Prompt::Back, "Back", platform::BUTTON_BACK);
                        break;
        }
        ui::hint_buttons(r, fonts_.small, hints, x, theme::canvas_h() - S(46), ui::MOUSE_HINTS, hint_hover_);
#endif
}

#if !defined(STREMIO_PS4)
void PlexLinkScreen::mouse_hover(int target) {
        hint_hover_ = target >= ui::MOUSE_HINTS ? target - ui::MOUSE_HINTS : -1;
        card_hover_ = target;
}

void PlexLinkScreen::mouse_right_click(int target, float x, float y) {
        (void)x;
        (void)y;
        if ((target == MOUSE_URL || target == MOUSE_CODE) && !code_.empty()) {
                platform::copy_text(code_);
                status_ = "Code copied: " + code_;
                status_error_ = false;
        }
}

bool PlexLinkScreen::mouse_click(int target) {
        if (target == MOUSE_URL || target == MOUSE_CODE) {
                if (code_.empty()) return false;
                platform::copy_text(code_);
                platform::open_url("https://plex.tv/link/?pin=" + code_);
                status_ = "Opening your browser. The code " + code_ + " is on the clipboard.";
                status_error_ = false;
                return false;
        }
        if (target >= MOUSE_BUTTON_BASE && target < MOUSE_BUTTON_BASE + 2 && phase_ == Phase::CHOICE) {
                // The click chooses the row and sends Accept, which is the work
                // update() already does for this phase.
                choice_ = target - MOUSE_BUTTON_BASE;
                card_hover_ = target;
                queued_ = platform::BUTTON_ACCEPT;
                return false;
        }
        if (target >= MOUSE_SERVER_BASE && target < MOUSE_SERVER_BASE + 64 && phase_ == Phase::SERVERS) {
                const int server = target - MOUSE_SERVER_BASE;
                if (server >= (int)servers_.size()) return false;
                selected_ = server;
                card_hover_ = target;
                queued_ = platform::BUTTON_ACCEPT;
                return false;
        }
        const int index = target - ui::MOUSE_HINTS;
        if (index < 0 || index >= (int)hint_keys_.size()) return false;
        if (hint_keys_[index] == 0) return false; // "Choose" is the arrow keys
        queued_ = hint_keys_[index];
        return false;
}
#endif
