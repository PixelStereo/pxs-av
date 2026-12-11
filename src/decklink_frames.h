// What the DeckLink module does without the SDK (tested without a card): mode codes, timecode counting, and the picture
// written into a card's frame.
#pragma once

#include <pxs/av/decklink.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pxs::av::decklink::detail {

// A BMDDisplayMode and its four characters. modeCode: 0 when the key is not four characters.
std::string modeKey(uint32_t code);
uint32_t modeCode(const std::string &key);

// The timecode rate (24, 25 or 30) of pictures at `fps`: above 30 a second, the timecode counts pairs.
int timecodeRate(double fps);
bool isValid(const Timecode &timecode, int rate);
// One timecode frame later (drop-frame: two numbers skipped each minute but the tenth ones), wrapping at 24 hours.
Timecode next(Timecode timecode, int rate);
// What a card read, with pictures at `fps`: a frame number counted per picture above 30 is halved. nullopt: not a
// timecode.
std::optional<Timecode> fromCard(Timecode timecode, double fps);

// The timecode of each frame played out: the picture's when it is new, else one on. Above 30 pictures a second each
// timecode is played twice, the second time with the field mark (SMPTE 12-1).
class Stamper {
public:
    struct Stamp {
        Timecode timecode;
        bool fieldMark = false;
    };
    // `picture`: the latest picture's timecode; `isNew`: it was not stamped yet. nullopt: none to carry.
    std::optional<Stamp> stamp(const std::optional<Timecode> &picture, bool isNew, double fps);

private:
    std::optional<Timecode> m_last;
    bool m_field = false;
};

// A picture copied to be played out (Bgra rows).
struct Picture {
    std::vector<uint8_t> data;
    int width = 0;
    int height = 0;
    int stride = 0;
};
// The picture into a card's frame of `width` x `height`, Bgra or Uyvy: scaled to it (nearest pixel) when its size
// differs; black when there is none yet. `scratch` holds the scaled picture between calls.
void fillFrame(const Picture &picture, uint8_t *out, int rowBytes, int width, int height, PixelFormat format,
               std::vector<uint8_t> &scratch);

}  // namespace pxs::av::decklink::detail
