#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Encodes text as a square QR matrix without the quiet zone. Returns false if
// the payload is too large or encoding fails.
bool qr_encode(const std::string &text, std::vector<uint8_t> &modules, int &size);
