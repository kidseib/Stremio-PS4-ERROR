// One-time move of Prism's user data from the shared legacy folder to the
// app's own folder (1.6.1).
//
// Up to 1.6.0 Prism read `/data/catalog_stream_ps4/`, which the old Catalog
// Stream title also uses. Prism now reads `/data/prism_ps4/` and copies the
// user data it needs on the first launch. The legacy folder is only read:
// never renamed, truncated or deleted.
//
// The move is idempotent and safe to interrupt: each file is written under a
// temporary name, verified and renamed into place, and `migration.json` is
// written last. A file that already exists in the new folder is never
// overwritten, so newer Prism data always wins over legacy data.
#pragma once

#include <string>

namespace migration {

struct Result {
	bool ran = false;      // an attempt ran on this launch
	bool complete = false; // nothing left to copy (marker written, or no data)
	int files = 0;         // files copied by this attempt
	std::string detail;    // short, sanitized text for the log
};

// Copies the whitelisted user files from `source` to `target`. Both paths end
// with '/'; `source` may not exist. Returns with complete=false when a file
// could not be copied, so a later launch retries.
Result migrate_legacy_data(const std::string &source, const std::string &target);

// True when a first migration is still to be done: a marker is absent and the
// source holds at least one whitelisted file.
bool needed(const std::string &source, const std::string &target);

} // namespace migration
