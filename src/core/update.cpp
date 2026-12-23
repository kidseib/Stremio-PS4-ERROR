#include "update.h"

#include "../net/http.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

namespace update {
namespace {

const char *RELEASES_URL = "https://api.github.com/repos/kidseib/Stremio-PS4-ERROR/releases/latest";
// 2.0.2: one automatic check a day, as asked. "Check now" in Settings runs one
// at once when the wait is too long.
const double CHECK_EVERY_SECONDS = 24 * 60 * 60; // once a day
const size_t UPDATE_MAX_BODY = 256u * 1024u * 1024u;

Status g_status;
bool g_checking = false;
bool g_downloading = false;
bool g_busy = false;
bool g_quit = false;
bool g_have_result = false;
bool g_result_newer = false;
std::string g_result_text;
double g_next_check = -1;
std::string g_chosen_url;
// 2.0.10: the auto-update choice is read once and cached. tick() runs every
// frame, and reading and parsing auto_update.txt there was one file open per
// frame, even during playback. set_auto_update_enabled() keeps the cache true.
int g_auto_update = -1; // -1 unknown, 0 off, 1 on

std::string auto_path() { return platform::data_dir() + "auto_update.txt"; }
std::string stamp_path() { return platform::data_dir() + "update_check.txt"; }

int parse_part(const std::string &text, size_t &i) {
	int value = 0;
	while (i < text.size() && std::isdigit((unsigned char)text[i])) {
		value = value * 10 + (text[i] - '0');
		i++;
	}
	if (i < text.size() && text[i] == '.') i++;
	return value;
}

void note(State state, const std::string &message) {
	g_status.state = state;
	g_status.message = message;
}

// The first quoted string after `key` in GitHub's JSON. The API is a small
// object here, so a scan is enough and no JSON parser is needed.
std::string field(const std::string &body, const std::string &key, size_t from = 0) {
	const std::string needle = "\"" + key + "\"";
	size_t at = body.find(needle, from);
	if (at == std::string::npos) return std::string();
	at = body.find(':', at + needle.size());
	if (at == std::string::npos) return std::string();
	at = body.find('"', at);
	if (at == std::string::npos) return std::string();
	std::string out;
	for (size_t i = at + 1; i < body.size(); i++) {
		if (body[i] == '\\' && i + 1 < body.size()) {
			out.push_back(body[++i]);
			continue;
		}
		if (body[i] == '"') break;
		out.push_back(body[i]);
	}
	return out;
}

// The download link of the asset whose name matches this platform.
std::string asset_url(const std::string &body) {
	size_t at = 0;
	for (;;) {
		const size_t name_at = body.find("\"name\"", at);
		if (name_at == std::string::npos) return std::string();
		const std::string name = field(body, "name", name_at);
		const bool wanted =
#if defined(STREMIO_PS4)
				name.rfind("prism-ps4-", 0) == 0 && name.size() > 4 && name.substr(name.size() - 4) == ".pkg";
#else
				name.rfind("Prism-Setup-", 0) == 0 && name.size() > 4 && name.substr(name.size() - 4) == ".exe";
#endif
		if (!name.empty() && wanted) {
			const size_t url_at = body.find("\"browser_download_url\"", name_at);
			if (url_at == std::string::npos) return std::string();
			g_status.asset = name;
			return field(body, "browser_download_url", url_at);
		}
		at = name_at + 6;
	}
}

std::string tag_version(const std::string &tag) {
	size_t i = 0;
	while (i < tag.size() && !std::isdigit((unsigned char)tag[i])) i++;
	return tag.substr(i);
}

void remember_check_time() {
	platform::write_file(stamp_path(), std::to_string((long long)platform::unix_time()));
}

bool read_check_time(long long &out) {
	std::string text;
	if (!platform::read_file(stamp_path(), text)) return false;
	out = std::strtoll(text.c_str(), nullptr, 10);
	return out > 0;
}

void start_download();

void on_release(http::Response &r) {
	g_checking = false;
	remember_check_time();
	if (!r.ok()) {
		note(State::Failed, r.error.empty() ? "Could not reach GitHub (HTTP " + std::to_string(r.status) + ")"
											: "Could not reach GitHub: " + r.error);
		platform::log("update: check failed (%s)", g_status.message.c_str());
		g_have_result = true;
		g_result_newer = false;
		g_result_text = g_status.message;
		return;
	}
	const std::string tag = field(r.body, "tag_name");
	const std::string latest = tag_version(tag);
	if (latest.empty()) {
		note(State::Failed, "GitHub sent a release without a version");
		return;
	}
	g_status.latest = latest;
	if (!newer(latest, APP_VERSION)) {
		note(State::UpToDate, std::string("You are on the newest version (") + APP_VERSION + ")");
		platform::log("update: newest release is %s, this build is %s; nothing to do", latest.c_str(), APP_VERSION);
		g_have_result = true;
		g_result_newer = false;
		g_result_text = g_status.message;
		return;
	}
	g_chosen_url = asset_url(r.body);
	if (g_chosen_url.empty()) {
		note(State::Available, latest + " is out; no file for this platform in that release");
		platform::log("update: %s is out but no matching asset", latest.c_str());
		g_have_result = true;
		g_result_newer = true;
		g_result_text = g_status.message;
		return;
	}
	note(State::Available, "Version " + latest + " is ready: downloading and installing it now");
	platform::log("update: %s is available (%s)", latest.c_str(), g_status.asset.c_str());
	g_have_result = true;
	g_result_newer = true;
	g_result_text = g_status.message;
	if (auto_update_enabled() && !g_busy) start_download();
}

void on_file(http::Response &r) {
	g_downloading = false;
	if (!r.ok()) {
		note(State::Failed, r.error.empty() ? "Download failed (HTTP " + std::to_string(r.status) + ")"
											: "Download failed: " + r.error);
		platform::log("update: download failed (%s)", g_status.message.c_str());
		return;
	}
	const std::string dir = platform::data_dir();
	const std::string path = dir + g_status.asset;
	if (!platform::write_file(path, r.body)) {
		note(State::Failed, "Could not save the update file");
		return;
	}
	g_status.file = path;
	platform::log("update: saved %zu bytes to %s", r.body.size(), path.c_str());

#if defined(STREMIO_PS4)
	// The console gives an installed app no way to start the Package Installer
	// or GoldHEN. The file is here and the screen says so; the owner installs
	// it with the console's own Package Installer.
	std::string why;
	if (platform::install_package(path, why)) {
		note(State::Ready, "Installing " + g_status.latest + " now");
	} else {
		note(State::Ready, "Saved to " + path + "; " + why);
	}
#elif !defined(_WIN32)
	// A development build has no installer to hand the file to: the download is
	// saved and named, and the owner installs it. This keeps the test target
	// linked without a console or a Windows installer behind it.
	note(State::Ready, "Saved to " + path + "; install it by hand");
#else
	const std::string folder = platform::exe_dir();
	const std::string script = dir + "prism-update.cmd";
	std::string text = "@echo off\r\n";
	text += "timeout /t 2 /nobreak >nul\r\n";
	text += "\"" + path + "\" /SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS /DIR=\"" + folder + "\"\r\n";
	text += "start \"\" \"" + folder + "\\prism.exe\"\r\n";
	text += "del \"%~f0\"\r\n";
	if (!platform::write_file(script, text) || !platform::run_detached("\"" + script + "\"")) {
		note(State::Failed, "Downloaded " + g_status.latest + " but could not start the installer");
		return;
	}
	note(State::Ready, "Installing Prism " + g_status.latest + "; it reopens by itself");
	platform::log("update: handed %s over to the installer for %s", path.c_str(), folder.c_str());
	g_quit = true;
#endif
}

void start_download() {
	if (g_downloading || g_chosen_url.empty()) return;
	g_downloading = true;
	note(State::Downloading, "Downloading Prism " + g_status.latest);
	http::Request request;
	request.url = g_chosen_url;
	request.max_body = UPDATE_MAX_BODY;
	request.headers.push_back("Accept: application/octet-stream");
	request.headers.push_back(std::string("User-Agent: Prism/") + APP_VERSION);
	http::send(request, on_file);
}

} // namespace

const char *current_version() { return APP_VERSION; }

bool newer(const std::string &candidate, const std::string &current) {
	size_t i = 0, j = 0;
	while (i < candidate.size() && !std::isdigit((unsigned char)candidate[i])) i++;
	while (j < current.size() && !std::isdigit((unsigned char)current[j])) j++;
	for (int part = 0; part < 3; part++) {
		const int a = parse_part(candidate, i);
		const int b = parse_part(current, j);
		if (a != b) return a > b;
	}
	return false;
}

bool auto_update_enabled() {
	if (g_auto_update >= 0) return g_auto_update == 1;
	std::string text;
	bool on = true; // on by default
	if (platform::read_file(auto_path(), text)) {
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		on = text.find("off") == std::string::npos;
	}
	g_auto_update = on ? 1 : 0;
	return on;
}

void set_auto_update_enabled(bool on) {
	g_auto_update = on ? 1 : 0;
	platform::write_file(auto_path(), on ? "on\n" : "off\n");
}

void set_busy(bool busy) { g_busy = busy; }
bool busy() { return g_busy; }

void check() {
	if (g_checking || g_downloading) return;
	g_checking = true;
	g_chosen_url.clear();
	note(State::Checking, "Checking GitHub for a newer version");
	http::Request request;
	request.url = RELEASES_URL;
	request.max_body = 4u * 1024u * 1024u;
	request.headers.push_back("Accept: application/vnd.github+json");
	request.headers.push_back(std::string("User-Agent: Prism/") + APP_VERSION);
	http::send(request, on_release);
}

void tick(double now_seconds) {
	if (g_next_check < 0) {
		// A start always checks once, a few seconds after the first frame, even
		// when the last check was minutes ago: that is what makes a new release
		// appear without anyone asking. The stamp only spaces the repeats.
		g_next_check = now_seconds + 8.0;
		return;
	}
	if (g_busy || !auto_update_enabled()) return;
	if (g_status.state == State::Available && !g_downloading && g_status.file.empty()) start_download();
	if (now_seconds < g_next_check) return;
	g_next_check = now_seconds + CHECK_EVERY_SECONDS;
	check();
}

bool take_quit() {
	const bool q = g_quit;
	g_quit = false;
	return q;
}

const Status &status() { return g_status; }

bool take_result(bool &newer_available, std::string &text) {
	if (!g_have_result) return false;
	g_have_result = false;
	newer_available = g_result_newer;
	text = g_result_text;
	return true;
}

} // namespace update
