#include <pxs/av/convert.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace pxs::av {

void bgraToUyvy(const uint8_t *bgra, int stride, int width, int height, uint8_t *out, int outStride)
{
    // Video range: Y' 16 to 235, Cb Cr 16 to 240 around 128 (coefficients in 1/256ths, as integers)
    const bool hd = height >= 720;
    const int yr = hd ? 47 : 66, yg = hd ? 157 : 129, yb = hd ? 16 : 25;  // Y'  = (yr R + yg G + yb B) / 256 + 16
    const int ur = hd ? -26 : -38, ug = hd ? -87 : -74, ub = 112;         // Cb
    const int vr = 112, vg = hd ? -102 : -94, vb = hd ? -10 : -18;        // Cr
    auto clamp8 = [](int v) { return uint8_t(std::clamp(v, 0, 255)); };
    for (int y = 0; y < height; ++y) {
        const uint8_t *s = bgra + std::ptrdiff_t(y) * stride;
        uint8_t *d = out + std::ptrdiff_t(y) * outStride;
        for (int x = 0; x + 1 < width; x += 2, s += 8, d += 4) {
            const int b0 = s[0], g0 = s[1], r0 = s[2], b1 = s[4], g1 = s[5], r1 = s[6];
            const int r = r0 + r1, g = g0 + g1, b = b0 + b1;  // the pair's chroma: their mean
            d[0] = clamp8(((ur * r + ug * g + ub * b + 256) >> 9) + 128);
            d[1] = clamp8(((yr * r0 + yg * g0 + yb * b0 + 128) >> 8) + 16);
            d[2] = clamp8(((vr * r + vg * g + vb * b + 256) >> 9) + 128);
            d[3] = clamp8(((yr * r1 + yg * g1 + yb * b1 + 128) >> 8) + 16);
        }
        if (width & 1) {  // an odd width: the last pixel with itself
            const int b0 = s[0], g0 = s[1], r0 = s[2];
            d[0] = clamp8(((ur * r0 + ug * g0 + ub * b0 + 128) >> 8) + 128);
            d[1] = d[3] = clamp8(((yr * r0 + yg * g0 + yb * b0 + 128) >> 8) + 16);
            d[2] = clamp8(((vr * r0 + vg * g0 + vb * b0 + 128) >> 8) + 128);
        }
    }
}

namespace {
// Video range to full: R' = 1.164 Y' + 1.793 Cr ... (BT.709; BT.601 below 720 lines), in 1/1024ths. `bits`: 8 or 10
// (the 10-bit samples: their offsets four times larger, the result back to 8 bits)
struct YcbcrToRgb {
    int ky = 1192, kr, kgb, kgr, kb, yOff, cOff, shift, round;
    YcbcrToRgb(int height, int bits)
    {
        const bool hd = height >= 720;
        kr = hd ? 1836 : 1634;
        kgb = hd ? 218 : 401;
        kgr = hd ? 546 : 833;
        kb = hd ? 2163 : 2066;
        yOff = 16 << (bits - 8);
        cOff = 128 << (bits - 8);
        shift = 10 + bits - 8;
        round = 1 << (shift - 1);
    }
    void operator()(int y, int cb, int cr, uint8_t *rgba) const
    {
        const int l = ky * (y - yOff) + round, u = cb - cOff, v = cr - cOff;
        rgba[0] = uint8_t(std::clamp((l + kr * v) >> shift, 0, 255));
        rgba[1] = uint8_t(std::clamp((l - kgb * u - kgr * v) >> shift, 0, 255));
        rgba[2] = uint8_t(std::clamp((l + kb * u) >> shift, 0, 255));
        rgba[3] = 255;
    }
};
}  // namespace

void uyvyToRgba(const uint8_t *uyvy, int stride, int width, int height, uint8_t *out, int outStride)
{
    const YcbcrToRgb rgb(height, 8);
    for (int y = 0; y < height; ++y) {
        const uint8_t *s = uyvy + std::ptrdiff_t(y) * stride;
        uint8_t *d = out + std::ptrdiff_t(y) * outStride;
        int x = 0;
        for (; x + 1 < width; x += 2, s += 4, d += 8) {
            rgb(s[1], s[0], s[2], d);
            rgb(s[3], s[0], s[2], d + 4);
        }
        if (x < width) rgb(s[1], s[0], s[2], d);  // an odd width: the last pixel of its pair
    }
}

void v210ToRgba(const uint8_t *v210, int stride, int width, int height, uint8_t *out, int outStride)
{
    const YcbcrToRgb rgb(height, 10);
    auto word = [](const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; };
    for (int y = 0; y < height; ++y) {
        const uint8_t *s = v210 + std::ptrdiff_t(y) * stride;
        uint8_t *d = out + std::ptrdiff_t(y) * outStride;
        // Each block of 16 bytes: six pixels. Its samples in order: Cb0 Y0 Cr0 | Y1 Cb2 Y2 | Cr2 Y3 Cb4 | Y4 Cr4 Y5
        for (int x = 0; x < width; x += 6, s += 16) {
            int v[12];
            for (int k = 0; k < 4; ++k) {
                const uint32_t w = word(s + 4 * k);
                v[3 * k] = int(w & 0x3FF);
                v[3 * k + 1] = int((w >> 10) & 0x3FF);
                v[3 * k + 2] = int((w >> 20) & 0x3FF);
            }
            const int ys[6] = {v[1], v[3], v[5], v[7], v[9], v[11]};
            const int cbs[3] = {v[0], v[4], v[8]}, crs[3] = {v[2], v[6], v[10]};
            for (int k = 0; k < 6 && x + k < width; ++k) rgb(ys[k], cbs[k / 2], crs[k / 2], d + std::ptrdiff_t(x + k) * 4);
        }
    }
}

const DisplayMode *bestMode(const std::vector<DisplayMode> &modes, int width, int height, double fps)
{
    auto pick = [&](int w, int h) -> const DisplayMode * {
        // Progressive first, then the closest rate (a whole rate before its 1000/1001 neighbour)
        auto cost = [&](const DisplayMode &m) {
            return (m.interlaced ? 1000.0 : 0.0) + std::abs(m.fps - fps) + (std::abs(m.fps - std::round(m.fps)) > 0.01 ? 0.05 : 0.0);
        };
        const DisplayMode *best = nullptr;
        for (const DisplayMode &m : modes)
            if (m.width == w && m.height == h && (!best || cost(m) < cost(*best))) best = &m;
        return best;
    };
    if (const DisplayMode *m = pick(width, height)) return m;
    if (const DisplayMode *m = pick(1920, 1080)) return m;
    return modes.empty() ? nullptr : &modes.front();
}

}  // namespace pxs::av
