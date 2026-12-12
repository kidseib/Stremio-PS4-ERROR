// Prism's own updater: ask GitHub for the newest release, compare it with this
// build, download the right file and hand it over.
//
// Windows: downloads Prism-Setup-<version>.exe into the data folder, then runs
// it silently with the folder Prism is installed in, so the chosen folder and
// the settings stay; the installer starts Prism again on the new version.
//
// PS4: downloads the newer .pkg into the data folder (/data/prism_ps4/). An
// app on the console has no way to start the system package installer or
// GoldHEN, so the file is left there and the screen says where it is. That
// step is not hidden: install_package() returns false and says why.
//
// Never while a video plays, never offline (a failed check is just a later
// retry), and it can be switched off in Settings.
#pragma once

#include <string>

namespace update {

enum class State {
	Idle,        // nothing asked yet
	Checking,    // asking GitHub
	UpToDate,    // the newest release is this build
	Available,   // a newer release exists
	Downloading, // fetching the file
	Ready,       // the file is here and will be installed
	Failed,      // offline, refused or a bad answer
};

struct Status {
	State state = State::Idle;
	std::string message;   // one plain line, shown in Settings
	std::string latest;    // version of the newest release, e.g. "2.0.0"
	std::string asset;     // file name that matches this platform
	std::string file;      // full path of the downloaded file
};

// The version this build reports, from VERSION.
const char *current_version();

// "2.0.0" is newer than "1.9.13"; a leading 'v' and missing parts are allowed.
bool newer(const std::string &candidate, const std::string &current);

// The check on start and every few hours, if the switch is on.
bool auto_update_enabled();
void set_auto_update_enabled(bool on);

// Asks GitHub now. Does nothing when a check is already running.
void check();

// True while a frame is playing (or the player is open): no check and no
// install, so an update never interrupts a video.
void set_busy(bool busy);
bool busy();

// Called once per frame from the main loop. Starts the periodic check, and
// closes the app once the installer has been handed over.
void tick(double now_seconds);
bool take_quit();

const Status &status();

// A finished check the screens have not shown yet, for a toast.
bool take_result(bool &newer_available, std::string &text);

} // namespace update
