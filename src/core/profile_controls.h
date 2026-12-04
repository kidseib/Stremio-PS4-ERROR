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
// This is not yet the full local-profile system (which stays on the 1.8
// roadmap): it is the smallest honest set of controls the current app can
// enforce, sharing a stable id with the Stremio profile.
#pragma once

#include <map>
#include <string>

namespace profile_controls {

enum class Access { SHOWN, HIDDEN, BLOCKED };

const char *access_name(Access access); // "Shown", "Hidden", "Blocked"

// Destinations are the rail's primary pages: "home", "discover", "search",
// "library", "settings".
struct Settings {
	std::string profile_id;
	// Salted hash of the four-digit parent PIN; empty means no parent lock.
	std::string parent_pin;
	std::map<std::string, Access> destinations;
	std::map<std::string, Access> services; // keyed by connection id
	// Reserved for 1.8 unified browsing: whether this profile's view may merge
	// this provider. Stored now so the setting has a stable home; nothing reads
	// it as an access rule.
	bool include_unified = true;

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

void set_destination(Settings &settings, const std::string &key, Access access);
void set_service(Settings &settings, const std::string &connection_id, Access access);

// A stable, non-reversible fingerprint of the PIN (FNV-1a over the profile id
// and the digits). The PIN itself is never stored: a four-digit number is not
// cryptography, and this file sits beside the token store, so keeping the
// digits out of it is the only honest protection available.
std::string hash_pin(const std::string &profile_id, const std::string &pin);
bool valid_pin(const std::string &pin);
bool pin_matches(const Settings &settings, const std::string &pin);
void set_parent_pin(Settings &settings, const std::string &pin); // "" removes it

// JSON form, exposed for tests and diagnostics. Never includes the PIN digits.
std::string to_json(const Settings &settings);
bool from_json(const std::string &text, Settings &settings);

// The destination key for a rail tab, shared with the navigation code.
const char *destination_key(int tab); // 0..4 -> "home"... ; out of range -> ""

} // namespace profile_controls
