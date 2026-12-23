#include "server_discovery_screen.h"

#include "../platform/platform.h"
#include "components.h"
#include "theme.h"

#include <algorithm>

using theme::S;

ServerDiscoveryScreen::ServerDiscoveryScreen(Fonts &fonts, Navigator &nav, providers::Kind kind, Done done)
        : fonts_(fonts), nav_(nav), kind_(kind), done_(std::move(done)) {
        discovery_.start(kind_);
}

int ServerDiscoveryScreen::row_count() const {
        return (int)discovery_.servers().size() + 1; // servers + manual entry
}

void ServerDiscoveryScreen::finish(bool picked, const std::string &url, const std::string &name) {
        Done done = std::move(done_);
        nav_.pop();
        done(picked, url, name);
}

void ServerDiscoveryScreen::update(double dt, uint32_t pressed) {
#if !defined(STREMIO_PS4)
        if (queued_) {
                pressed |= queued_;
                queued_ = 0;
        }
#endif
        discovery_.poll();
        wait_ += dt;
        if (wait_ >= 4.0) discovery_.stop();
        if (pressed & platform::BUTTON_BACK) {
                nav_.pop();
                return;
        }
        if (pressed & platform::BUTTON_UP) index_ = std::max(0, index_ - 1);
        if (pressed & platform::BUTTON_DOWN) index_ = std::min(row_count() - 1, index_ + 1);
        index_ = std::clamp(index_, 0, std::max(0, row_count() - 1));
        if (pressed & platform::BUTTON_ACCEPT) {
                const auto &servers = discovery_.servers();
                if (index_ < (int)servers.size()) {
                        finish(true, servers[index_].address, servers[index_].name);
                } else {
                        finish(false, std::string(), std::string());
                }
        }
}

void ServerDiscoveryScreen::draw(Renderer &r) {
        const float x = S(240);
        float y = S(170);
        const std::string service = providers::kind_name(kind_);
        const std::string article = kind_ == providers::Kind::EMBY ? "an " : "a ";
        r.text(fonts_.page_header, "Find " + article + service + " server", x, y, theme::BASE_CONTENT);
        y += S(72);
        const auto &servers = discovery_.servers();
        if (!servers.empty()) {
                r.text(fonts_.body, "Found " + std::to_string(servers.size()) + " server(s). Choose one:", x, y,
                                theme::BASE_CONTENT_MUTED);
        } else if (discovery_.running()) {
                r.text(fonts_.body, "Searching your local network\xE2\x80\xA6", x, y, theme::BASE_CONTENT_MUTED);
        } else {
                r.text(fonts_.body, "No server answered. Enter its address instead.", x, y, theme::BASE_CONTENT_MUTED);
        }
        y += S(64);

        const float w = S(1120), h = S(92);
        for (int i = 0; i < row_count(); i++) {
                const bool focused = i == index_;
                if (focused) ui::begin_focus(r, x, y, w, h, theme::radius_field(), 1.0f, 1.02f);
                r.rounded_rect(x, y, w, h, theme::radius_field(),
                                focused ? mix(theme::BASE_200, theme::PRIMARY, 0.22f) : theme::BASE_200);
                if (i < (int)servers.size()) {
                        r.text(fonts_.card_title, servers[i].name, x + S(28), y + S(38), theme::BASE_CONTENT);
                        r.text(fonts_.small, servers[i].address, x + S(28), y + S(68), theme::BASE_CONTENT_MUTED);
                } else {
                        r.text(fonts_.card_title, "Enter address manually", x + S(28), y + S(38), theme::BASE_CONTENT);
                        r.text(fonts_.small, "For remote servers or networks where discovery is blocked", x + S(28),
                                        y + S(68), theme::BASE_CONTENT_MUTED);
                }
                if (focused) ui::end_focus(r, x, y, w, h, theme::radius_field(), 1.0f);
#if !defined(STREMIO_PS4)
                ui::mouse_target(MOUSE_ROW + i, x, y, w, h);
#endif
                y += h + S(14);
        }

        const std::vector<ui::Hint> hints = { { "\xE2\x96\xBC \xE2\x96\xB2", "Choose" }, { "\xC3\x97", "Select" },
                { "\xE2\x97\x8B", "Back" } };
#if defined(STREMIO_PS4)
        ui::hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46));
#else
        ui::pc_hints(r, fonts_.small, hints, x, theme::canvas_h() - S(46), ui::MOUSE_HINTS, hint_hover_);
#endif
}

#if !defined(STREMIO_PS4)
void ServerDiscoveryScreen::mouse_hover(int target) {
        hint_hover_ = target >= ui::MOUSE_HINTS ? target - ui::MOUSE_HINTS : -1;
        if (target >= MOUSE_ROW && target < MOUSE_ROW + 64) {
                const int row = target - MOUSE_ROW;
                if (row >= 0 && row < row_count()) index_ = row;
        }
}

bool ServerDiscoveryScreen::mouse_click(int target) {
        if (target >= MOUSE_ROW && target < MOUSE_ROW + 64) {
                const int row = target - MOUSE_ROW;
                if (row < 0 || row >= row_count()) return false;
                index_ = row;
                return true; // the Accept path picks it
        }
        const uint32_t button = ui::pc_hint_button_at(target - ui::MOUSE_HINTS);
        if (!button) return false;
        queued_ = button;
        return false;
}
#endif
