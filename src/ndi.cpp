#include <pxs/av/ndi.h>

#include "library.h"
#include "ndi_abi.h"

#include <mutex>

namespace pxs::av::ndi {
namespace {

struct Api {
    Runtime state;
    bool (*initialize)() = nullptr;
    void *(*send_create)(const abi::SendCreate *) = nullptr;
    void (*send_destroy)(void *) = nullptr;
    void (*send_video_v2)(void *, const abi::VideoFrameV2 *) = nullptr;
    void (*send_video_async_v2)(void *, const abi::VideoFrameV2 *) = nullptr;
    int (*send_get_no_connections)(void *, uint32_t) = nullptr;
    // Receiving (missing from a very old library)
    void *(*find_create_v2)(const abi::FindCreate *) = nullptr;
    void (*find_destroy)(void *) = nullptr;
    const abi::Source *(*find_get_current_sources)(void *, uint32_t *) = nullptr;
    void *(*recv_create_v3)(const abi::RecvCreateV3 *) = nullptr;
    void (*recv_destroy)(void *) = nullptr;
    int (*recv_capture_v2)(void *, abi::VideoFrameV2 *, void *, void *, uint32_t) = nullptr;
    void (*recv_free_video_v2)(void *, const abi::VideoFrameV2 *) = nullptr;
    bool canReceive() const
    {
        return find_create_v2 && find_destroy && find_get_current_sources && recv_create_v3 && recv_destroy && recv_capture_v2
            && recv_free_video_v2;
    }
};

std::vector<std::string> candidates(const LoadOptions &options)
{
#if defined(_WIN32)
    const std::string name = "Processing.NDI.Lib.x64.dll";
#elif defined(__APPLE__)
    const std::string name = "libndi.dylib";
#else
    const std::string name = "libndi.so.6";
#endif
    std::vector<std::string> c;
    if (!options.folder.empty()) c.push_back(detail::joinPath(options.folder, name));
    if (!options.searchSystem) return c;
    for (const char *env : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) {
        const std::string folder = detail::environment(env);
        if (!folder.empty()) c.push_back(detail::joinPath(folder, name));
    }
    for (const std::string &folder : detail::applicationFolders()) c.push_back(detail::joinPath(folder, name));
#if defined(_WIN32)
    c.push_back("C:/Program Files/NDI/NDI 6 Runtime/v6/" + name);
    c.push_back("C:/Program Files/NDI/NDI 6 Tools/Runtime/" + name);
    c.push_back(name);
#elif defined(__APPLE__)
    c.push_back("/usr/local/lib/libndi.dylib");
    c.push_back("/Library/NDI SDK for Apple/lib/macOS/libndi.dylib");
    c.push_back("/opt/homebrew/lib/libndi.dylib");
#else
    c.push_back(name);
    c.push_back("libndi.so.5");
    c.push_back("/usr/local/lib/libndi.so.6");
    c.push_back("/usr/lib/libndi.so.6");
#endif
    return c;
}

// The library once loaded (never written again: an object keeps it), or nullptr and why: a copy made under the lock
struct Loaded {
    const Api *api;
    Runtime state;
};
Loaded load(const LoadOptions &options)
{
    static std::mutex mutex;
    static const Api *loaded = nullptr;
    std::lock_guard<std::mutex> lock(mutex);
    if (loaded) return {loaded, loaded->state};
    Api a;
    std::string why;
    void *lib = detail::openFirst(candidates(options), &a.state.path, &why);
    if (!lib) {
        a.state.error = why.empty() ? "NDI runtime not found: install it (ndi.video) or give the folder that holds it"
                                    : "NDI runtime found but not loaded: " + why;
        return {nullptr, a.state};
    }
    using detail::resolve;
    const bool send = resolve(lib, "NDIlib_initialize", a.initialize) && resolve(lib, "NDIlib_send_create", a.send_create)
        && resolve(lib, "NDIlib_send_destroy", a.send_destroy) && resolve(lib, "NDIlib_send_send_video_v2", a.send_video_v2)
        && resolve(lib, "NDIlib_send_send_video_async_v2", a.send_video_async_v2);
    resolve(lib, "NDIlib_send_get_no_connections", a.send_get_no_connections);
    resolve(lib, "NDIlib_find_create_v2", a.find_create_v2);
    resolve(lib, "NDIlib_find_destroy", a.find_destroy);
    resolve(lib, "NDIlib_find_get_current_sources", a.find_get_current_sources);
    resolve(lib, "NDIlib_recv_create_v3", a.recv_create_v3);
    resolve(lib, "NDIlib_recv_destroy", a.recv_destroy);
    resolve(lib, "NDIlib_recv_capture_v2", a.recv_capture_v2);
    resolve(lib, "NDIlib_recv_free_video_v2", a.recv_free_video_v2);
    if (!send || !a.initialize()) {
        a.state.error = !send ? "incompatible NDI library: " + a.state.path : "NDI cannot initialize on this processor";
        return {nullptr, a.state};
    }
    a.state.ok = true;
    loaded = new Api(a);
    return {loaded, loaded->state};
}

const Api *ready(const LoadOptions &options, bool receiving, std::string *error)
{
    const Loaded l = load(options);
    if (l.api && (!receiving || l.api->canReceive())) return l.api;
    if (error) *error = l.api ? "this NDI library cannot receive: " + l.state.path : l.state.error;
    return nullptr;
}

uint32_t toFourcc(PixelFormat f)
{
    switch (f) {
    case PixelFormat::Bgra: return abi::kBGRA;
    case PixelFormat::Bgrx: return abi::kBGRX;
    case PixelFormat::Rgba: return abi::kRGBA;
    case PixelFormat::Rgbx: return abi::kRGBX;
    case PixelFormat::Uyvy: return abi::kUYVY;
    default: return 0;
    }
}

PixelFormat fromFourcc(uint32_t f)
{
    if (f == abi::kBGRA) return PixelFormat::Bgra;
    if (f == abi::kBGRX) return PixelFormat::Bgrx;
    if (f == abi::kRGBA) return PixelFormat::Rgba;
    if (f == abi::kRGBX) return PixelFormat::Rgbx;
    if (f == abi::kUYVY) return PixelFormat::Uyvy;
    return PixelFormat::Unknown;
}

class Sender final : public VideoSender {
public:
    Sender(const Api &a, void *send, bool async) : m_api(a), m_send(send), m_async(async) {}
    ~Sender() override { m_api.send_destroy(m_send); }  // also waits for a pending asynchronous send
    bool send(const VideoFrame &f) override
    {
        const uint32_t fourcc = toFourcc(f.format);
        if (!fourcc || !isValid(f)) return false;
        abi::VideoFrameV2 v{};
        v.xres = f.width;
        v.yres = f.height;
        v.FourCC = fourcc;
        v.frame_rate_N = f.fpsN;
        v.frame_rate_D = f.fpsD;
        v.picture_aspect_ratio = float(f.width) / float(f.height);
        v.frame_format_type = abi::kProgressive;
        v.timecode = f.timecode;  // kNoTimecode is NDIlib_send_timecode_synthesize
        v.p_data = const_cast<uint8_t *>(f.data);
        v.line_stride_in_bytes = f.stride;
        (m_async ? m_api.send_video_async_v2 : m_api.send_video_v2)(m_send, &v);
        return true;
    }
    void flush() override
    {
        // A null frame: NDI waits until the previous asynchronous send no longer needs its buffer
        if (m_async) m_api.send_video_async_v2(m_send, nullptr);
    }
    int receivers() const override { return m_api.send_get_no_connections ? m_api.send_get_no_connections(m_send, 0) : -1; }

private:
    const Api &m_api;
    void *m_send;
    bool m_async;
};

class Receiver final : public VideoReceiver {
public:
    Receiver(const Api &a, void *recv) : m_api(a), m_recv(recv) {}
    ~Receiver() override
    {
        release();
        m_api.recv_destroy(m_recv);
    }
    const VideoFrame *capture(int timeoutMs) override
    {
        release();
        abi::VideoFrameV2 v{};
        if (m_api.recv_capture_v2(m_recv, &v, nullptr, nullptr, uint32_t(timeoutMs < 0 ? 0 : timeoutMs)) != abi::kFrameVideo)
            return nullptr;
        m_native = v;
        m_held = true;
        m_frame.data = v.p_data;
        m_frame.width = v.xres;
        m_frame.height = v.yres;
        m_frame.stride = v.line_stride_in_bytes;
        m_frame.format = fromFourcc(v.FourCC);
        m_frame.fpsN = v.frame_rate_N;
        m_frame.fpsD = v.frame_rate_D;
        m_frame.timestamp = v.timestamp;
        m_frame.timecode = v.timecode;
        if (isValid(m_frame)) return &m_frame;
        release();
        return nullptr;
    }

private:
    void release()
    {
        if (m_held) m_api.recv_free_video_v2(m_recv, &m_native);
        m_held = false;
    }
    const Api &m_api;
    void *m_recv;
    abi::VideoFrameV2 m_native{};
    VideoFrame m_frame;
    bool m_held = false;
};

class NdiFinder final : public Finder {
public:
    NdiFinder(const Api &a, void *find) : m_api(a), m_find(find) {}
    ~NdiFinder() override { m_api.find_destroy(m_find); }
    std::vector<Source> sources() override
    {
        std::vector<Source> out;
        uint32_t n = 0;
        const abi::Source *s = m_api.find_get_current_sources(m_find, &n);
        for (uint32_t k = 0; s && k < n; ++k)
            if (s[k].p_ndi_name && *s[k].p_ndi_name) out.push_back({s[k].p_ndi_name, s[k].p_ndi_name});
        return out;
    }

private:
    const Api &m_api;
    void *m_find;
};

}  // namespace

Runtime runtime(const LoadOptions &options) { return load(options).state; }

std::string locate(const LoadOptions &options)
{
    for (const std::string &c : candidates(options))
        if (detail::isAbsolute(c) && detail::fileExists(c)) return c;
    return {};
}

std::unique_ptr<VideoSender> createSender(const SenderOptions &options, std::string *error)
{
    const Api *a = ready(options.load, false, error);
    if (!a) return nullptr;
    const abi::SendCreate create{options.name.c_str(), nullptr, options.clock, false};
    void *send = a->send_create(&create);
    if (!send) {
        if (error) *error = "NDI could not create the source \"" + options.name + "\"";
        return nullptr;
    }
    return std::make_unique<Sender>(*a, send, options.async);
}

std::unique_ptr<VideoReceiver> createReceiver(const std::string &sourceId, const ReceiverOptions &options, std::string *error)
{
    const Api *a = ready(options.load, true, error);
    if (!a) return nullptr;
    abi::RecvCreateV3 create{};
    create.source_to_connect_to.p_ndi_name = sourceId.c_str();
    create.color_format = options.preferred == PixelFormat::Uyvy  ? abi::kRecvUYVY_BGRA
                          : options.preferred == PixelFormat::Rgba ? abi::kRecvRGBX_RGBA
                                                                   : abi::kRecvBGRX_BGRA;
    create.bandwidth = options.lowBandwidth ? abi::kRecvBandwidthLowest : abi::kRecvBandwidthHighest;
    create.allow_video_fields = false;
    create.p_ndi_recv_name = options.name.c_str();
    void *recv = a->recv_create_v3(&create);
    if (!recv) {
        if (error) *error = "NDI could not receive \"" + sourceId + "\"";
        return nullptr;
    }
    return std::make_unique<Receiver>(*a, recv);
}

std::unique_ptr<Finder> createFinder(const LoadOptions &options, std::string *error)
{
    const Api *a = ready(options, true, error);
    if (!a) return nullptr;
    const abi::FindCreate create{true, nullptr, nullptr};
    void *find = a->find_create_v2(&create);
    if (!find) {
        if (error) *error = "NDI could not look for sources";
        return nullptr;
    }
    return std::make_unique<NdiFinder>(*a, find);
}

}  // namespace pxs::av::ndi
