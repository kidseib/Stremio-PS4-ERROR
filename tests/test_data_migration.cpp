// The one-time move from the shared 1.6.0 data folder to Prism's own folder:
// copies user data, never overwrites newer data, leaves the legacy folder
// alone, and is a no-op after its marker exists.
#include "../src/core/data_migration.h"
#include "../src/platform/platform.h"
#include "fakes.h"
#include "test.h"

namespace {

const char *SOURCE = "/fake_legacy/";
const char *TARGET = "/fake/";

bool has(const std::string &path) {
	return fake::files.count(path) == 1;
}

} // namespace

TEST(migration_copies_user_data_and_writes_marker) {
	fake::reset();
	fake::files["/fake_legacy/session.json"] = "{\"auth\":\"secret\"}";
	fake::files["/fake_legacy/profile-prefs.json"] = "{}";
	fake::files["/fake_legacy/connections.json"] = "{\"connections\":[]}";
	fake::files["/fake_legacy/smart-playback.json"] = "{}";
	fake::files["/fake_legacy/stream-history.json"] = "[]";
	fake::files["/fake_legacy/subtitle_language.txt"] = "eng";
	fake::files["/fake_legacy/audio_language.txt"] = "jpn";
	fake::files["/fake_legacy/aspect_ratio.txt"] = "16:9";
	fake::files["/fake_legacy/ui_scale.txt"] = "1.0";
	fake::files["/fake_legacy/player.cfg"] = "backend=avplayer";
	// Not user data: caches, diagnostics, logs and failed-write leftovers.
	fake::files["/fake_legacy/board-cache.json"] = "cache";
	fake::files["/fake_legacy/diagnostics.txt"] = "log";
	fake::files["/fake_legacy/app.log"] = "log";
	fake::files["/fake_legacy/session.json.tmp"] = "tmp";
	fake::files["/fake_legacy/connections.json.bad"] = "bad";

	CHECK(migration::needed(SOURCE, TARGET));
	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(result.ran);
	CHECK(result.complete);
	CHECK_EQ(result.files, 10);
	CHECK(has("/fake/session.json"));
	CHECK(has("/fake/connections.json"));
	CHECK(has("/fake/subtitle_language.txt"));
	CHECK(has("/fake/audio_language.txt"));
	CHECK(has("/fake/aspect_ratio.txt"));
	CHECK(has("/fake/player.cfg"));
	CHECK(!has("/fake/board-cache.json"));
	CHECK(!has("/fake/diagnostics.txt"));
	CHECK(!has("/fake/app.log"));
	CHECK(!has("/fake/session.json.tmp"));
	CHECK(!has("/fake/connections.json.bad"));
	CHECK(!has("/fake/session.json.migrating"));

	// The legacy folder still holds every file, unchanged.
	CHECK_EQ(fake::files["/fake_legacy/session.json"], std::string("{\"auth\":\"secret\"}"));
	CHECK(has("/fake_legacy/board-cache.json"));
	CHECK(has("/fake_legacy/session.json.tmp"));

	// The marker is written last, records names and sizes only, and stops a
	// second run.
	CHECK(has("/fake/migration.json"));
	const std::string marker = fake::files["/fake/migration.json"];
	CHECK(marker.find("\"version\":2") != std::string::npos);
	CHECK(marker.find("\"files\"") != std::string::npos);
	CHECK(marker.find("secret") == std::string::npos);
	CHECK(!migration::needed(SOURCE, TARGET));
}

TEST(migration_is_idempotent) {
	fake::reset();
	fake::files["/fake_legacy/session.json"] = "first";
	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(result.ran);
	CHECK_EQ(fake::files["/fake/session.json"], std::string("first"));

	// Even a changed legacy file cannot replace migrated Prism data.
	fake::files["/fake_legacy/session.json"] = "second";
	const migration::Result again = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(!again.ran);
	CHECK(again.complete);
	CHECK_EQ(again.files, 0);
	CHECK_EQ(fake::files["/fake/session.json"], std::string("first"));
}

TEST(migration_never_overwrites_newer_prism_data) {
	fake::reset();
	fake::files["/fake_legacy/session.json"] = "legacy-session";
	fake::files["/fake_legacy/connections.json"] = "legacy-connections";
	fake::files["/fake/session.json"] = "newer-prism-session";

	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(result.ran);
	CHECK(result.complete);
	CHECK_EQ(result.files, 1);
	CHECK_EQ(fake::files["/fake/session.json"], std::string("newer-prism-session"));
	CHECK_EQ(fake::files["/fake/connections.json"], std::string("legacy-connections"));
}

TEST(migration_without_legacy_data_changes_nothing) {
	fake::reset();
	CHECK(!migration::needed(SOURCE, TARGET));
	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(!result.ran);
	CHECK(result.complete);
	CHECK(fake::files.empty());
}

// 1.6.1 shipped with marker version 1 and no playback preferences in its
// whitelist. A 1.6.2 launch must add the three files it did not know about and
// keep everything already in the Prism folder, including its newer copies.
TEST(migration_upgrades_an_older_marker_additively) {
	fake::reset();
	fake::files["/fake/migration.json"] = "{\"version\":1,\"files\":[{\"name\":\"session.json\",\"bytes\":4}]}";
	fake::files["/fake/session.json"] = "kept";
	fake::files["/fake_legacy/session.json"] = "changed-legacy";
	fake::files["/fake_legacy/subtitle_language.txt"] = "eng";
	fake::files["/fake_legacy/audio_language.txt"] = "jpn";
	fake::files["/fake_legacy/aspect_ratio.txt"] = "16:9";

	CHECK(migration::needed(SOURCE, TARGET));
	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(result.ran);
	CHECK(result.complete);
	CHECK_EQ(result.files, 3);
	CHECK_EQ(fake::files["/fake/session.json"], std::string("kept"));
	CHECK_EQ(fake::files["/fake/subtitle_language.txt"], std::string("eng"));
	CHECK_EQ(fake::files["/fake/aspect_ratio.txt"], std::string("16:9"));
	CHECK(fake::files["/fake/migration.json"].find("\"version\":2") != std::string::npos);
	CHECK(!migration::needed(SOURCE, TARGET));
}

TEST(migration_respects_an_existing_marker) {
	fake::reset();
	fake::files["/fake_legacy/session.json"] = "legacy";
	fake::files["/fake/migration.json"] = "{\"version\":99}";
	CHECK(!migration::needed(SOURCE, TARGET));
	const migration::Result result = migration::migrate_legacy_data(SOURCE, TARGET);
	CHECK(!result.ran);
	CHECK_EQ(result.files, 0);
	CHECK(!has("/fake/session.json"));
}
