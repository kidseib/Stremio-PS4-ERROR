#pragma once
#include "../providers/youtube_account.h"
#include "screen.h"

class YouTubeAccountScreen final : public Screen {
public:
    YouTubeAccountScreen(Fonts &fonts, Navigator &nav);
    void update(double dt, uint32_t pressed) override;
    void draw(Renderer &r) override;
private:
    bool permitted() const;
    void start_link();
    void check_code();
    void load(std::string cursor = "");
    void request_page(std::string cursor);
    void fail(const std::string &message);
    Fonts &fonts_;
    Navigator &nav_;
    const std::string profile_;
    const youtube_account::Client client_;
    youtube_account::Token token_;
    youtube_account::Code code_;
    youtube_account::Page page_;
    youtube_account::List list_ = youtube_account::List::Subscriptions;
    std::string playlist_, status_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    double expires_ = 0, next_poll_ = 0;
    int index_ = 0, interval_ = 5;
    bool busy_ = false;
};
