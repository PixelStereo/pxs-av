// The DeckLink module over the SDK (third_party/decklink): ports and modes, playout, capture (pxs/av/decklink.h).
#include <pxs/av/decklink.h>

#include "decklink_frames.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>

// The SDK, per platform: strings, booleans, how its objects are made
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <oleauto.h>
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "DeckLinkAPI_h.h"
#include "DeckLinkAPI_i.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#else
#include "DeckLinkAPI.h"
#endif

#ifndef STDMETHODCALLTYPE
#define STDMETHODCALLTYPE
#endif

namespace pxs::av::decklink {
namespace {

#if defined(_WIN32)
using DlBool = BOOL;
using DlInt = LONGLONG;
using DlString = BSTR;

std::string takeString(DlString s)
{
    if (!s) return {};
    std::string out;
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n > 1) {
        out.resize(size_t(n));
        WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], n, nullptr, nullptr);
        out.resize(size_t(n) - 1);
    }
    SysFreeString(s);
    return out;
}

void comInit()  // each thread that calls the SDK
{
    thread_local bool done = false;
    if (!done) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // already in another mode: fine
        done = true;
    }
}

IDeckLinkIterator *newIterator()
{
    comInit();
    IDeckLinkIterator *it = nullptr;
    if (FAILED(CoCreateInstance(CLSID_CDeckLinkIterator, nullptr, CLSCTX_ALL, IID_IDeckLinkIterator,
                                reinterpret_cast<void **>(&it))))
        return nullptr;
    return it;
}

IDeckLinkAPIInformation *newApiInformation()
{
    comInit();
    IDeckLinkAPIInformation *info = nullptr;
    if (FAILED(CoCreateInstance(CLSID_CDeckLinkAPIInformation, nullptr, CLSCTX_ALL, IID_IDeckLinkAPIInformation,
                                reinterpret_cast<void **>(&info))))
        return nullptr;
    return info;
}
#else
using DlBool = bool;
using DlInt = int64_t;
#if defined(__APPLE__)
using DlString = CFStringRef;

std::string takeString(DlString s)
{
    if (!s) return {};
    std::string out(size_t(CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8)) + 1, '\0');
    if (CFStringGetCString(s, &out[0], CFIndex(out.size()), kCFStringEncodingUTF8))
        out.resize(std::strlen(out.c_str()));
    else
        out.clear();
    CFRelease(s);
    return out;
}
#else
using DlString = const char *;

std::string takeString(DlString s)
{
    if (!s) return {};
    std::string out = s;
    std::free(const_cast<char *>(s));
    return out;
}
#endif
void comInit() {}
IDeckLinkIterator *newIterator() { return CreateDeckLinkIteratorInstance(); }
IDeckLinkAPIInformation *newApiInformation() { return CreateDeckLinkAPIInformationInstance(); }
#endif

void setError(std::string *error, std::string text)
{
    if (error) *error = std::move(text);
}

// A reference the SDK gave: released when it goes
template <class T>
struct Ref {
    T *p = nullptr;
    Ref() = default;
    explicit Ref(T *x) : p(x) {}
    Ref(const Ref &) = delete;
    Ref &operator=(const Ref &) = delete;
    Ref(Ref &&o) noexcept : p(std::exchange(o.p, nullptr)) {}
    Ref &operator=(Ref &&o) noexcept
    {
        reset();
        p = std::exchange(o.p, nullptr);
        return *this;
    }
    ~Ref() { reset(); }
    void reset()
    {
        if (p) p->Release();
        p = nullptr;
    }
    T *operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

template <class T>
Ref<T> query(IUnknown *from, REFIID iid)
{
    void *out = nullptr;
    if (!from || from->QueryInterface(iid, &out) != S_OK) return Ref<T>();
    return Ref<T>(static_cast<T *>(out));
}

// A port's lasting identity: its persistent ID (the same after a restart), else its place, else its name
std::string portId(IDeckLink *d, const std::string &name)
{
    if (auto attrs = query<IDeckLinkProfileAttributes>(d, IID_IDeckLinkProfileAttributes)) {
        auto hex = [](char prefix, DlInt v) {
            char out[24];
            std::snprintf(out, sizeof out, "%c%llx", prefix, static_cast<unsigned long long>(v));
            return std::string(out);
        };
        DlInt v = 0;
        if (attrs->GetInt(BMDDeckLinkPersistentID, &v) == S_OK) return hex('p', v);
        if (attrs->GetInt(BMDDeckLinkTopologicalID, &v) == S_OK) return hex('t', v);
    }
    return name;
}

// It plays out (input: it takes a signal in)
bool hasDirection(IDeckLink *d, bool input)
{
    auto attrs = query<IDeckLinkProfileAttributes>(d, IID_IDeckLinkProfileAttributes);
    DlInt io = 0;
    if (attrs && attrs->GetInt(BMDDeckLinkVideoIOSupport, &io) == S_OK)
        return (io & (input ? bmdDeviceSupportsCapture : bmdDeviceSupportsPlayback)) != 0;
    return input ? bool(query<IDeckLinkInput>(d, IID_IDeckLinkInput))
                 : bool(query<IDeckLinkOutput>(d, IID_IDeckLinkOutput));
}

// Every port that plays out (input: that takes in), with its name and id (fn: true to stop there, keeping the device)
Ref<IDeckLink> eachPort(bool input, const std::function<bool(const Source &)> &fn)
{
    Ref<IDeckLinkIterator> it(newIterator());
    if (!it) return {};
    IDeckLink *raw = nullptr;
    while (it->Next(&raw) == S_OK) {
        Ref<IDeckLink> d(raw);
        if (!hasDirection(d.p, input)) continue;
        DlString s = nullptr;
        std::string name = d->GetDisplayName(&s) == S_OK ? takeString(s) : std::string();
        if (name.empty()) name = "DeckLink";
        if (fn(Source{portId(d.p, name), name})) return d;
    }
    return {};
}

Ref<IDeckLink> findPort(const std::string &port, bool input, Source *found)
{
    return eachPort(input, [&](const Source &p) {
        if (!port.empty() && p.id != port && p.name != port) return false;  // empty: the first one
        *found = p;
        return true;
    });
}

// The ports and modes, looked up once (rescan looks again): an interface asks for them often
std::mutex g_cacheMutex;
bool g_cached = false;
std::vector<Source> g_outputs, g_inputs;
std::map<std::string, std::vector<DisplayMode>> g_modes;
std::atomic<int> g_lookups{0};

void fillCache()  // g_cacheMutex held
{
    if (g_cached) return;
    ++g_lookups;
    g_outputs.clear();
    g_inputs.clear();
    g_modes.clear();
    eachPort(false, [](const Source &p) {
        g_outputs.push_back(p);
        return false;
    });
    eachPort(true, [](const Source &p) {
        g_inputs.push_back(p);
        return false;
    });
    g_cached = true;
}

bool supports(IDeckLinkOutput *o, BMDDisplayMode m, BMDPixelFormat f)
{
    DlBool ok = false;
    BMDDisplayMode actual = bmdModeUnknown;
    return o->DoesSupportVideoMode(bmdVideoConnectionUnspecified, m, f, bmdNoVideoOutputConversion,
                                   bmdSupportedVideoModeDefault, &actual, &ok) == S_OK &&
           ok;
}

DisplayMode describe(IDeckLinkDisplayMode *m)
{
    DisplayMode x;
    x.key = detail::modeKey(uint32_t(m->GetDisplayMode()));
    DlString s = nullptr;
    x.name = m->GetName(&s) == S_OK ? takeString(s) : x.key;
    x.width = int(m->GetWidth());
    x.height = int(m->GetHeight());
    BMDTimeValue duration = 0;
    BMDTimeScale scale = 0;
    if (m->GetFrameRate(&duration, &scale) == S_OK && duration > 0) x.fps = double(scale) / double(duration);
    const BMDFieldDominance f = m->GetFieldDominance();
    x.interlaced = f == bmdLowerFieldFirst || f == bmdUpperFieldFirst;
    return x;
}

std::vector<DisplayMode> modesOf(IDeckLinkOutput *o)
{
    std::vector<DisplayMode> out;
    IDeckLinkDisplayModeIterator *rawIt = nullptr;
    if (o->GetDisplayModeIterator(&rawIt) != S_OK) return out;
    Ref<IDeckLinkDisplayModeIterator> it(rawIt);
    IDeckLinkDisplayMode *raw = nullptr;
    while (it->Next(&raw) == S_OK) {
        Ref<IDeckLinkDisplayMode> m(raw);
        const BMDDisplayMode code = m->GetDisplayMode();
        if (supports(o, code, bmdFormat8BitBGRA) || supports(o, code, bmdFormat8BitYUV)) out.push_back(describe(m.p));
    }
    return out;
}

// ---------------------------------------------------------------------------
// Playout: the card's clock asks for each frame (ScheduledFrameCompleted)
// ---------------------------------------------------------------------------
class CardOutput;

// What the card calls: it outlives the output while the driver holds it
class OutputCallback final : public IDeckLinkVideoOutputCallback {
public:
    explicit OutputCallback(CardOutput *owner) : m_owner(owner) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, LPVOID *out) override
    {
        if (std::memcmp(&iid, &IID_IDeckLinkVideoOutputCallback, 16) == 0) {
            *out = static_cast<IDeckLinkVideoOutputCallback *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = --m_refs;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE ScheduledFrameCompleted(IDeckLinkVideoFrame *frame,
                                                      BMDOutputFrameCompletionResult result) override;
    HRESULT STDMETHODCALLTYPE ScheduledPlaybackHasStopped() override { return S_OK; }
    void detach()  // no call to the owner once this returns (one on its way is waited for)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_owner = nullptr;
    }

private:
    virtual ~OutputCallback() = default;
    std::mutex m_mutex;
    CardOutput *m_owner;
    std::atomic<ULONG> m_refs{1};
};

class CardOutput final : public Output {
public:
    ~CardOutput() override { stop(); }

    bool open(const OutputOptions &options, std::string *error)
    {
        comInit();
        m_device = findPort(options.port, false, &m_port);
        m_output = query<IDeckLinkOutput>(m_device.p, IID_IDeckLinkOutput);
        if (!m_output) {
            setError(error, options.port.empty() ? "no DeckLink output (is Desktop Video installed?)"
                                                 : "DeckLink output not found (unplugged?)");
            return false;
        }
        m_modes = modesOf(m_output.p);
        if (options.mode.empty()) return true;  // the mode of the first picture
        const auto it = std::find_if(m_modes.begin(), m_modes.end(),
                                     [&](const DisplayMode &m) { return m.key == options.mode; });
        if (it == m_modes.end()) {
            setError(error, m_port.name + " does not play this mode");
            return false;
        }
        bool inUse = false;
        std::string why;
        if (play(*it, &why, &inUse)) return true;
        if (!inUse) {
            setError(error, why);
            return false;
        }
        m_deferred = *it;  // tried again at the first send(): see createOutput
        return true;
    }

    bool send(const VideoFrame &frame, const Timecode *timecode) override
    {
        if (!isValid(frame) || (frame.format != PixelFormat::Bgra && frame.format != PixelFormat::Bgrx)) return false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_error.empty()) return false;
            m_sourceWidth = frame.width;
            m_sourceHeight = frame.height;
        }
        if (!m_enabled) {  // only this thread enables the output
            comInit();
            const DisplayMode *m = m_deferred
                                       ? &*m_deferred
                                       : bestMode(m_modes, frame.width, frame.height, double(frame.fpsN) / frame.fpsD);
            std::string why = m_port.name + " has no mode to play";
            if (!m || !play(*m, &why)) {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_error = why;
                return false;
            }
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        const size_t row = size_t(frame.width) * 4;
        m_picture.width = frame.width;
        m_picture.height = frame.height;
        m_picture.stride = int(row);
        m_picture.data.resize(row * size_t(frame.height));
        for (int y = 0; y < frame.height; ++y)
            std::memcpy(m_picture.data.data() + size_t(y) * row, frame.data + size_t(y) * size_t(frame.stride), row);
        m_timecode = timecode ? std::optional<Timecode>(*timecode) : std::nullopt;
        m_new = true;
        return m_error.empty();
    }

    OutputStatus status() const override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        OutputStatus s;
        s.port = m_port.name;
        s.error = m_error;
        s.playing = m_playing;
        if (m_playing) {
            s.mode = m_mode;
            s.format = m_format == bmdFormat8BitBGRA ? PixelFormat::Bgra : PixelFormat::Uyvy;
        }
        s.sourceWidth = m_sourceWidth;
        s.sourceHeight = m_sourceHeight;
        s.late = m_late;
        return s;
    }

    // The card is done with `frame`: it gets the latest picture and goes back in the queue
    void completed(IDeckLinkVideoFrame *frame, BMDOutputFrameCompletionResult result)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_playing) return;
        if (result == bmdOutputFrameDisplayedLate || result == bmdOutputFrameDropped) {
            ++m_late;
            BMDTimeValue now = 0;
            double speed = 0;
            if (m_output->GetScheduledStreamTime(m_scale, &now, &speed) == S_OK && m_next < now + m_duration)
                m_next = (now / m_duration + kQueued) * m_duration;  // behind: back ahead of the card
        }
        fill(frame);
        m_output->ScheduleVideoFrame(frame, m_next, m_duration, m_scale);
        m_next += m_duration;
    }

private:
    static constexpr int kQueued = 3;  // frames ahead of what is shown (the latency, in frames)

    // inUse: false returned because the port would not enable its output (another output or application has it)
    bool play(const DisplayMode &mode, std::string *error, bool *inUse = nullptr)
    {
        const BMDDisplayMode code = BMDDisplayMode(detail::modeCode(mode.key));
        const BMDPixelFormat format = supports(m_output.p, code, bmdFormat8BitBGRA) ? bmdFormat8BitBGRA : bmdFormat8BitYUV;
        Ref<IDeckLinkDisplayMode> dm;
        {
            IDeckLinkDisplayMode *raw = nullptr;
            if (m_output->GetDisplayMode(code, &raw) != S_OK) {
                *error = m_port.name + " does not play " + mode.name;
                return false;
            }
            dm = Ref<IDeckLinkDisplayMode>(raw);
        }
        BMDTimeValue duration = 0;
        BMDTimeScale scale = 0;
        if (dm->GetFrameRate(&duration, &scale) != S_OK || duration <= 0) {
            *error = mode.name + " has no frame rate";
            return false;
        }
        // With its timecode (ATC): RP188 in HD, VITC in SD; without when the port takes neither
        int tcFlags = mode.height >= 720 ? bmdVideoOutputRP188 : bmdVideoOutputVITC;
        if (m_output->EnableVideoOutput(code, BMDVideoOutputFlags(tcFlags)) != S_OK) tcFlags = 0;
        if (!tcFlags && m_output->EnableVideoOutput(code, bmdVideoOutputFlagDefault) != S_OK) {
            *error = m_port.name + " is in use (another output or application?)";
            if (inUse) *inUse = true;
            return false;
        }
        m_enabled = true;
        const int rowBytes = format == bmdFormat8BitBGRA ? mode.width * 4 : ((mode.width + 1) / 2) * 4;
        for (int i = 0; i < kQueued; ++i) {
            IDeckLinkMutableVideoFrame *raw = nullptr;
            if (m_output->CreateVideoFrame(mode.width, mode.height, rowBytes, format, bmdFrameFlagDefault, &raw) != S_OK) {
                *error = m_port.name + ": no memory for its frames";
                stop();
                return false;
            }
            m_frames.emplace_back(raw);
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_mode = mode;
        m_format = format;
        m_rowBytes = rowBytes;
        m_tcFlags = tcFlags;
        m_duration = duration;
        m_scale = scale;
        m_callback = new OutputCallback(this);
        m_output->SetScheduledFrameCompletionCallback(m_callback);
        m_next = 0;
        for (auto &f : m_frames) {  // black, then the pictures as they come
            fill(f.p);
            m_output->ScheduleVideoFrame(f.p, m_next, m_duration, m_scale);
            m_next += m_duration;
        }
        if (m_output->StartScheduledPlayback(0, m_scale, 1.0) != S_OK) {
            m_error = m_port.name + " did not start playing";
            return true;  // shown in the status, not retried every frame
        }
        m_playing = true;
        return true;
    }

    void stop()
    {
        if (m_callback) m_callback->detach();  // a call on its way ends first, none follows
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_playing = false;
        }
        if (m_output && m_enabled) {
            BMDTimeValue at = 0;
            m_output->StopScheduledPlayback(0, &at, 0);
            m_output->SetScheduledFrameCompletionCallback(nullptr);
            m_output->DisableVideoOutput();
        }
        m_enabled = false;
        if (m_callback) m_callback->Release();
        m_callback = nullptr;
        m_frames.clear();
    }

    // The latest picture into a frame of the card's, with its timecode (m_mutex held)
    void fill(IDeckLinkVideoFrame *frame)
    {
        stamp(frame);
        void *bytes = nullptr;
        if (frame->GetBytes(&bytes) != S_OK || !bytes) return;
        detail::fillFrame(m_picture, static_cast<uint8_t *>(bytes), m_rowBytes, m_mode.width, m_mode.height,
                          m_format == bmdFormat8BitBGRA ? PixelFormat::Bgra : PixelFormat::Uyvy, m_scaled);
    }

    void stamp(IDeckLinkVideoFrame *frame)
    {
        if (!m_tcFlags) return;
        IDeckLinkMutableVideoFrame *mutableFrame = nullptr;
        for (auto &f : m_frames)
            if (static_cast<IDeckLinkVideoFrame *>(f.p) == frame) mutableFrame = f.p;
        if (!mutableFrame) return;
        const auto s = m_stamper.stamp(m_timecode, m_new, m_mode.fps);
        m_new = false;
        if (!s) return;
        const Timecode &tc = s->timecode;
        const BMDTimecodeFlags flags = BMDTimecodeFlags((tc.dropFrame ? int(bmdTimecodeIsDropFrame) : 0) |
                                                        (s->fieldMark ? int(bmdTimecodeFieldMark) : 0));
        auto set = [&](BMDTimecodeFormat f) {
            mutableFrame->SetTimecodeFromComponents(f, uint8_t(tc.hours), uint8_t(tc.minutes), uint8_t(tc.seconds),
                                                    uint8_t(tc.frames), flags);
        };
        if (m_tcFlags & bmdVideoOutputRP188) {
            set(bmdTimecodeRP188LTC);
            set(bmdTimecodeRP188VITC1);
        } else {
            set(bmdTimecodeVITC);
        }
    }

    // Set by open() and send(), the sender's thread
    Source m_port;
    std::vector<DisplayMode> m_modes;
    std::optional<DisplayMode> m_deferred;  // the mode asked for, played at the first picture (its port was busy)
    Ref<IDeckLink> m_device;
    Ref<IDeckLinkOutput> m_output;
    std::vector<Ref<IDeckLinkMutableVideoFrame>> m_frames;
    OutputCallback *m_callback = nullptr;
    bool m_enabled = false;

    mutable std::mutex m_mutex;  // everything below: the sender's thread, the card's, the status readers
    bool m_playing = false;
    std::string m_error;
    DisplayMode m_mode;
    BMDPixelFormat m_format = bmdFormat8BitBGRA;
    int m_rowBytes = 0, m_tcFlags = 0;
    BMDTimeValue m_duration = 1, m_next = 0;
    BMDTimeScale m_scale = 25;
    detail::Picture m_picture;
    std::vector<uint8_t> m_scaled;
    std::optional<Timecode> m_timecode;
    bool m_new = false;  // m_timecode was not stamped yet
    detail::Stamper m_stamper;
    int m_sourceWidth = 0, m_sourceHeight = 0, m_late = 0;
};

HRESULT OutputCallback::ScheduledFrameCompleted(IDeckLinkVideoFrame *frame, BMDOutputFrameCompletionResult result)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_owner) m_owner->completed(frame, result);
    return S_OK;
}

// ---------------------------------------------------------------------------
// Capture: a port opened once for all that listen to it, in whatever mode comes in (format detection)
// ---------------------------------------------------------------------------
class PortCapture final : public IDeckLinkInputCallback {
public:
    // The port's capture: the one already open, else opened now; null with `error` when it cannot be
    static std::shared_ptr<PortCapture> acquire(const std::string &port, std::string *error);

    int listen(InputCallback callback)
    {
        std::lock_guard<std::mutex> lock(m_listenMutex);
        m_listeners.emplace_back(++m_lastId, std::move(callback));
        return m_lastId;
    }
    void unlisten(int id)  // no call to it once this returns (a call on its way is waited for)
    {
        std::lock_guard<std::mutex> lock(m_listenMutex);
        m_listeners.erase(std::remove_if(m_listeners.begin(), m_listeners.end(),
                                         [id](const auto &l) { return l.first == id; }),
                          m_listeners.end());
    }
    InputStatus status() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_status;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, LPVOID *out) override
    {
        if (std::memcmp(&iid, &IID_IDeckLinkInputCallback, 16) == 0) {
            *out = static_cast<IDeckLinkInputCallback *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = --m_refs;
        if (n == 0) delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE VideoInputFormatChanged(BMDVideoInputFormatChangedEvents, IDeckLinkDisplayMode *mode,
                                                      BMDDetectedVideoInputFormatFlags flags) override
    {
        if (!mode) return S_OK;
        // RGB as 8-bit BGRA; 4:2:2 in 10 bits when it comes so (else, or when the card will not, in 8)
        BMDPixelFormat f = bmdFormat8BitYUV;
        if (flags & bmdDetectedVideoInputRGB444)
            f = bmdFormat8BitBGRA;
        else if (flags & (bmdDetectedVideoInput10BitDepth | bmdDetectedVideoInput12BitDepth))
            f = bmdFormat10BitYUV;
        m_input->PauseStreams();
        if (m_input->EnableVideoInput(mode->GetDisplayMode(), f, bmdVideoInputEnableFormatDetection) != S_OK &&
            f == bmdFormat10BitYUV) {
            f = bmdFormat8BitYUV;
            m_input->EnableVideoInput(mode->GetDisplayMode(), f, bmdVideoInputEnableFormatDetection);
        }
        m_input->FlushStreams();
        m_input->StartStreams();
        const DisplayMode d = describe(mode);
        BMDTimeValue duration = 0;
        BMDTimeScale scale = 0;
        const bool rated = mode->GetFrameRate(&duration, &scale) == S_OK && duration > 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (rated) {
            m_fpsN = int(scale);
            m_fpsD = int(duration);
        }
        m_status.mode = d.name;
        m_status.format = f == bmdFormat8BitBGRA    ? PixelFormat::Bgra
                          : f == bmdFormat10BitYUV ? PixelFormat::V210
                                                   : PixelFormat::Uyvy;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE VideoInputFrameArrived(IDeckLinkVideoInputFrame *frame,
                                                     IDeckLinkAudioInputPacket *) override
    {
        if (!frame) return S_OK;
        InputFrame in;
        const bool signal = !(frame->GetFlags() & bmdFrameHasNoInputSource);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_status.signal = signal;
            m_status.receiving = true;
            in.video.fpsN = m_fpsN;
            in.video.fpsD = m_fpsD;
        }
        in.timecode = timecodeOf(frame, double(in.video.fpsN) / in.video.fpsD);
        void *bytes = nullptr;
        if (signal && frame->GetBytes(&bytes) == S_OK && bytes) {
            const BMDPixelFormat pf = frame->GetPixelFormat();
            if (pf == bmdFormat8BitYUV || pf == bmdFormat10BitYUV || pf == bmdFormat8BitBGRA) {
                in.video.format = pf == bmdFormat8BitYUV    ? PixelFormat::Uyvy
                                  : pf == bmdFormat10BitYUV ? PixelFormat::V210
                                                            : PixelFormat::Bgra;
                in.video.data = static_cast<const uint8_t *>(bytes);
                in.video.width = int(frame->GetWidth());
                in.video.height = int(frame->GetHeight());
                in.video.stride = int(frame->GetRowBytes());
            }
        }
        std::lock_guard<std::mutex> lock(m_listenMutex);
        for (const auto &l : m_listeners) l.second(in);
        return S_OK;
    }

private:
    PortCapture(Ref<IDeckLink> device, Ref<IDeckLinkInput> input, const std::string &name)
        : m_device(std::move(device)), m_input(std::move(input))
    {
        m_status.port = name;
    }
    ~PortCapture() = default;  // by the last Release()

    bool start(std::string *error)
    {
        m_input->SetCallback(this);
        // Any mode to begin with: the format detection switches to the one that comes in
        if (m_input->EnableVideoInput(bmdModeHD1080i50, bmdFormat8BitYUV, bmdVideoInputEnableFormatDetection) != S_OK &&
            m_input->EnableVideoInput(bmdModeHD1080i50, bmdFormat8BitYUV, bmdVideoInputFlagDefault) != S_OK) {
            setError(error, m_status.port + " is in use");
            m_input->SetCallback(nullptr);
            return false;
        }
        if (m_input->StartStreams() != S_OK) {
            setError(error, m_status.port + " did not start");
            m_input->SetCallback(nullptr);
            m_input->DisableVideoInput();
            return false;
        }
        m_started = true;
        return true;
    }

    // Its ATC: RP188, else VITC
    static std::optional<Timecode> timecodeOf(IDeckLinkVideoInputFrame *frame, double fps)
    {
        IDeckLinkTimecode *raw = nullptr;
        if (frame->GetTimecode(bmdTimecodeRP188Any, &raw) != S_OK || !raw)
            if (frame->GetTimecode(bmdTimecodeVITC, &raw) != S_OK || !raw) return std::nullopt;
        Ref<IDeckLinkTimecode> t(raw);
        uint8_t h = 0, m = 0, s = 0, f = 0;
        if (t->GetComponents(&h, &m, &s, &f) != S_OK) return std::nullopt;
        const bool drop = (t->GetFlags() & bmdTimecodeIsDropFrame) != 0;
        return detail::fromCard(Timecode{h, m, s, f, drop}, fps);
    }

    // Stops the card's calls and gives up the holders' reference
    void close()
    {
        if (m_started) m_input->StopStreams();
        m_input->SetCallback(nullptr);
        m_input->DisableVideoInput();
        Release();
    }

    Ref<IDeckLink> m_device;
    Ref<IDeckLinkInput> m_input;
    bool m_started = false;
    std::atomic<ULONG> m_refs{1};
    mutable std::mutex m_mutex;  // what comes in: the card's thread, the status readers
    InputStatus m_status;
    int m_fpsN = 25, m_fpsD = 1;
    std::mutex m_listenMutex;  // held while they are called: one that goes waits for its call to end
    std::vector<std::pair<int, InputCallback>> m_listeners;
    int m_lastId = 0;
};

// The ports open, by id. An entry stays until its capture is closed: the port is opened again only once it is free.
std::mutex g_capturesMutex;
std::condition_variable g_captureClosed;
std::map<std::string, std::weak_ptr<PortCapture>> g_captures;

std::shared_ptr<PortCapture> PortCapture::acquire(const std::string &port, std::string *error)
{
    comInit();
    Source p;
    Ref<IDeckLink> device = findPort(port, true, &p);
    Ref<IDeckLinkInput> input = query<IDeckLinkInput>(device.p, IID_IDeckLinkInput);
    if (!input) {
        setError(error, port.empty() ? "no DeckLink input (is Desktop Video installed?)"
                                     : "DeckLink input not found (unplugged?)");
        return nullptr;
    }
    std::unique_lock<std::mutex> lock(g_capturesMutex);
    for (auto it = g_captures.find(p.id); it != g_captures.end(); it = g_captures.find(p.id)) {
        if (std::shared_ptr<PortCapture> open = it->second.lock()) return open;
        g_captureClosed.wait(lock);  // the last holder is closing it
    }
    auto *capture = new PortCapture(std::move(device), std::move(input), p.name);
    if (!capture->start(error)) {
        capture->Release();
        return nullptr;
    }
    const std::string id = p.id;
    std::shared_ptr<PortCapture> shared(capture, [id](PortCapture *x) {
        {
            std::lock_guard<std::mutex> guard(g_capturesMutex);
            x->close();
            g_captures.erase(id);
        }
        g_captureClosed.notify_all();
    });
    g_captures[id] = shared;
    return shared;
}

class CardInput final : public Input {
public:
    CardInput(std::shared_ptr<PortCapture> capture, InputCallback callback)
        : m_capture(std::move(capture)), m_id(m_capture->listen(std::move(callback)))
    {
    }
    ~CardInput() override { m_capture->unlisten(m_id); }
    InputStatus status() const override { return m_capture->status(); }

private:
    std::shared_ptr<PortCapture> m_capture;
    int m_id;
};

}  // namespace

std::string driverVersion()
{
    Ref<IDeckLinkAPIInformation> info(newApiInformation());
    DlInt v = 0;
    if (!info || info->GetInt(BMDDeckLinkAPIVersion, &v) != S_OK) return {};
    std::string s = std::to_string((v >> 24) & 0xFF) + "." + std::to_string((v >> 16) & 0xFF);
    if ((v >> 8) & 0xFF) s += "." + std::to_string((v >> 8) & 0xFF);
    return s;
}

std::vector<Source> outputPorts()
{
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    fillCache();
    return g_outputs;
}

std::vector<Source> inputPorts()
{
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    fillCache();
    return g_inputs;
}

std::vector<DisplayMode> outputModes(const std::string &port)
{
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    fillCache();
    if (const auto it = g_modes.find(port); it != g_modes.end()) return it->second;
    const bool known = std::any_of(g_outputs.begin(), g_outputs.end(), [&](const Source &p) {
        return port.empty() || p.id == port || p.name == port;
    });
    if (!known) return {};  // no such port: the driver is not asked
    Source found;
    Ref<IDeckLink> d = findPort(port, false, &found);
    auto o = query<IDeckLinkOutput>(d.p, IID_IDeckLinkOutput);
    std::vector<DisplayMode> modes = o ? modesOf(o.p) : std::vector<DisplayMode>{};
    g_modes[port] = modes;
    return modes;
}

void rescan()
{
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    g_cached = false;
}

int lookups() { return g_lookups.load(); }

std::unique_ptr<Output> createOutput(const OutputOptions &options, std::string *error)
{
    auto output = std::make_unique<CardOutput>();
    if (!output->open(options, error)) return nullptr;
    return output;
}

std::unique_ptr<Input> openInput(const std::string &port, InputCallback callback, std::string *error)
{
    if (!callback) {
        setError(error, "no callback");
        return nullptr;
    }
    std::shared_ptr<PortCapture> capture = PortCapture::acquire(port, error);
    if (!capture) return nullptr;
    return std::make_unique<CardInput>(std::move(capture), std::move(callback));
}

}  // namespace pxs::av::decklink
