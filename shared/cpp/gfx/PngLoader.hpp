#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace axolotl {

struct PngImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

// Zero-dependency pure C++14 RGBA/RGB/Gray/Indexed PNG decoder (built-in RFC 1950/1951 inflate)
bool decodePngFromMemory(const uint8_t* data, size_t size, PngImage& outImage);

}  // namespace axolotl
