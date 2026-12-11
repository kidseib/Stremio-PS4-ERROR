// Official Google TV device authorization and read-only YouTube account data.
// Separate from public-video playback; tokens never go to the media resolver.
#pragma once
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

namespace youtube_account {
struct Client {
    std::string id, secret;
    // The built-in YouTube TV client uses YouTube's own OAuth endpoints and a
    // broader scope; a user-supplied client uses Google's device endpoint.
    bool tv = false;
    bool configured() const { return !id.empty() && !secret.empty(); }
};
struct Code {
    std::string device, user;
    int expires = 0, interval = 5;
};
struct Token {
    std::string access, refresh;
    int64_t expires_at = 0;
};
enum class Poll { Authorized, Pending, SlowDown, Expired, Denied, Retry, Failed };
enum class List { Subscriptions, Playlists, PlaylistItems, Channel, ChannelUploads };
struct Entry {
    std::string id, title;
    std::string thumbnail;
};
// One video of the account's own feed, ready for a card.
struct Video {
    std::string id, title, channel, thumbnail;
};
struct Page {
    std::vector<Entry> items;
    std::string next, previous;
};
Client default_client();
Client configured_client();
bool save_client(const Client &client, std::string &error);
using CodeDone = std::function<void(bool, Code, std::string)>;
using TokenDone = std::function<void(Poll, Token)>;
using PageDone = std::function<void(bool, Page, std::string)>;
using VideoDone = std::function<void(bool, std::vector<Video> &, const std::string &)>;
void start(const Client &client, CodeDone done);
void poll(const Client &client, const Code &code, TokenDone done);
void refresh(const Client &client, const Token &token, TokenDone done);
void list(const Token &token, List kind, const std::string &cursor, const std::string &playlist, PageDone done);
// The videos of the account's subscriptions: YouTube's own `FEsubscriptions`
// browse page with the token, then the official subscriptions list and each
// channel's uploads if that page names no videos. A refusal gives the exact
// call, its status and the first line of the body.
void feed(const Token &token, int limit, VideoDone done);
// Sign-in storage: one file per profile in Prism's own data folder
// (`youtube_token_<profile>.json`), written and read by the same code on the
// PC and on the PS4, so a restart keeps the account signed in. The token is
// never logged and never put in a URL.
Token session(const std::string &profile);
void remember(const std::string &profile, Token token);
void unlink(const std::string &profile);
} // namespace youtube_account
