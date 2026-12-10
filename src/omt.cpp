#include <pxs/av/omt.h>

#include "library.h"
#include "omt_abi.h"

#include <mutex>

namespace pxs::av::omt {
namespace {

struct Api {
    Runtime state;
    void *(*send_create)(const char *, int) = nullptr;
    void (*send_destroy)(void *) = nullptr;
    int (*send)(void *, abi::MediaFrame *) = nullptr;
    int (*send_connections)(void *) = nullptr;
    // Receiving and discovery (missing from a very old library)
    char **(*discovery_getaddresses)(int *) = nullptr;
    void *(*receive_create)(const char *, int, int, int) = nullptr;
    void (*receive_destroy)(void *) = nullptr;
    abi::MediaFrame *(*receive)(void *, int, int) = nullptr;
    bool canReceive() const { return discovery_getaddresses && receive_create && receive_destroy && receive; }
};

// libomt aborts the process when it cannot reach Avahi (Linux)
bool discoveryRuns(std::string *error)
{
#if defined(__linux__) && !defined(__ANDROID__)
    if (!detail::fileExists("/run/avahi-daemon/socket") && !detail::fileExists("/var/run/avahi-daemon/socket")) {
        if (error) *error = "OMT needs the Avahi service (avahi-daemon), which is not running";
        return false;
    }
#else
    (void)error;
#endif
    return true;
}

#if defined(_WIN32)
const char *const kName = "libomt.dll", *const kCodec = "libvmx.dll";
#elif defined(__APPLE__)
const char *const kName = "libomt.dylib", *const kCodec = "libvmx.dylib";
#else
const char *const kName = "libomt.so", *const kCodec = "libvmx.so";
#endif

std::vector<std::string> candidates(const LoadOptions &options)
{
    std::vector<std::string> folders;
    if (!options.folder.empty()) folders.push_back(options.folder);
    if (options.searchSystem) {
        const std::string env = detail::environment("OMT_LIBRARY_DIR");
        if (!env.empty()) folders.push_back(env);
        for (const std::string &folder : detail::applicationFolders()) folders.push_back(folder);
#if defined(__APPLE__)
        folders.push_back("/usr/local/lib");
        folders.push_back("/opt/homebrew/lib");
#elif !defined(_WIN32)
        folders.push_back("/usr/local/lib");
        folders.push_back("/usr/lib");
#endif
    }
    std::vector<std::string> c;
    for (const std::string &folder : folders) c.push_back(detail::joinPath(folder, kName));
    if (options.searchSystem) c.push_back(kName);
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
    const std::vector<std::string> c = candidates(options);
    // libomt loads its codec by name: it is loaded first, from the folder libomt will come from
    for (const std::string &path : c) {
        if (!detail::isAbsolute(path) || !detail::fileExists(path)) continue;
        const std::string codec = detail::joinPath(detail::folderOf(path), kCodec);
        if (detail::fileExists(codec)) detail::openLibrary(codec, nullptr);
        break;
    }
    std::string why;
    void *lib = detail::openFirst(c, &a.state.path, &why);
    if (!lib) {
        a.state.error = why.empty() ? "OMT library not found: give the folder that holds libomt and libvmx"
                                    : "OMT library found but not loaded: " + why;
        return {nullptr, a.state};
    }
    using detail::resolve;
    const bool send = resolve(lib, "omt_send_create", a.send_create) && resolve(lib, "omt_send_destroy", a.send_destroy)
        && resolve(lib, "omt_send", a.send);
    resolve(lib, "omt_send_connections", a.send_connections);
    resolve(lib, "omt_discovery_getaddresses", a.discovery_getaddresses);
    resolve(lib, "omt_receive_create", a.receive_create);
    resolve(lib, "omt_receive_destroy", a.receive_destroy);
    resolve(lib, "omt_receive", a.receive);
    if (!send) {
        a.state.error = "incompatible OMT library: " + a.state.path;
        return {nullptr, a.state};
    }
    a.state.ok = true;
    loaded = new Api(a);
    return {loaded, loaded->state};
}

const Api *ready(const LoadOptions &options, bool receiving, std::string *error)
{
    if (!discoveryRuns(error)) return nullptr;
    const Loaded l = load(options);
    if (l.api && (!receiving || l.api->canReceive())) return l.api;
    if (error) *error = l.api ? "this OMT library cannot receive: " + l.state.path : l.state.error;
    return nullptr;
}

class Sender final : public VideoSender {
public:
    Sender(const Api &a, void *send) : m_api(a), m_send(send) {}
    ~Sender() override { m_api.send_destroy(m_send); }
    bool send(const VideoFrame &f) override
    {
        const bool bgra = f.format == PixelFormat::Bgra || f.format == PixelFormat::Bgrx;
        if ((!bgra && f.format != PixelFormat::Uyvy) || !isValid(f)) return false;
        abi::MediaFrame m{};
        m.Type = abi::kVideo;
        m.Timestamp = f.timecode != kNoTimecode ? f.timecode : f.timestamp;
        m.Codec = bgra ? abi::kBGRA : abi::kUYVY;
        m.Width = f.width;
        m.Height = f.height;
        m.Stride = f.stride;
        m.Flags = f.format == PixelFormat::Bgra ? abi::kFlagAlpha : 0;
        m.FrameRateN = f.fpsN;
        m.FrameRateD = f.fpsD;
        m.AspectRatio = float(f.width) / float(f.height);
        m.ColorSpace = !bgra && f.height < 720 ? abi::kBT601 : abi::kBT709;
        m.Data = const_cast<uint8_t *>(f.data);
        m.DataLength = f.stride * f.height;
        m_api.send(m_send, &m);  // encoded before it returns
        return true;
    }
    int receivers() const override { return m_api.send_connections ? m_api.send_connections(m_send) : -1; }

private:
    const Api &m_api;
    void *m_send;
};

class Receiver final : public VideoReceiver {
public:
    Receiver(const Api &a, void *recv) : m_api(a), m_recv(recv) {}
    ~Receiver() override { m_api.receive_destroy(m_recv); }
    const VideoFrame *capture(int timeoutMs) override
    {
        // The frame is libomt's, valid until the next receive on this instance
        const abi::MediaFrame *f = m_api.receive(m_recv, abi::kVideo, timeoutMs < 0 ? 0 : timeoutMs);
        if (!f || f->Type != abi::kVideo) return nullptr;
        if (f->Codec == abi::kBGRA) m_frame.format = f->Flags & abi::kFlagAlpha ? PixelFormat::Bgra : PixelFormat::Bgrx;
        else if (f->Codec == abi::kUYVY) m_frame.format = PixelFormat::Uyvy;
        else return nullptr;
        m_frame.data = static_cast<const uint8_t *>(f->Data);
        m_frame.width = f->Width;
        m_frame.height = f->Height;
        m_frame.stride = f->Stride;
        m_frame.fpsN = f->FrameRateN;
        m_frame.fpsD = f->FrameRateD;
        m_frame.timestamp = f->Timestamp;
        return isValid(m_frame) ? &m_frame : nullptr;
    }

private:
    const Api &m_api;
    void *m_recv;
    VideoFrame m_frame;
};

class OmtFinder final : public Finder {
public:
    explicit OmtFinder(const Api &a) : m_api(a) { sources(); }  // the discovery starts at the first call
    std::vector<Source> sources() override
    {
        // libomt's list is a buffer of its own, rewritten by the next call
        static std::mutex mutex;
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<Source> out;
        int n = 0;
        char **a = m_api.discovery_getaddresses(&n);
        for (int k = 0; a && k < n; ++k)
            if (a[k] && *a[k]) out.push_back({a[k], a[k]});
        return out;
    }

private:
    const Api &m_api;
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
    void *send = a->send_create(options.name.c_str(), options.quality);
    if (!send) {
        if (error) *error = "OMT could not create the source \"" + options.name + "\"";
        return nullptr;
    }
    return std::make_unique<Sender>(*a, send);
}

std::unique_ptr<VideoReceiver> createReceiver(const std::string &sourceId, const ReceiverOptions &options, std::string *error)
{
    const Api *a = ready(options.load, true, error);
    if (!a) return nullptr;
    const int format = options.preferred == PixelFormat::Uyvy ? abi::kPreferUYVY : abi::kPreferBGRA;
    void *recv = a->receive_create(sourceId.c_str(), abi::kVideo, format, abi::kReceiveDefault);
    if (!recv) {
        if (error) *error = "OMT could not receive \"" + sourceId + "\"";
        return nullptr;
    }
    return std::make_unique<Receiver>(*a, recv);
}

std::unique_ptr<Finder> createFinder(const LoadOptions &options, std::string *error)
{
    const Api *a = ready(options, true, error);
    if (!a) return nullptr;
    return std::make_unique<OmtFinder>(*a);
}

}  // namespace pxs::av::omt
