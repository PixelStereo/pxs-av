#include "decklink_frames.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace pxs::av::decklink::detail {

std::string modeKey(uint32_t code)
{
    return {char((code >> 24) & 0xFF), char((code >> 16) & 0xFF), char((code >> 8) & 0xFF), char(code & 0xFF)};
}

uint32_t modeCode(const std::string &key)
{
    if (key.size() != 4) return 0;
    uint32_t code = 0;
    for (char c : key) code = (code << 8) | uint32_t(uint8_t(c));
    return code;
}

int timecodeRate(double fps)
{
    while (fps > 31) fps /= 2;
    if (fps < 24.5) return 24;
    return fps < 27.5 ? 25 : 30;
}

bool isValid(const Timecode &t, int rate)
{
    if (t.hours < 0 || t.hours > 23 || t.minutes < 0 || t.minutes > 59 || t.seconds < 0 || t.seconds > 59) return false;
    if (t.frames < 0 || t.frames >= rate) return false;
    // The numbers drop-frame skips
    return !(t.dropFrame && rate == 30 && t.seconds == 0 && t.frames < 2 && t.minutes % 10 != 0);
}

Timecode next(Timecode t, int rate)
{
    if (++t.frames >= rate) {
        t.frames = 0;
        if (++t.seconds >= 60) {
            t.seconds = 0;
            if (++t.minutes >= 60) {
                t.minutes = 0;
                if (++t.hours >= 24) t.hours = 0;
            }
            if (t.dropFrame && rate == 30 && t.minutes % 10 != 0) t.frames = 2;
        }
    }
    return t;
}

std::optional<Timecode> fromCard(Timecode t, double fps)
{
    const int rate = timecodeRate(fps);
    t.dropFrame = t.dropFrame && rate == 30;
    if (t.frames >= rate) t.frames /= 2;
    if (!isValid(t, rate)) return std::nullopt;
    return t;
}

std::optional<Stamper::Stamp> Stamper::stamp(const std::optional<Timecode> &picture, bool isNew, double fps)
{
    if (!picture) return std::nullopt;
    const bool high = fps > 30.5;
    Stamp s;
    if (isNew) {
        s.timecode = *picture;
        s.fieldMark = high && m_last && *m_last == s.timecode && !m_field;
    } else if (m_last) {
        if (high && !m_field) {
            s.timecode = *m_last;
            s.fieldMark = true;
        } else {
            s.timecode = next(*m_last, timecodeRate(fps));
        }
    } else {
        return std::nullopt;
    }
    m_last = s.timecode;
    m_field = s.fieldMark;
    return s;
}

void fillFrame(const Picture &p, uint8_t *out, int rowBytes, int width, int height, PixelFormat format,
               std::vector<uint8_t> &scratch)
{
    const bool bgra = format == PixelFormat::Bgra;
    if (p.data.empty() || p.width <= 0 || p.height <= 0) {
        // Black: opaque, or video-range Y' 16 with neutral chroma
        const char *black = bgra ? "\0\0\0\xff" : "\x80\x10\x80\x10";
        for (int y = 0; y < height; ++y) {
            uint8_t *row = out + std::ptrdiff_t(y) * rowBytes;
            for (int x = 0; x + 4 <= rowBytes; x += 4) std::memcpy(row + x, black, 4);
        }
        return;
    }
    const uint8_t *src = p.data.data();
    int stride = p.stride;
    if (p.width != width || p.height != height) {
        scratch.resize(size_t(width) * size_t(height) * 4);
        std::vector<int> xs(static_cast<size_t>(width));
        for (int x = 0; x < width; ++x) xs[size_t(x)] = std::min(p.width - 1, int((x + 0.5) * p.width / width));
        for (int y = 0; y < height; ++y) {
            const uint8_t *s = src + std::ptrdiff_t(std::min(p.height - 1, int((y + 0.5) * p.height / height))) * stride;
            uint8_t *d = scratch.data() + size_t(y) * size_t(width) * 4;
            for (int x = 0; x < width; ++x) std::memcpy(d + x * 4, s + xs[size_t(x)] * 4, 4);
        }
        src = scratch.data();
        stride = width * 4;
    }
    if (bgra) {
        for (int y = 0; y < height; ++y)
            std::memcpy(out + std::ptrdiff_t(y) * rowBytes, src + std::ptrdiff_t(y) * stride, size_t(width) * 4);
    } else {
        bgraToUyvy(src, stride, width, height, out, rowBytes);
    }
}

}  // namespace pxs::av::decklink::detail
