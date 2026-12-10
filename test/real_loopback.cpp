// With the real runtimes, on this machine: a sender found on the network, and its picture received. Run when
// PXS_AV_NDI_RUNTIME / PXS_AV_OMT_RUNTIME name the folder of the runtime; skipped otherwise.
#include <pxs/av/ndi.h>
#include <pxs/av/omt.h>

#include "check.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace pxs::av;
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv)
{
    const bool isNdi = argc > 1 && std::string(argv[1]) == "ndi";
    const char *folder = std::getenv(isNdi ? "PXS_AV_NDI_RUNTIME" : "PXS_AV_OMT_RUNTIME");
    if (!folder || !*folder) return kSkipped;
    SenderOptions options;
    options.name = "pxs-av loopback " + std::to_string(Clock::now().time_since_epoch().count() % 100000);
    options.load.folder = folder;
    options.load.searchSystem = false;
    std::string error;
    auto sender = isNdi ? ndi::createSender(options, &error) : omt::createSender(options, &error);
    if (!sender) {
        std::printf("%s\n", error.c_str());
        return 1;
    }
    std::atomic<bool> quit{false};
    std::thread sending([&] {
        std::vector<uint8_t> picture(640 * 360 * 4);
        for (size_t i = 0; i < picture.size(); i += 4) picture[i] = 40, picture[i + 1] = 120, picture[i + 2] = 200, picture[i + 3] = 255;
        VideoFrame f;
        f.data = picture.data();
        f.width = 640, f.height = 360, f.stride = 640 * 4, f.format = PixelFormat::Bgra, f.fpsN = 30;
        while (!quit) {
            f.timestamp += 333333;
            sender->send(f);
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
    });
    auto finder = isNdi ? ndi::createFinder(options.load) : omt::createFinder(options.load);
    CHECK(finder);
    std::string id;
    for (const auto end = Clock::now() + std::chrono::seconds(15); finder && id.empty() && Clock::now() < end;) {
        for (const Source &s : finder->sources())
            if (s.id.find(options.name) != std::string::npos) id = s.id;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    CHECK(!id.empty());
    if (!id.empty()) {
        ReceiverOptions r;
        r.load = options.load;
        auto receiver = isNdi ? ndi::createReceiver(id, r) : omt::createReceiver(id, r);
        CHECK(receiver);
        const VideoFrame *got = nullptr;
        for (const auto end = Clock::now() + std::chrono::seconds(15); receiver && !got && Clock::now() < end;)
            got = receiver->capture(100);
        CHECK(got);
        if (got) {
            CHECK(got->width == 640 && got->height == 360);
            CHECK(got->format == PixelFormat::Bgra || got->format == PixelFormat::Bgrx);
            const uint8_t *p = got->data + 180 * got->stride + 320 * 4;  // lossy codecs: close
            std::printf("received %dx%d, centre %d %d %d\n", got->width, got->height, p[0], p[1], p[2]);
            CHECK(std::abs(p[0] - 40) < 8 && std::abs(p[1] - 120) < 8 && std::abs(p[2] - 200) < 8);
        }
    }
    quit = true;
    sending.join();
    return done();
}
