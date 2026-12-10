#include <pxs/c/pxs_av.h>

#include <pxs/av/video.h>
#if defined(PXS_AV_HAS_NDI)
#include <pxs/av/ndi.h>
#endif
#if defined(PXS_AV_HAS_OMT)
#include <pxs/av/omt.h>
#endif
#if defined(PXS_AV_HAS_AUDIO)
#include <pxs/av/audio.h>
#endif

#include <algorithm>
#include <exception>
#include <string>
#include <vector>

namespace av = pxs::av;

struct pxs_av_sender {
    std::unique_ptr<av::VideoSender> impl;
};
struct pxs_av_receiver {
    std::unique_ptr<av::VideoReceiver> impl;
};
struct pxs_av_finder {
    std::unique_ptr<av::Finder> impl;
    std::vector<av::Source> sources;
};
#if defined(PXS_AV_HAS_AUDIO)
struct pxs_av_devices {
    std::vector<av::audio::DeviceInfo> list;
};
struct pxs_av_audio {
    std::unique_ptr<av::audio::Ring> ring;
    std::unique_ptr<av::audio::Stream> stream;  // after the ring: its callback ends before the ring does
    bool input = false;
};
#endif

namespace {
thread_local std::string lastError;

int fail(int status, const std::string &why)
{
    lastError = why;
    return status;
}

// No exception crosses the boundary
template <typename T, typename F>
T guard(T onError, F f) noexcept
{
    try {
        return f();
    } catch (const std::exception &e) {
        try {
            lastError = e.what();
        } catch (...) {
        }
    } catch (...) {
    }
    return onError;
}

const char *kNotCompiled = "this transport is not compiled into this build of pxs-av";

av::LoadOptions loadFrom(const char *folder)
{
    av::LoadOptions o;
    if (folder) o.folder = folder;
    return o;
}

pxs_av_frame toC(const av::VideoFrame &f)
{
    return {f.data, f.width, f.height, f.stride, int32_t(f.format), f.fpsN, f.fpsD, f.timestamp, f.timecode};
}
}  // namespace

extern "C" {

int pxs_av_api_version(void) { return PXS_AV_API_VERSION; }
const char *pxs_av_last_error(void) { return lastError.c_str(); }

int pxs_av_runtime(int transport, const char *folder)
{
    return guard(int(PXS_AV_ERR_INTERNAL), [&] {
        av::Runtime r;
#if defined(PXS_AV_HAS_NDI)
        if (transport == PXS_AV_NDI) {
            r = av::ndi::runtime(loadFrom(folder));
            return r.ok ? int(PXS_AV_OK) : fail(PXS_AV_ERR_UNAVAILABLE, r.error);
        }
#endif
#if defined(PXS_AV_HAS_OMT)
        if (transport == PXS_AV_OMT) {
            r = av::omt::runtime(loadFrom(folder));
            return r.ok ? int(PXS_AV_OK) : fail(PXS_AV_ERR_UNAVAILABLE, r.error);
        }
#endif
        (void)transport, (void)folder;
        return fail(PXS_AV_ERR_UNAVAILABLE, kNotCompiled);
    });
}

pxs_av_sender *pxs_av_sender_new(int transport, const pxs_av_sender_options *options)
{
    return guard(static_cast<pxs_av_sender *>(nullptr), [&]() -> pxs_av_sender * {
        if (!options || !options->name || !*options->name) {
            fail(PXS_AV_ERR_ARGUMENT, "a sender needs a name");
            return nullptr;
        }
        av::SenderOptions o;
        o.name = options->name;
        o.load = loadFrom(options->folder);
        o.async = options->async != 0;
        o.clock = options->clock != 0;
        o.quality = options->quality;
        std::unique_ptr<av::VideoSender> impl;
        std::string why = kNotCompiled;
#if defined(PXS_AV_HAS_NDI)
        if (transport == PXS_AV_NDI) impl = av::ndi::createSender(o, &why);
#endif
#if defined(PXS_AV_HAS_OMT)
        if (transport == PXS_AV_OMT) impl = av::omt::createSender(o, &why);
#endif
        (void)transport;
        if (!impl) {
            fail(PXS_AV_ERR_UNAVAILABLE, why);
            return nullptr;
        }
        return new pxs_av_sender{std::move(impl)};
    });
}
void pxs_av_sender_free(pxs_av_sender *s) { delete s; }

int pxs_av_sender_send(pxs_av_sender *s, const pxs_av_frame *f)
{
    return guard(int(PXS_AV_ERR_INTERNAL), [&] {
        if (!s || !f || f->format < PXS_AV_BGRA || f->format > PXS_AV_V210) return fail(PXS_AV_ERR_ARGUMENT, "invalid frame");
        const av::VideoFrame v{f->data,  f->width, f->height,    f->stride,  av::PixelFormat(f->format),
                               f->fps_n, f->fps_d, f->timestamp, f->timecode};
        return s->impl->send(v) ? int(PXS_AV_OK) : fail(PXS_AV_ERR_FAILED, "the transport does not take this frame");
    });
}
void pxs_av_sender_flush(pxs_av_sender *s)
{
    guard(0, [&] {
        if (s) s->impl->flush();
        return 0;
    });
}
int pxs_av_sender_receivers(const pxs_av_sender *s)
{
    return guard(-1, [&] { return s ? s->impl->receivers() : -1; });
}

pxs_av_finder *pxs_av_finder_new(int transport, const char *folder)
{
    return guard(static_cast<pxs_av_finder *>(nullptr), [&]() -> pxs_av_finder * {
        std::unique_ptr<av::Finder> impl;
        std::string why = kNotCompiled;
#if defined(PXS_AV_HAS_NDI)
        if (transport == PXS_AV_NDI) impl = av::ndi::createFinder(loadFrom(folder), &why);
#endif
#if defined(PXS_AV_HAS_OMT)
        if (transport == PXS_AV_OMT) impl = av::omt::createFinder(loadFrom(folder), &why);
#endif
        (void)transport, (void)folder;
        if (!impl) {
            fail(PXS_AV_ERR_UNAVAILABLE, why);
            return nullptr;
        }
        return new pxs_av_finder{std::move(impl), {}};
    });
}
void pxs_av_finder_free(pxs_av_finder *f) { delete f; }
int pxs_av_finder_update(pxs_av_finder *f)
{
    return guard(int(PXS_AV_ERR_INTERNAL), [&] {
        if (!f) return fail(PXS_AV_ERR_ARGUMENT, "no finder");
        f->sources = f->impl->sources();
        return int(f->sources.size());
    });
}
const char *pxs_av_finder_source_id(const pxs_av_finder *f, int i)
{
    return f && i >= 0 && size_t(i) < f->sources.size() ? f->sources[size_t(i)].id.c_str() : nullptr;
}
const char *pxs_av_finder_source_name(const pxs_av_finder *f, int i)
{
    return f && i >= 0 && size_t(i) < f->sources.size() ? f->sources[size_t(i)].name.c_str() : nullptr;
}

pxs_av_receiver *pxs_av_receiver_new(int transport, const char *sourceId, int preferred, const char *folder)
{
    return guard(static_cast<pxs_av_receiver *>(nullptr), [&]() -> pxs_av_receiver * {
        if (!sourceId || !*sourceId || (preferred && preferred != PXS_AV_BGRA && preferred != PXS_AV_RGBA && preferred != PXS_AV_UYVY)) {
            fail(PXS_AV_ERR_ARGUMENT, "invalid source or format");
            return nullptr;
        }
        av::ReceiverOptions o;
        o.load = loadFrom(folder);
        if (preferred) o.preferred = av::PixelFormat(preferred);
        std::unique_ptr<av::VideoReceiver> impl;
        std::string why = kNotCompiled;
#if defined(PXS_AV_HAS_NDI)
        if (transport == PXS_AV_NDI) impl = av::ndi::createReceiver(sourceId, o, &why);
#endif
#if defined(PXS_AV_HAS_OMT)
        if (transport == PXS_AV_OMT) impl = av::omt::createReceiver(sourceId, o, &why);
#endif
        (void)transport;
        if (!impl) {
            fail(PXS_AV_ERR_UNAVAILABLE, why);
            return nullptr;
        }
        return new pxs_av_receiver{std::move(impl)};
    });
}
void pxs_av_receiver_free(pxs_av_receiver *r) { delete r; }
int pxs_av_receiver_capture(pxs_av_receiver *r, int timeoutMs, pxs_av_frame *out)
{
    return guard(int(PXS_AV_ERR_INTERNAL), [&] {
        if (!r || !out) return fail(PXS_AV_ERR_ARGUMENT, "no receiver or no frame");
        const av::VideoFrame *f = r->impl->capture(timeoutMs);
        if (!f) return 0;
        *out = toC(*f);
        return 1;
    });
}

#if defined(PXS_AV_HAS_AUDIO)
pxs_av_devices *pxs_av_devices_new(int direction, int nullBackend)
{
    return guard(static_cast<pxs_av_devices *>(nullptr), [&]() -> pxs_av_devices * {
        std::string why;
        auto list = av::audio::devices(direction == PXS_AV_INPUT ? av::audio::Direction::Input : av::audio::Direction::Output,
                                       &why, nullBackend != 0);
        if (list.empty() && !why.empty()) {
            fail(PXS_AV_ERR_FAILED, why);
            return nullptr;
        }
        return new pxs_av_devices{std::move(list)};
    });
}
void pxs_av_devices_free(pxs_av_devices *d) { delete d; }
int pxs_av_devices_count(const pxs_av_devices *d) { return d ? int(d->list.size()) : 0; }
const char *pxs_av_devices_name(const pxs_av_devices *d, int i)
{
    return d && i >= 0 && size_t(i) < d->list.size() ? d->list[size_t(i)].name.c_str() : nullptr;
}

pxs_av_audio *pxs_av_audio_open(int direction, const pxs_av_audio_options *options)
{
    return guard(static_cast<pxs_av_audio *>(nullptr), [&]() -> pxs_av_audio * {
        if (!options || (direction != PXS_AV_INPUT && direction != PXS_AV_OUTPUT) || options->channels < 0
            || options->channels > 32 || options->buffer_frames < 0 || options->buffer_frames > 1 << 20) {
            fail(PXS_AV_ERR_ARGUMENT, "invalid audio options");
            return nullptr;
        }
        av::audio::StreamOptions o;
        if (options->device) o.device = options->device;
        if (options->sample_rate) o.sampleRate = options->sample_rate;
        if (options->channels) o.channels = options->channels;
        o.nullBackend = options->null_backend != 0;
        const size_t buffer = options->buffer_frames ? size_t(options->buffer_frames) : 4096;
        auto a = std::make_unique<pxs_av_audio>();
        a->input = direction == PXS_AV_INPUT;
        // Input: a late reader skips the oldest. Output: what was taken is played, so write() refuses beyond the buffer.
        a->ring = std::make_unique<av::audio::Ring>(o.channels, a->input ? std::max<size_t>(buffer * 4, 1 << 14) : buffer, buffer);
        av::audio::Ring *ring = a->ring.get();
        std::string why;
        if (a->input) {
            a->stream = av::audio::openInput(o, [ring](const float *s, int n) { ring->write(s, size_t(n)); }, &why);
        } else {
            a->stream = av::audio::openOutput(o, [ring](float *s, int n) { ring->read(s, size_t(n)); }, &why);
        }
        if (!a->stream) {
            fail(PXS_AV_ERR_FAILED, why);
            return nullptr;
        }
        return a.release();
    });
}
void pxs_av_audio_free(pxs_av_audio *a) { delete a; }
int pxs_av_audio_read(pxs_av_audio *a, float *samples, int frames)
{
    if (!a || !a->input || !samples || frames < 0) return fail(PXS_AV_ERR_ARGUMENT, "not an input, or no buffer");
    return int(a->ring->read(samples, size_t(frames)));
}
int pxs_av_audio_write(pxs_av_audio *a, const float *samples, int frames)
{
    if (!a || a->input || !samples || frames < 0) return fail(PXS_AV_ERR_ARGUMENT, "not an output, or no buffer");
    return int(a->ring->write(samples, size_t(frames)));
}
#else
pxs_av_devices *pxs_av_devices_new(int, int)
{
    fail(PXS_AV_ERR_UNAVAILABLE, kNotCompiled);
    return nullptr;
}
void pxs_av_devices_free(pxs_av_devices *) {}
int pxs_av_devices_count(const pxs_av_devices *) { return 0; }
const char *pxs_av_devices_name(const pxs_av_devices *, int) { return nullptr; }
pxs_av_audio *pxs_av_audio_open(int, const pxs_av_audio_options *)
{
    fail(PXS_AV_ERR_UNAVAILABLE, kNotCompiled);
    return nullptr;
}
void pxs_av_audio_free(pxs_av_audio *) {}
int pxs_av_audio_read(pxs_av_audio *, float *, int) { return PXS_AV_ERR_UNAVAILABLE; }
int pxs_av_audio_write(pxs_av_audio *, const float *, int) { return PXS_AV_ERR_UNAVAILABLE; }
#endif

}  // extern "C"
