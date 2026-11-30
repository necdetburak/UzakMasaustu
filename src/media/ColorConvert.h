#pragma once

#include <cstdint>

// BT.709 limited-range conversions. Width and height must be even.
namespace color {

// BGRA (8:8:8:8) -> NV12. yDst has stride `width`; uvDst (interleaved) has stride `width`.
void bgraToNv12(const uint8_t *bgra, int bgraStride, int width, int height, uint8_t *yDst, uint8_t *uvDst);

// NV12 -> 0xFFRRGGBB (QImage::Format_RGB32).
void nv12ToRgb32(const uint8_t *y, int yStride, const uint8_t *uv, int uvStride, int width, int height,
                 uint8_t *dst, int dstStride);

} // namespace color
