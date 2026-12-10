// Pixel conversions of professional video, and the choice of a card's display mode. Pure functions.
// Rows run from the top down. Y'CbCr is video range, BT.709, or BT.601 below 720 lines.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pxs::av {

// BGRA to 8-bit 4:2:2 ('2vuy': Cb Y0 Cr Y1); a pair of pixels shares the mean of their chroma.
void bgraToUyvy(const uint8_t *bgra, int stride, int width, int height, uint8_t *out, int outStride);
// 8-bit 4:2:2 and 10-bit 4:2:2 ('v210': six pixels in four little-endian words) to RGBA.
void uyvyToRgba(const uint8_t *uyvy, int stride, int width, int height, uint8_t *out, int outStride);
void v210ToRgba(const uint8_t *v210, int stride, int width, int height, uint8_t *out, int outStride);
// A v210 row is whole blocks of 48 pixels (the DeckLink SDK's rule).
inline int v210RowBytes(int width) { return ((width + 47) / 48) * 128; }

struct DisplayMode {
    std::string key;   // the card's code, four characters ("Hp25")
    std::string name;  // "1080p25"
    int width = 0;
    int height = 0;
    double fps = 0;  // frames (an interlaced mode: its frames, two fields each)
    bool interlaced = false;
};
// The mode for a picture of this size and rate: the same size, progressive first, the closest rate; else 1920x1080;
// else the first one. nullptr: no mode.
const DisplayMode *bestMode(const std::vector<DisplayMode> &modes, int width, int height, double fps);

}  // namespace pxs::av
