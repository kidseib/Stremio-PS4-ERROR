#include "plex_tokens.h"

#include "../core/json.h"
#include "../platform/platform.h"

namespace plex {

namespace {

std::string safe_name(const std::string &profile) {
        std::string name;
        for (char c : profile) {
                const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                (c >= '0' && c <= '9') || c == '-' || c == '_';
                name += ok ? c : '_';
                if (name.size() >= 64) break;
        }
        if (name.empty()) name = "default";
        return name;
}

} // namespace

bool storable_token(const std::string &token) {
        if (token.empty() || token.size() > 4096) return false;
        for (unsigned char c : token) {
                if (c <= 32 || c >= 127) return false;
        }
        return true;
}

std::string token_file(const std::string &profile) {
        return platform::data_dir() + "plex_token_" + safe_name(profile) + ".json";
}

bool save_account_token(const std::string &profile, const std::string &token, const std::string &server) {
        if (profile.empty() || !storable_token(token)) return false;
        Json j = Json::object();
        j.set("token", token);
        j.set("server", server);
        j.set("saved", platform::unix_time());
        if (!platform::write_file(token_file(profile), j.dump() + "\n")) {
                platform::log("plex: could not write the sign-in file for this profile");
                return false;
        }
        platform::log("plex: sign-in saved for this profile");
        return true;
}

std::string account_token(const std::string &profile) {
        std::string text;
        if (profile.empty() || !platform::read_file(token_file(profile), text) || text.size() > 8192)
                return std::string();
        const Json j = Json::parse(text);
        const std::string token = j["token"].as_string();
        return storable_token(token) ? token : std::string();
}

bool forget_account_token(const std::string &profile) {
        if (profile.empty()) return false;
        return platform::remove_file(token_file(profile));
}

} // namespace plex
