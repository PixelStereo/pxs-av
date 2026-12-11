// DeckLink without a card: the timecode counting, the mode codes, the picture written into a card's frame, and what the
// module says of a port that is not there. With a card, on request: `input` captures, `output` plays colour bars, from
// the port PXS_AV_DECKLINK_INPUT / PXS_AV_DECKLINK_OUTPUT names (empty: the first one).
#include <pxs/av/decklink.h>

#include "check.h"
#include "decklink_frames.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

using namespace pxs::av;
using namespace pxs::av::decklink;
using detail::Stamper;

namespace {

Timecode tc(int h, int m, int s, int f, bool drop = false) { return Timecode{h, m, s, f, drop}; }

void counting()
{
    CHECK(detail::timecodeRate(23.976) == 24 && detail::timecodeRate(25) == 25 && detail::timecodeRate(29.97) == 30);
    CHECK(detail::timecodeRate(50) == 25 && detail::timecodeRate(59.94) == 30 && detail::timecodeRate(60) == 30);

    CHECK(detail::next(tc(0, 0, 0, 24), 25) == tc(0, 0, 1, 0));
    CHECK(detail::next(tc(23, 59, 59, 24), 25) == tc(0, 0, 0, 0));
    CHECK(detail::next(tc(0, 0, 59, 29, true), 30) == tc(0, 1, 0, 2, true));
    CHECK(detail::next(tc(0, 9, 59, 29, true), 30) == tc(0, 10, 0, 0, true));
    CHECK(detail::next(tc(0, 0, 59, 29), 30) == tc(0, 1, 0, 0));

    CHECK(detail::isValid(tc(0, 10, 0, 0, true), 30) && !detail::isValid(tc(0, 1, 0, 1, true), 30));
    CHECK(!detail::isValid(tc(24, 0, 0, 0), 25) && !detail::isValid(tc(0, 0, 0, 25), 25));

    // Above 30 pictures a second a card may count pictures: halved
    CHECK(detail::fromCard(tc(1, 2, 3, 49), 50) == tc(1, 2, 3, 24));
    CHECK(detail::fromCard(tc(1, 2, 3, 24), 50) == tc(1, 2, 3, 24));
    CHECK(detail::fromCard(tc(1, 2, 3, 12, true), 25) == tc(1, 2, 3, 12));  // no drop-frame at 25
    CHECK(!detail::fromCard(tc(99, 0, 0, 0), 25));

    const uint32_t hp25 = 0x48703235;  // 'Hp25'
    CHECK(detail::modeKey(hp25) == "Hp25" && detail::modeCode("Hp25") == hp25 && detail::modeCode("Hp") == 0);
}

void stamping()
{
    Stamper s;
    CHECK(!s.stamp(std::nullopt, true, 25));
    CHECK(!s.stamp(tc(1, 0, 0, 0), false, 25));  // nothing stamped yet
    CHECK(s.stamp(tc(1, 0, 0, 0), true, 25)->timecode == tc(1, 0, 0, 0));
    CHECK(s.stamp(tc(1, 0, 0, 0), false, 25)->timecode == tc(1, 0, 0, 1));  // the picture repeated: counted on
    CHECK(s.stamp(tc(1, 0, 0, 9), true, 25)->timecode == tc(1, 0, 0, 9));

    Stamper high;  // 50p: each timecode twice, the second with the field mark
    auto a = high.stamp(tc(1, 0, 0, 0), true, 50);
    auto b = high.stamp(tc(1, 0, 0, 0), false, 50);
    auto c = high.stamp(tc(1, 0, 0, 0), false, 50);
    CHECK(a && !a->fieldMark && b && b->fieldMark && b->timecode == a->timecode);
    CHECK(c && !c->fieldMark && c->timecode == tc(1, 0, 0, 1));
    auto d = high.stamp(tc(1, 0, 0, 1), true, 50);  // the same one sent again: the pair's second
    CHECK(d && d->fieldMark);
}

void filling()
{
    std::vector<uint8_t> scratch, out(16 * 2, 0x55);
    detail::Picture none;
    detail::fillFrame(none, out.data(), 16, 4, 2, PixelFormat::Bgra, scratch);
    CHECK(out[0] == 0 && out[3] == 255 && out[31] == 255);
    std::vector<uint8_t> yuv(8 * 2, 0x55);
    detail::fillFrame(none, yuv.data(), 8, 4, 2, PixelFormat::Uyvy, scratch);
    CHECK(yuv[0] == 128 && yuv[1] == 16 && yuv[14] == 128 && yuv[15] == 16);

    // 2 x 1 (a blue pixel, a red one) scaled to 4 x 2
    detail::Picture p;
    p.data = {255, 0, 0, 255, 0, 0, 255, 255};
    p.width = 2;
    p.height = 1;
    p.stride = 8;
    detail::fillFrame(p, out.data(), 16, 4, 2, PixelFormat::Bgra, scratch);
    CHECK(out[0] == 255 && out[4] == 255 && out[10] == 255 && out[14] == 255 && out[16] == 255 && out[26] == 255);
    std::vector<uint8_t> expected(8 * 2);
    bgraToUyvy(out.data(), 16, 4, 2, expected.data(), 8);
    detail::fillFrame(p, yuv.data(), 8, 4, 2, PixelFormat::Uyvy, scratch);
    CHECK(yuv == expected);
}

// Holds whether or not the machine has the driver and a card; nothing is opened on a real port
void noSuchPort()
{
    const int before = lookups();
    outputPorts();
    inputPorts();
    outputPorts();
    CHECK(lookups() == before + 1);
    rescan();
    inputPorts();
    CHECK(lookups() == before + 2);
    CHECK(outputModes("no such port").empty());
    std::string error;
    CHECK(!createOutput({"no such port", ""}, &error) && !error.empty());
    error.clear();
    CHECK(!openInput("no such port", [](const InputFrame &) {}, &error) && !error.empty());
    error.clear();
    CHECK(!openInput("", nullptr, &error) && !error.empty());
}

int input(const std::string &port)
{
    std::printf("driver %s\n", driverVersion().c_str());
    for (const Source &p : inputPorts()) std::printf("input %s \"%s\"\n", p.id.c_str(), p.name.c_str());
    std::atomic<int> frames{0}, pictures{0}, timecodes{0};
    std::string error;
    auto count = [&](const InputFrame &f) {
        ++frames;
        if (f.video.data) ++pictures;
        if (f.timecode) ++timecodes;
    };
    auto in = openInput(port, count, &error);
    CHECK(in != nullptr);
    if (!in) {
        std::printf("%s\n", error.c_str());
        return done();
    }
    auto second = openInput(port, count, &error);  // shares the port's capture
    CHECK(second != nullptr);
    std::this_thread::sleep_for(std::chrono::seconds(3));
    const InputStatus s = in->status();
    std::printf("%s: mode \"%s\", signal %d, %d frames, %d pictures, %d timecodes (two listeners)\n", s.port.c_str(),
                s.mode.c_str(), int(s.signal), frames.load(), pictures.load(), timecodes.load());
    CHECK(s.receiving && frames > 0);
    second.reset();
    in.reset();
    CHECK(openInput(port, count, &error) != nullptr);  // the port was freed
    return done();
}

int output(const std::string &port)
{
    std::printf("driver %s\n", driverVersion().c_str());
    for (const Source &p : outputPorts()) {
        const auto modes = outputModes(p.id);
        std::printf("output %s \"%s\": %zu modes\n", p.id.c_str(), p.name.c_str(), modes.size());
    }
    std::string error;
    auto out = createOutput({port, ""}, &error);
    CHECK(out != nullptr);
    if (!out) {
        std::printf("%s\n", error.c_str());
        return done();
    }
    // 75 % colour bars, 1080p25
    std::vector<uint8_t> bars(1920 * 1080 * 4);
    for (int y = 0; y < 1080; ++y)
        for (int x = 0; x < 1920; ++x) {
            const int bar = 7 - x * 8 / 1920;
            uint8_t *p = &bars[size_t(y * 1920 + x) * 4];
            p[0] = bar & 1 ? 191 : 0;
            p[1] = bar & 4 ? 191 : 0;
            p[2] = bar & 2 ? 191 : 0;
            p[3] = 255;
        }
    VideoFrame frame;
    frame.data = bars.data();
    frame.width = 1920;
    frame.height = 1080;
    frame.stride = 1920 * 4;
    frame.format = PixelFormat::Bgra;
    frame.fpsN = 25;
    Timecode t = tc(10, 0, 0, 0);
    for (int i = 0; i < 125; ++i, t = detail::next(t, 25)) {
        const bool sent = out->send(frame, &t);
        CHECK(sent);
        if (!sent) break;  // the status says why
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    const OutputStatus s = out->status();
    std::printf("%s: playing %d, mode %s, %s, %d late %s\n", s.port.c_str(), int(s.playing), s.mode.name.c_str(),
                s.format == PixelFormat::Bgra ? "BGRA" : "UYVY", s.late, s.error.c_str());
    CHECK(s.playing && s.error.empty());
    return done();
}

}  // namespace

int main(int argc, char **argv)
{
    if (argc > 1) {
        const bool in = std::strcmp(argv[1], "input") == 0;
        const char *port = std::getenv(in ? "PXS_AV_DECKLINK_INPUT" : "PXS_AV_DECKLINK_OUTPUT");
        if (!port) return kSkipped;
        return in ? input(port) : output(port);
    }
    counting();
    stamping();
    filling();
    noSuchPort();
    return done();
}
