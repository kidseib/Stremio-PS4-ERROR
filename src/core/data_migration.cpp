#include "data_migration.h"

#include "../platform/platform.h"
#include "json.h"

#include <algorithm>
#include <string>
#include <vector>

namespace migration {
namespace {

const char *MARKER_FILE = "migration.json";
// 1.6.1 wrote version 1 without the playback preferences below; an older marker
// still gets the files added later, without touching anything already copied.
const int MIGRATION_VERSION = 2;

// User data only. Caches (board-cache.json), diagnostics and logs are rebuilt
// on demand; `.tmp` / `.bad` files are leftovers from a failed write and must
// not be carried over.
const char *FILES[] = {
	"session.json",        // Stremio account and session
	"profile-prefs.json",  // remembered profile / last profile
	"connections.json",    // Jellyfin servers, accounts and tokens
	"smart-playback.json", // Play Best settings
	"stream-history.json", // playback history used by the ranking
	"subtitle_language.txt", // chosen subtitle language
	"audio_language.txt",    // chosen audio language
	"aspect_ratio.txt",      // chosen picture aspect
	"ui_scale.txt",          // interface scale
	"player.cfg",            // chosen video backend
};

bool contains(const std::vector<std::string> &names, const std::string &name) {
	return std::find(names.begin(), names.end(), name) != names.end();
}

// True when the marker is at this version or newer. A marker from an older
// Prism (1.6.1 wrote version 1) is upgraded by copying only the files it did
// not know about; a marker that cannot be read is treated as current, so newer
// Prism data is never at risk.
bool marker_current(const std::string &target) {
	std::string text;
	if (!platform::read_file(target + MARKER_FILE, text)) return false;
	const Json marker = Json::parse(text);
	if (!marker.is_object()) return true;
	return marker["version"].as_int(MIGRATION_VERSION) >= MIGRATION_VERSION;
}

} // namespace

bool needed(const std::string &source, const std::string &target) {
	if (source.empty() || target.empty() || source == target) return false;
	if (marker_current(target)) return false;
	std::vector<std::string> names;
	if (!platform::list_dir(source, names)) return false;
	for (const char *name : FILES) {
		if (contains(names, name)) return true;
	}
	return false;
}

Result migrate_legacy_data(const std::string &source, const std::string &target) {
	Result result;
	if (source.empty() || target.empty() || source == target) {
		result.complete = true;
		result.detail = "No legacy data folder to migrate.";
		return result;
	}
	if (marker_current(target)) {
		result.complete = true;
		result.detail = "Prism data folder is already migrated.";
		return result;
	}

	std::vector<std::string> source_names;
	platform::list_dir(source, source_names); // a missing legacy folder is normal
	std::vector<std::string> target_names;
	platform::list_dir(target, target_names); // the target already exists

	bool have_source = false;
	for (const char *name : FILES) {
		if (contains(source_names, name)) have_source = true;
	}
	if (!have_source) {
		result.complete = true;
		result.detail = "No legacy Prism data found.";
		return result;
	}

	result.ran = true;
	Json copied = Json::array();
	for (const char *name : FILES) {
		const std::string file(name);
		if (!contains(source_names, file)) continue;
		if (contains(target_names, file)) continue; // newer Prism data wins

		std::string data;
		if (!platform::read_file(source + file, data)) {
			// Do not mark the move complete when a listed file could not be read.
			result.detail = "Could not read " + file + "; it will be retried next launch.";
			return result;
		}

		const std::string temporary = target + file + ".migrating";
		const std::string destination = target + file;
		if (!platform::write_file(temporary, data)) {
			result.detail = "Could not copy " + file + "; it will be retried next launch.";
			return result;
		}
		std::string written;
		if (!platform::read_file(temporary, written) || written != data) {
			platform::remove_file(temporary);
			result.detail = "Could not verify " + file + "; it will be retried next launch.";
			return result;
		}
		if (!platform::replace_file(temporary, destination)) {
			platform::remove_file(temporary);
			result.detail = "Could not finish " + file + "; it will be retried next launch.";
			return result;
		}
		result.files++;
		target_names.push_back(file);
		Json entry = Json::object();
		// Names and sizes only: never a token, a password or a session key.
		entry.set("name", file);
		entry.set("bytes", (int64_t)data.size());
		copied.push(entry);
	}

	Json marker = Json::object();
	marker.set("version", MIGRATION_VERSION);
	marker.set("source", source);
	marker.set("target", target);
	marker.set("completed_at", (int64_t)platform::unix_time());
	marker.set("files", copied);

	// The marker is last: until it exists, the next launch retries whatever is
	// missing and never overwrites what is already copied.
	const std::string temporary = target + MARKER_FILE + ".tmp";
	if (!platform::write_file(temporary, marker.dump()) || !platform::replace_file(temporary, target + MARKER_FILE)) {
		platform::remove_file(temporary);
		result.detail = "Copied " + std::to_string(result.files) + " file(s), but the marker could not be written.";
		return result;
	}

	result.complete = true;
	if (result.files == 0) {
		result.detail = "Legacy files already present in the Prism folder.";
	} else {
		result.detail = "Copied " + std::to_string(result.files) + " file(s) into the Prism folder.";
	}
	return result;
}

} // namespace migration
