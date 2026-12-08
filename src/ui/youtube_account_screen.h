#pragma once
#include "../providers/youtube_account.h"
#include "screen.h"
#include "tab_bar.h"

class YouTubeAccountScreen final : public Screen {
public:
    YouTubeAccountScreen(Fonts &fonts, Navigator &nav, bool standalone = true);
    void update(double dt, uint32_t pressed) override;
    void draw(Renderer &r) override;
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
    std::vector<uint8_t> qr_modules_;
    int qr_size_ = 0;
    tabs::TabBar bar_{tabs::Hub::YouTube};
    bool standalone_, rail_focus_ = false;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    double expires_ = 0, next_poll_ = 0;
    int index_ = 0, interval_ = 5;
    bool busy_ = false;
};
