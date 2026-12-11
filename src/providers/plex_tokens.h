// The Plex account token, kept per profile in the data folder, the same way the
// YouTube sign-in is kept (youtube_token_<profile>.json). One file per profile
// means two people on one PC can each link their own Plex account, and a token
// never moves between profiles.
#pragma once

#include <string>

namespace plex {

// True when the value looks like a Plex token: no spaces, no control bytes.
bool storable_token(const std::string &token);

// The file one profile's token lives in. The profile id is reduced to safe
// characters, so it can never point outside the data folder.
std::string token_file(const std::string &profile);

// Writes the token for this profile. Returns false when the value is not a
// token or the file cannot be written. `server` is only a label for the log and
// for a person reading the file.
bool save_account_token(const std::string &profile, const std::string &token, const std::string &server);

// The saved token for this profile, or an empty string when there is none, the
// file is not readable, or the value in it is not a token.
std::string account_token(const std::string &profile);

// Removes the saved token for one profile. Other profiles keep theirs.
bool forget_account_token(const std::string &profile);

} // namespace plex
