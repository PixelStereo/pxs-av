// The pixel conversions and the choice of a display mode.
#include <pxs/av/convert.h>
#include <pxs/av/video.h>

#include "check.h"

#include <cstdlib>
#include <vector>

using namespace pxs::av;

static bool near(const uint8_t *p, int r, int g, int b, int by)
{
    return std::abs(p[0] - r) <= by && std::abs(p[1] - g) <= by && std::abs(p[2] - b) <= by && p[3] == 255;
}
static std::vector<uint8_t> repeatRow(const std::vector<uint8_t> &row, int rows)
{
    std::vector<uint8_t> out;
    for (int y = 0; y < rows; ++y) out.insert(out.end(), row.begin(), row.end());
    return out;
}
// 10-bit samples as v210 words: Cb Y Cr | Y Cb Y | Cr Y Cb | Y Cr Y
static std::vector<uint8_t> packV210(const std::vector<uint32_t> &samples, int width)
{
    std::vector<uint8_t> out(size_t(v210RowBytes(width)), 0);
    for (size_t i = 0; i < samples.size(); ++i) {
        const uint32_t v = samples[i] << (10 * (i % 3));
        for (size_t b = 0; b < 4; ++b) out[i / 3 * 4 + b] |= uint8_t(v >> (8 * b));
    }
    return out;
}

int main()
{
    std::vector<uint8_t> out(16 * 1080);
    // White and black
    const auto grey = repeatRow({128, 235, 128, 16, 128, 16, 128, 235}, 1080);
    uyvyToRgba(grey.data(), 8, 4, 1080, out.data(), 16);
    CHECK(near(out.data(), 255, 255, 255, 0) && near(&out[4], 0, 0, 0, 0) && near(&out[8], 0, 0, 0, 0) && near(&out[12], 255, 255, 255, 0));
    // Red, in the two colour spaces
    const auto hd = repeatRow({102, 63, 240, 63}, 1080), sd = repeatRow({90, 81, 240, 81}, 576);
    uyvyToRgba(hd.data(), 4, 2, 1080, out.data(), 8);
    CHECK(near(out.data(), 255, 0, 0, 2) && near(&out[4], 255, 0, 0, 2));
    uyvyToRgba(sd.data(), 4, 2, 576, out.data(), 8);
    CHECK(near(out.data(), 255, 0, 0, 2));
    // RGB to 4:2:2 and back, pairs of one colour
    const int colours[][3] = {{255, 255, 255}, {0, 0, 0}, {200, 30, 60}, {10, 180, 90}, {40, 60, 220}};
    for (int height : {576, 1080}) {
        for (const auto &c : colours) {
            std::vector<uint8_t> bgra;
            for (int i = 0; i < 2 * height; ++i)
                bgra.insert(bgra.end(), {uint8_t(c[2]), uint8_t(c[1]), uint8_t(c[0]), 255});
            std::vector<uint8_t> uyvy(size_t(4 * height)), back(size_t(8 * height));
            bgraToUyvy(bgra.data(), 8, 2, height, uyvy.data(), 4);
            uyvyToRgba(uyvy.data(), 4, 2, height, back.data(), 8);
            CHECK(near(back.data(), c[0], c[1], c[2], 3) && near(&back[4], c[0], c[1], c[2], 3));
        }
    }
    // An odd width: the last pixel on its own
    const auto odd = repeatRow({128, 126, 128, 126, 128, 235, 128, 0}, 1080);
    uyvyToRgba(odd.data(), 8, 3, 1080, out.data(), 12);
    CHECK(near(out.data(), 128, 128, 128, 1) && near(&out[8], 255, 255, 255, 0));
    // v210: black, white, then red
    const auto ten = repeatRow(packV210({512, 64, 512, 940, 408, 252, 960, 252, 408, 252, 960, 252}, 6), 1080);
    std::vector<uint8_t> rgba(size_t(24 * 1080));
    v210ToRgba(ten.data(), v210RowBytes(6), 6, 1080, rgba.data(), 24);
    CHECK(near(rgba.data(), 0, 0, 0, 0) && near(&rgba[4], 255, 255, 255, 0) && near(&rgba[8], 255, 0, 0, 2));
    CHECK(v210RowBytes(6) == 128 && v210RowBytes(1920) == 5120);

    const std::vector<DisplayMode> modes = {
        {"Hi50", "1080i50", 1920, 1080, 25, true},    {"Hp25", "1080p25", 1920, 1080, 25, false},
        {"Hp29", "1080p29.97", 1920, 1080, 29.97, false}, {"Hp30", "1080p30", 1920, 1080, 30, false},
        {"hp50", "720p50", 1280, 720, 50, false}};
    CHECK(bestMode(modes, 1920, 1080, 25)->key == "Hp25");
    CHECK(bestMode(modes, 1920, 1080, 60)->key == "Hp30");
    CHECK(bestMode(modes, 1280, 720, 60)->key == "hp50");
    CHECK(bestMode(modes, 1000, 500, 25)->key == "Hp25");
    CHECK(bestMode({}, 1920, 1080, 25) == nullptr);

    uint8_t px[8] = {};
    VideoFrame f;
    CHECK(!isValid(f));
    f.data = px, f.width = 2, f.height = 1, f.stride = 8, f.format = PixelFormat::Bgra;
    CHECK(isValid(f));
    f.stride = 7;
    CHECK(!isValid(f));
    f.stride = 8, f.fpsD = 0;
    CHECK(!isValid(f));
    CHECK(minimumStride(PixelFormat::Uyvy, 3) == 8);
    return done();
}
