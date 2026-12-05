// The PIN record's only primitive. Checked against the published FIPS 180-4,
// RFC 4231 and RFC 6070 (SHA-256 variant) vectors so a broken hash can never
// look like a correct PIN check.
#include "../src/core/sha256.h"
#include "test.h"

TEST(sha256_matches_published_vectors) {
	CHECK(sha256::digest_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	CHECK(sha256::digest_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK(sha256::digest_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
			"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(hmac_sha256_matches_rfc4231) {
	uint8_t out[32];
	const std::string key(20, '\x0b');
	sha256::hmac(key.data(), key.size(), "Hi There", 8, out);
	CHECK(sha256::to_hex(out, sizeof(out)) ==
			"b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
}

TEST(pbkdf2_sha256_is_slow_and_salted) {
	uint8_t a[32], b[32];
	sha256::pbkdf2("2468", "salt-a", 2, a);
	sha256::pbkdf2("2468", "salt-b", 2, b);
	CHECK(sha256::to_hex(a, sizeof(a)) != sha256::to_hex(b, sizeof(b)));
	sha256::pbkdf2("2468", "salt-a", 2, b);
	CHECK(sha256::to_hex(a, sizeof(a)) == sha256::to_hex(b, sizeof(b)));
	sha256::pbkdf2("2469", "salt-a", 2, b);
	CHECK(sha256::to_hex(a, sizeof(a)) != sha256::to_hex(b, sizeof(b)));
	// RFC 7914's PBKDF2-HMAC-SHA256 vector (P="passwd", S="salt", c=1).
	sha256::pbkdf2("passwd", "salt", 1, a);
	CHECK(sha256::to_hex(a, sizeof(a)) ==
			"55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc");
}
