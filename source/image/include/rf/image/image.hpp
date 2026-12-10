#pragma once
// Картинка в памяти: RGBA8, строки сверху вниз, значения в sRGB (как на экране).
// Библиотека rf_image не зависит ни от GPU, ни от окна.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rf {

struct Image {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;  // width * height * 4

    const uint8_t* pixel(uint32_t x, uint32_t y) const { return rgba.data() + (size_t(y) * width + x) * 4; }
};

}  // namespace rf
