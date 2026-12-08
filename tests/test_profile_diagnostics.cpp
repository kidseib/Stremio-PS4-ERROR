// Board diagnostics name a profile by a short fingerprint, never by the
// account's profile id.
#include "../src/core/stremio.h"
#include "test.h"

#include <cctype>

TEST(profile_fingerprint_is_stable_and_hides_the_id) {
	const std::string id = "5f3a9c17b2e84d0aa61c";
	const std::string tag = profile_fingerprint(id);
	CHECK(tag.size() == 8);
	for (char c : tag) CHECK(std::isxdigit((unsigned char)c));
	CHECK(tag == profile_fingerprint(id));
	CHECK(tag != profile_fingerprint("5f3a9c17b2e84d0aa61d"));
	CHECK(profile_fingerprint("abc") != "abc");
	CHECK(profile_fingerprint("") == "-none-");
}

#include "../src/core/diagnostics.h"
TEST(diagnostics_attempts_export_only_fixed_categories) {
    diagnostics::clear();
    diagnostics::record_attempt(diagnostics::SourceKind::ADDON, 1, 503, 0);
    diagnostics::record_attempt(diagnostics::SourceKind::PLEX, 2, 401, 0);
    const auto log = diagnostics::snapshot();
    CHECK(log.find("source=\"addon\" stage=1 http=503") != std::string::npos);
    CHECK(log.find("source=\"plex\" stage=2 http=401") != std::string::npos);
    diagnostics::clear();
}
