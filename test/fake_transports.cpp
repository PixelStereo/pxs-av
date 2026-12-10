// NDI and OMT against the stand-in libraries: loading, discovery, sending and receiving, through the C++ and the C
// interfaces. No SDK, no network.
#include <pxs/av/ndi.h>
#include <pxs/av/omt.h>
#include <pxs/c/pxs_av.h>

#include "check.h"
#include "library.h"

#include <cstring>
#include <string>
#include <vector>

using namespace pxs::av;

static std::vector<uint8_t> pixels(16 * 4);

static VideoFrame frame(PixelFormat format)
{
    VideoFrame f;
    f.data = pixels.data();
    f.width = 4;
    f.height = 4;
    f.stride = 16;
    f.format = format;
    f.fpsN = 30000;
    f.fpsD = 1001;
    f.timestamp = 1234;
    return f;
}

static void transport(int kind, const char *folder)
{
    LoadOptions load;
    load.folder = folder;
    load.searchSystem = false;
    SenderOptions options;
    options.name = "Test";
    options.load = load;
    std::string error;
    auto sender = kind == PXS_AV_NDI ? ndi::createSender(options, &error) : omt::createSender(options, &error);
    if (!sender) std::printf("%s\n", error.c_str());
    CHECK(sender);
    if (!sender) return;
    auto finder = kind == PXS_AV_NDI ? ndi::createFinder(load) : omt::createFinder(load);
    CHECK(finder && finder->sources().size() == 1 && finder->sources()[0].id == "Test");
    ReceiverOptions r;
    r.load = load;
    auto receiver = kind == PXS_AV_NDI ? ndi::createReceiver("Test", r) : omt::createReceiver("Test", r);
    CHECK(receiver);
    if (!receiver) return;
    CHECK(receiver->capture(0) == nullptr);  // nothing sent yet

    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = uint8_t(i);
    VideoFrame sent = frame(PixelFormat::Bgra);
    CHECK(sender->send(sent));
    CHECK(sender->receivers() == 1);
    const VideoFrame *got = receiver->capture(10);
    CHECK(got);
    if (got) {
        CHECK(got->width == 4 && got->height == 4 && got->stride == 16 && got->format == PixelFormat::Bgra);
        CHECK(got->fpsN == 30000 && got->fpsD == 1001);
        CHECK(std::memcmp(got->data, pixels.data(), pixels.size()) == 0);
        // NDI has both times; OMT one
        if (kind == PXS_AV_NDI) CHECK(got->timecode == kNoTimecode);
        else CHECK(got->timestamp == 1234);
    }
    sent.timecode = 36000000000;  // one hour
    CHECK(sender->send(sent));
    got = receiver->capture(10);
    CHECK(got && (kind == PXS_AV_NDI ? got->timecode : got->timestamp) == 36000000000);
    CHECK(sender->send(frame(PixelFormat::Uyvy)));
    got = receiver->capture(10);
    CHECK(got && got->format == PixelFormat::Uyvy);

    CHECK(!sender->send(frame(PixelFormat::V210)));
    VideoFrame bad = frame(PixelFormat::Bgra);
    bad.stride = 3;
    CHECK(!sender->send(bad));
    bad = frame(PixelFormat::Bgra);
    bad.data = nullptr;
    CHECK(!sender->send(bad));
    if (kind == PXS_AV_OMT) CHECK(!sender->send(frame(PixelFormat::Rgba)));
    sender.reset();
    CHECK(finder->sources().empty());

    // The same through C
    CHECK(pxs_av_runtime(kind, folder) == PXS_AV_OK);
    const pxs_av_sender_options so{"From C", folder, 0, 0, 0};
    pxs_av_sender *s = pxs_av_sender_new(kind, &so);
    pxs_av_finder *f = pxs_av_finder_new(kind, folder);
    CHECK(s && f);
    CHECK(pxs_av_finder_update(f) == 1 && std::string(pxs_av_finder_source_id(f, 0)) == "From C");
    CHECK(pxs_av_finder_source_id(f, 1) == nullptr);
    pxs_av_receiver *rc = pxs_av_receiver_new(kind, "From C", PXS_AV_BGRA, folder);
    const pxs_av_frame out{pixels.data(), 4, 4, 16, PXS_AV_BGRA, 25, 1, 7, PXS_AV_NO_TIMECODE};
    pxs_av_frame in{};
    CHECK(rc && pxs_av_receiver_capture(rc, 0, &in) == 0);
    CHECK(pxs_av_sender_send(s, &out) == PXS_AV_OK);
    CHECK(pxs_av_receiver_capture(rc, 10, &in) == 1 && in.width == 4 && in.format == PXS_AV_BGRA && in.fps_n == 25);
    pxs_av_frame wrong = out;
    wrong.format = 99;
    CHECK(pxs_av_sender_send(s, &wrong) == PXS_AV_ERR_ARGUMENT);
    CHECK(pxs_av_sender_send(nullptr, &out) == PXS_AV_ERR_ARGUMENT);
    pxs_av_receiver_free(rc);
    pxs_av_finder_free(f);
    pxs_av_sender_free(s);
}

int main()
{
    transport(PXS_AV_NDI, FAKE_NDI_DIR);
    transport(PXS_AV_OMT, FAKE_OMT_DIR);

    // NDI asynchronous sending, and every received frame given back
    LoadOptions load;
    load.folder = FAKE_NDI_DIR;
    load.searchSystem = false;
    const Runtime ndiRuntime = ndi::runtime(load);
    CHECK(ndiRuntime.ok);
    CHECK(ndi::locate(load) == ndiRuntime.path);  // the file that was loaded, found without loading
    void *fake = detail::openLibrary(ndiRuntime.path, nullptr);
    int (*outstanding)() = nullptr, (*flushes)() = nullptr, (*asyncSends)() = nullptr, (*bandwidth)() = nullptr;
    CHECK(detail::resolve(fake, "fake_ndi_outstanding", outstanding) && detail::resolve(fake, "fake_ndi_flushes", flushes)
          && detail::resolve(fake, "fake_ndi_async_sends", asyncSends)
          && detail::resolve(fake, "fake_ndi_bandwidth", bandwidth));
    ReceiverOptions receiving;
    receiving.load = load;
    CHECK(ndi::createReceiver("x", receiving) && bandwidth() == 100);
    receiving.lowBandwidth = true;
    CHECK(ndi::createReceiver("x", receiving) && bandwidth() == 0);
    SenderOptions options;
    options.load = load;
    options.async = true;
    auto sender = ndi::createSender(options);
    sender->send(frame(PixelFormat::Bgra));
    sender->flush();
    CHECK(asyncSends() == 1 && flushes() == 1);
    CHECK(outstanding() == 0);
    return done();
}
