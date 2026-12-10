// A stand-in for the NDI runtime: the same functions, a "network" that is this process. A sender keeps its last frame; a
// receiver of its name gets each new one once.
#include "ndi_abi.h"

#include <cstring>
#include <map>
#include <string>
#include <vector>

#if defined(_WIN32)
#define FAKE extern "C" __declspec(dllexport)
#else
#define FAKE extern "C" __attribute__((visibility("default")))
#endif

using namespace pxs::av::ndi::abi;

namespace {
struct Send {
    std::string name;
    VideoFrameV2 frame{};
    std::vector<uint8_t> pixels;
    int serial = 0;
};
struct Recv {
    std::string name;
    int seen = 0;
};
std::map<std::string, Send *> senders;
std::vector<Source> found;
int outstanding = 0, flushes = 0, asyncSends = 0, bandwidth = -1;

void keep(Send *s, const VideoFrameV2 *f)
{
    s->frame = *f;
    s->pixels.assign(f->p_data, f->p_data + size_t(f->line_stride_in_bytes) * size_t(f->yres));
    ++s->serial;
}
}  // namespace

FAKE int fake_ndi_outstanding() { return outstanding; }
FAKE int fake_ndi_flushes() { return flushes; }
FAKE int fake_ndi_async_sends() { return asyncSends; }
FAKE int fake_ndi_bandwidth() { return bandwidth; }

FAKE bool NDIlib_initialize() { return true; }
FAKE void *NDIlib_send_create(const SendCreate *c)
{
    auto *s = new Send;
    s->name = c->p_ndi_name;
    senders[s->name] = s;
    return s;
}
FAKE void NDIlib_send_destroy(void *p)
{
    auto *s = static_cast<Send *>(p);
    senders.erase(s->name);
    delete s;
}
FAKE void NDIlib_send_send_video_v2(void *p, const VideoFrameV2 *f) { keep(static_cast<Send *>(p), f); }
FAKE void NDIlib_send_send_video_async_v2(void *p, const VideoFrameV2 *f)
{
    if (!f) {
        ++flushes;
        return;
    }
    ++asyncSends;
    keep(static_cast<Send *>(p), f);
}
FAKE int NDIlib_send_get_no_connections(void *, uint32_t) { return 1; }
FAKE void *NDIlib_find_create_v2(const FindCreate *) { return new int(0); }
FAKE void NDIlib_find_destroy(void *p) { delete static_cast<int *>(p); }
FAKE const Source *NDIlib_find_get_current_sources(void *, uint32_t *n)
{
    found.clear();
    for (const auto &s : senders) found.push_back({s.first.c_str(), nullptr});
    *n = uint32_t(found.size());
    return found.data();
}
FAKE void *NDIlib_recv_create_v3(const RecvCreateV3 *c)
{
    bandwidth = c->bandwidth;
    return new Recv{c->source_to_connect_to.p_ndi_name, 0};
}
FAKE void NDIlib_recv_destroy(void *p) { delete static_cast<Recv *>(p); }
FAKE int NDIlib_recv_capture_v2(void *p, VideoFrameV2 *out, void *, void *, uint32_t)
{
    auto *r = static_cast<Recv *>(p);
    const auto it = senders.find(r->name);
    if (it == senders.end() || it->second->serial == r->seen) return 0;
    r->seen = it->second->serial;
    *out = it->second->frame;
    out->p_data = new uint8_t[it->second->pixels.size()];
    std::memcpy(out->p_data, it->second->pixels.data(), it->second->pixels.size());
    out->timestamp = r->seen;
    ++outstanding;
    return kFrameVideo;
}
FAKE void NDIlib_recv_free_video_v2(void *, const VideoFrameV2 *f)
{
    delete[] f->p_data;
    --outstanding;
}
