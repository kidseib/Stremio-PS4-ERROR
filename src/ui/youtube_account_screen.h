#pragma once
#include "../providers/youtube_account.h"
#include "card.h"
#include "screen.h"
#include "tab_bar.h"

class YouTubeAccountScreen final : public Screen {
public:
    YouTubeAccountScreen(Fonts &fonts, Navigator &nav, bool standalone = true);
    void update(double dt, uint32_t pressed) override;
    void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
    // The two cards and the rows are clickable on the PC, so signing in is one
    // click on "Link your Google account" and no key is needed at all.
    void mouse_hover(int target) override;
    bool mouse_click(int target) override;
    // The address and the code are click targets too: a click opens the page
    // in the browser with the code on the clipboard, a right click only copies.
    void mouse_right_click(int target, float x, float y) override;
    // A wheel step moves one row of the subscriptions grid.
    void mouse_wheel(float delta) override;
    static const int MOUSE_SEARCH = 12000;
    static const int MOUSE_LINK = 12001;
    static const int MOUSE_URL = 12002;
    static const int MOUSE_CODE = 12003;
    static const int MOUSE_ROW = 12010; // + row index
    int hover_ = -1;
#endif
private:
    bool permitted() const;
    bool account_permitted() const;
    void switch_list(youtube_account::List next);
    void guest_search();
    void begin_setup();
    void ask_client_id();
    void ask_client_secret(std::string id);
    void start_link();
    void build_qr();
    void check_code();
    void load(std::string cursor = "");
    void request_page(std::string cursor);
    // The Subscriptions page: the account's videos, read with its token.
    void load_feed();
    void open_video(int index);
    float feed_left() const;
    float feed_room() const;
    int feed_columns() const;
    float feed_card_w() const;
    float feed_card_h() const;
    float feed_pitch() const;
    void fail(const std::string &message);
    Fonts &fonts_;
    Navigator &nav_;
    const std::string profile_;
    youtube_account::Client client_;
    youtube_account::Token token_;
    youtube_account::Code code_;
    youtube_account::Page page_;
    youtube_account::List list_ = youtube_account::List::Subscriptions;
    std::string playlist_, status_, collection_title_, qr_text_;
    // The subscriptions as cards, in Home's poster layout.
    std::vector<Card> feed_cards_;
    std::string feed_status_;
    bool feed_busy_ = false;
    float feed_scroll_ = 0;
    std::vector<uint8_t> qr_modules_;
    int qr_size_ = 0;
    tabs::TabBar bar_{tabs::Hub::YouTube};
    bool standalone_, rail_focus_ = false;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    double expires_ = 0, next_poll_ = 0;
    int index_ = 0, interval_ = 5;
    bool busy_ = false;
    // True after a failure, so the status line is drawn as an error and offers
    // the way back instead of leaving one quiet sentence at the bottom.
    bool failed_ = false;
    // True once a device code has run out, so the page offers a fresh one.
    bool code_expired_ = false;
};
