// The ring, and the streams on miniaudio's silent device: no sound card needed.
#include <pxs/av/audio.h>
#include <pxs/c/pxs_av.h>

#include "check.h"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace pxs::av::audio;

static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main()
{
    {
        Ring ring(2, 8, 4);
        std::vector<float> in(20), out(20, -1.f);
        for (size_t i = 0; i < in.size(); ++i) in[i] = float(i);
        CHECK(ring.write(in.data(), 3) == 3);
        CHECK(ring.read(out.data(), 2) == 2 && out[0] == 0 && out[3] == 3);
        CHECK(ring.read(out.data(), 3) == 1 && out[0] == 4 && out[1] == 5 && out[2] == 0 && ring.underruns() == 1);
        CHECK(ring.write(in.data(), 10) == 8 && ring.overruns() == 1);  // what does not fit is dropped
        // Late: the oldest go, the four newest of the eight queued stay
        CHECK(ring.read(out.data(), 1) == 1 && out[0] == 8 && ring.queued() == 3);
        for (int turn = 0; turn < 50; ++turn) {  // around the end of the buffer
            ring.read(out.data(), 8);
            CHECK(ring.write(in.data(), 3) == 3);
            CHECK(ring.read(out.data(), 3) == 3 && out[0] == 0 && out[5] == 5);
        }
    }
    CHECK(!devices(Direction::Output, nullptr, true).empty());
    CHECK(!devices(Direction::Input, nullptr, true).empty());
    StreamOptions options;
    options.nullBackend = true;
    std::atomic<int> played{0}, captured{0};
    std::string error;
    {
        auto out = openOutput(options, [&](float *, int n) { played += n; }, &error);
        auto in = openInput(options, [&](const float *, int n) { captured += n; }, &error);
        CHECK(out && in && !out->deviceName().empty());
        wait(300);
    }
    CHECK(played > 0 && captured > 0);
    const int after = played;
    wait(100);
    CHECK(played == after);  // no callback once destroyed
    options.device = "no such device";
    CHECK(!openOutput(options, [](float *, int) {}, &error) && !error.empty());
    options.device.clear();
    options.channels = 0;
    CHECK(!openInput(options, [](const float *, int) {}, &error));

    pxs_av_audio_options o{};
    o.null_backend = 1;
    pxs_av_audio *in = pxs_av_audio_open(PXS_AV_INPUT, &o), *out = pxs_av_audio_open(PXS_AV_OUTPUT, &o);
    CHECK(in && out);
    wait(200);
    std::vector<float> samples(960);
    CHECK(pxs_av_audio_read(in, samples.data(), 480) == 480);
    CHECK(pxs_av_audio_write(out, samples.data(), 480) == 480);
    CHECK(pxs_av_audio_write(in, samples.data(), 1) == PXS_AV_ERR_ARGUMENT);
    pxs_av_audio_free(in);
    pxs_av_audio_free(out);
    // An output takes no more than its buffer: nothing accepted is dropped
    o.buffer_frames = 1024;
    out = pxs_av_audio_open(PXS_AV_OUTPUT, &o);
    std::vector<float> much(4096 * 2);
    const int taken = out ? pxs_av_audio_write(out, much.data(), 4096) : 0;
    CHECK(taken > 0 && taken <= 1024);
    pxs_av_audio_free(out);
    pxs_av_devices *list = pxs_av_devices_new(PXS_AV_OUTPUT, 1);
    CHECK(list && pxs_av_devices_count(list) > 0 && pxs_av_devices_name(list, 0));
    pxs_av_devices_free(list);
    return done();
}
