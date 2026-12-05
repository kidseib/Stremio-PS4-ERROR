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
