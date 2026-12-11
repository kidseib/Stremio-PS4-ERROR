// Per-profile controls: which navigation destinations and connected services
// this profile sees, which it may open at all, and the parent PIN that guards
// changing those choices.
//
// Why a separate file from the Stremio session: these are *local* household
// rules, keyed by the profile's stable id (Stremio's own profile id). Signing
// in to a different account does not rewrite them, and the same account's
// profiles each keep their own set.
//
// Three states per entry, deliberately distinct:
//   SHOWN   - the shortcut is in the rail and the page opens.
//   HIDDEN  - the shortcut is not drawn; it is a tidiness choice, not security.
//   BLOCKED - the app refuses to open it even if a path reaches it, and the
//             profile cannot edit these controls while the parent PIN is set.
// Only BLOCKED is enforced. Calling HIDDEN parental security would be a lie,
// so the UI says exactly what each state does.
//
// The parent PIN is stored as a PBKDF2-HMAC-SHA256 record with a random salt
// (`pbkdf2-sha256$iterations$salt$hash`), not as the 1.7 FNV fingerprint. A
// 1.7 record is still accepted so upgrading cannot lock a household out; it is
// rewritten as a PBKDF2 record the first time the correct PIN is entered.
// Wrong guesses are throttled (five free attempts, then a growing wait). This
// is a local household control, not tamper-proof security: anyone who can read
// the data folder can delete the file.
#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace profile_controls {

enum class Access { SHOWN, HIDDEN, BLOCKED };

const char *access_name(Access access); // "Shown", "Hidden", "Blocked"

// Destinations are the rail's primary pages: "home", "discover", "search",
// "library", "settings".
struct Settings {
	std::string profile_id;
	// PBKDF2 record (or a 1.7 FNV fingerprint, upgraded on next success);
	// empty means no parent lock.
	std::string parent_pin;
	std::map<std::string, Access> destinations;
	std::map<std::string, Access> services; // keyed by connection id
	// 1.8.7: Stremio is a service too, with the same three states.
	Access stremio = Access::SHOWN;
	// Age ratings. Off by default; once on, a restricted profile fails closed
	// on unknown ratings unless `allow_unrated` is explicitly set.
	bool age_limit = false;
	int max_age = 7;
	bool allow_unrated = false;
	// Library allowlist: only entries explicitly disabled are stored.
	std::map<std::string, bool> libraries; // "connection/view" -> false = not allowed
	// Master switch for the combined Home shelf. Off by default: unification is
	// opt-in per profile, and a stored 1.7 "unified" value never turns it on.
	bool unified_home = false;
	// Per-profile opt-in per connection. Default false; the connection store's
	// own 1.7 `include_unified` field is a migration input only and is never
	// read as consent.
	std::map<std::string, bool> unified_services;
	// Stremio is a source too, but it is not a connection: its own opt-in.
	bool unified_stremio = false;
	// YouTube is built in but optional. Off removes it from Search and the
	// Connected services row without affecting Stremio or the media servers.
	bool youtube_enabled = true;
	// 1.9.0 Home rows. Only disabled rows are stored, so a missing key means
	// the row is shown; the four built-in rows can each be turned off without
	// touching browsing or the provider catalogs below them.
	std::map<std::string, bool> home_rows;
	bool home_row_enabled(const std::string &key) const {
		const auto it = home_rows.find(key);
		return it == home_rows.end() || !it->second;
	}
	bool unified_service(const std::string &connection_id) const {
		const auto it = unified_services.find(connection_id);
		return it != unified_services.end() && it->second;
	}
	// Interface scale for this profile: 0 = Auto (Prism's own size for the
	// window), otherwise 75..200. It lives with the other profile settings so a
	// sign-in change gives the new profile its own size; it is appearance, not a
	// restriction, so merge_stricter never copies it.
	int ui_scale = 0;
	// Size cap for the torrent piece cache on disk, in MiB. Pieces saved here
	// are what a seek far ahead and a rewatch play from. 0 keeps it off.
	int torrent_cache_mb = 4096;
	// Wrong-PIN throttling, persisted so a restart does not reset the wait.
	int pin_failures = 0;
	int64_t pin_lock_until = 0;

	Access destination(const std::string &key) const;
	Access service(const std::string &connection_id) const;
	bool has_parent_pin() const { return !parent_pin.empty(); }
	bool can_open_destination(const std::string &key) const { return destination(key) != Access::BLOCKED; }
	bool can_open_service(const std::string &connection_id) const { return service(connection_id) != Access::BLOCKED; }
};

Settings load(const std::string &profile_id);
bool save(const Settings &settings);

// The active Stremio profile's rules, cached until a save or a profile switch.
// Navigation calls this every frame, so it must not touch the disk each time.
const Settings &current();

// 1.9.0: the profile key Prism uses for its own settings and collections. A
// Stremio session keeps its established id, so existing household rules and
// saved titles are not migrated or lost. Without Stremio the key is the local
// profile, which is why a Jellyfin-only install still has persistent settings.
std::string active_profile_id();

// Signing out must not hand a restricted profile the local defaults. Before
// the Stremio session is cleared, merge the active profile's restrictions
// (and its parent PIN, if local has none) into the local profile. The merge is
// conservative: whichever rule is stricter wins, so local rules never relax.
void preserve_active_for_local();
// Merge `from` into `into` conservatively: stricter access, lower age limit,
// fail-closed unrated titles, blocked libraries, and a PIN only when `into`
// has none. Used by preserve_active_for_local and unit-tested directly.
void merge_stricter(Settings &into, const Settings &from);

void set_destination(Settings &settings, const std::string &key, Access access);
void set_service(Settings &settings, const std::string &connection_id, Access access);

// The 1.7 fingerprint, kept only to verify and then upgrade an old record.
std::string hash_pin(const std::string &profile_id, const std::string &pin);
// A fresh PBKDF2 record with a random salt. Called on set and on upgrade.
std::string derive_pin(const std::string &pin);
bool pin_record_is_current(const std::string &record);
bool valid_pin(const std::string &pin);
// Pure verification. True when there is no lock (nothing to ask) or the PIN
// matches the stored record. Does not upgrade or count attempts; use pin_check
// from a screen.
bool pin_matches(const Settings &settings, const std::string &pin);

enum class PinResult { NoPin, Ok, Wrong, Throttled };
// Verifies, upgrades a 1.7 record on success, and throttles wrong guesses.
// Throttled means "too many wrong guesses; do not check this one yet".
PinResult pin_check(Settings &settings, const std::string &pin, int64_t now = 0);
int pin_retry_after(const Settings &settings, int64_t now = 0); // seconds, 0 when not locked
void set_parent_pin(Settings &settings, const std::string &pin); // "" removes it

// JSON form, exposed for tests and diagnostics. Never includes the PIN digits.
std::string to_json(const Settings &settings);
bool from_json(const std::string &text, Settings &settings);

// The destination key for a rail tab, shared with the navigation code.
const char *destination_key(int tab); // 0..4 -> "home"... ; out of range -> ""

} // namespace profile_controls
