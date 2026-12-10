// No runtime library: a clear error, nothing else.
#include <pxs/av/ndi.h>
#include <pxs/av/omt.h>
#include <pxs/c/pxs_av.h>

#include "check.h"

#include <cstring>
#include <string>

using namespace pxs::av;

int main()
{
    LoadOptions load;
    load.folder = "/nonexistent-pxs-av";
    load.searchSystem = false;
    SenderOptions options;
    options.load = load;
    std::string error;
    CHECK(!ndi::createSender(options, &error) && !error.empty());
    error.clear();
    CHECK(!ndi::createFinder(load, &error) && !error.empty());
    error.clear();
    CHECK(!omt::createSender(options, &error) && !error.empty());
    CHECK(!ndi::runtime(load).ok && !omt::runtime(load).ok);
    CHECK(ndi::locate(load).empty() && omt::locate(load).empty());
    ReceiverOptions r;
    r.load = load;
    CHECK(!ndi::createReceiver("x", r) && !omt::createReceiver("x", r));
    CHECK(pxs_av_api_version() == PXS_AV_API_VERSION);
    CHECK(pxs_av_sender_new(PXS_AV_NDI, nullptr) == nullptr && std::strlen(pxs_av_last_error()) > 0);
    CHECK(pxs_av_receiver_new(99, "x", 0, nullptr) == nullptr);
    CHECK(pxs_av_runtime(99, nullptr) == PXS_AV_ERR_UNAVAILABLE);
    pxs_av_sender_free(nullptr);
    pxs_av_receiver_free(nullptr);
    pxs_av_finder_free(nullptr);
    return done();
}
