// Board diagnostics name a profile by a short fingerprint, never by the
// account's profile id.
#include "../src/core/stremio.h"
#include "test.h"

TEST(profile_fingerprint_is_stable_and_hides_the_id) {
	const std::string id = "5f3a9c17b2e84d0aa61c";
	const std::string tag = profile_fingerprint(id);
	CHECK(tag.size() == 8);
	CHECK(tag == profile_fingerprint(id));
	CHECK(tag != profile_fingerprint("5f3a9c17b2e84d0aa61d"));
	CHECK(tag.find(id) == std::string::npos);
	CHECK(profile_fingerprint("") == "-none-");
}
