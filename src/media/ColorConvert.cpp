#include "ColorConvert.h"

namespace color {

namespace {
inline uint8_t clamp8(int v)
{
    return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}
inline int lumaOf(int r, int g, int b)
{
    return ((47 * r + 157 * g + 16 * b + 128) >> 8) + 16;
}
} // namespace

void bgraToNv12(const uint8_t *bgra, int bgraStride, int width, int height, uint8_t *yDst, uint8_t *uvDst)
{
    for (int row = 0; row < height; row += 2) {
        const uint8_t *s0 = bgra + size_t(row) * bgraStride;
        const uint8_t *s1 = s0 + bgraStride;
        uint8_t *y0 = yDst + size_t(row) * width;
        uint8_t *y1 = y0 + width;
        uint8_t *uv = uvDst + size_t(row / 2) * width;
        for (int col = 0; col < width; col += 2) {
            const int b00 = s0[0], g00 = s0[1], r00 = s0[2];
            const int b01 = s0[4], g01 = s0[5], r01 = s0[6];
            const int b10 = s1[0], g10 = s1[1], r10 = s1[2];
            const int b11 = s1[4], g11 = s1[5], r11 = s1[6];
            y0[0] = uint8_t(lumaOf(r00, g00, b00));
            y0[1] = uint8_t(lumaOf(r01, g01, b01));
            y1[0] = uint8_t(lumaOf(r10, g10, b10));
            y1[1] = uint8_t(lumaOf(r11, g11, b11));
            const int r = (r00 + r01 + r10 + r11 + 2) >> 2;
            const int g = (g00 + g01 + g10 + g11 + 2) >> 2;
            const int b = (b00 + b01 + b10 + b11 + 2) >> 2;
            uv[0] = clamp8(((-26 * r - 87 * g + 112 * b + 128) >> 8) + 128);
            uv[1] = clamp8(((112 * r - 102 * g - 10 * b + 128) >> 8) + 128);
            s0 += 8;
            s1 += 8;
            y0 += 2;
            y1 += 2;
            uv += 2;
        }
    }
}

void nv12ToRgb32(const uint8_t *y, int yStride, const uint8_t *uv, int uvStride, int width, int height,
                 uint8_t *dst, int dstStride)
{
    for (int row = 0; row < height; ++row) {
        const uint8_t *yr = y + size_t(row) * yStride;
        const uint8_t *uvr = uv + size_t(row / 2) * uvStride;
        uint32_t *out = reinterpret_cast<uint32_t *>(dst + size_t(row) * dstStride);
        for (int col = 0; col < width; col += 2) {
            const int d = uvr[col] - 128;
            const int e = uvr[col + 1] - 128;
            const int rv = 459 * e + 128;
            const int gv = -55 * d - 136 * e + 128;
            const int bv = 541 * d + 128;
            for (int k = 0; k < 2; ++k) {
                const int c = 298 * (yr[col + k] - 16);
                out[col + k] = 0xFF000000u | (uint32_t(clamp8((c + rv) >> 8)) << 16)
                    | (uint32_t(clamp8((c + gv) >> 8)) << 8) | uint32_t(clamp8((c + bv) >> 8));
            }
        }
    }
}

} // namespace color
