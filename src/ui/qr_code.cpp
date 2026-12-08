#include "qr_code.h"
#include "qrcodegen.hpp"
#include <exception>

bool qr_encode(const std::string &text, std::vector<uint8_t> &modules, int &size) {
    modules.clear();
    size = 0;
    if (text.empty()) return false;
    try {
        const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        size = qr.getSize();
        modules.resize((size_t)size * size);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                modules[(size_t)y * size + x] = qr.getModule(x, y) ? 1 : 0;
        return true;
    } catch (const std::exception &) {
        modules.clear();
        size = 0;
        return false;
    }
}
