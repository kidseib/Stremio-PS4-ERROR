#include "../src/ui/qr_code.h"
#include "test.h"

TEST(qr_code_encodes_device_verification_url) {
    std::vector<uint8_t> modules;
    int size = 0;
    CHECK(qr_encode("https://www.google.com/device?user_code=AB-CD", modules, size));
    CHECK(size >= 21);
    CHECK_EQ(modules.size(), (size_t)size * size);
    size_t dark = 0;
    for (uint8_t module : modules) dark += module;
    CHECK(dark > 0);
    CHECK(dark < modules.size());
}

TEST(qr_code_rejects_empty_payload) {
    std::vector<uint8_t> modules;
    int size = 0;
    CHECK(!qr_encode("", modules, size));
    CHECK(modules.empty());
    CHECK_EQ(size, 0);
}
