/* pxs-av's C interface: NDI, OMT and the sound cards, for a program that is not C++ (Flutter through dart:ffi, a script).
 *
 * Rules, the same for every function:
 *  - Nothing throws: a failure is a status (a negative number) or NULL; pxs_av_last_error() then says why, on that thread.
 *  - One object from one thread at a time. Receiving is pulled: no callback ever enters the caller's language.
 *  - Text is UTF-8, NUL-terminated. A structure of options left at zero means the defaults.
 *  - An object is freed with its pxs_av_<name>_free; NULL is fine.
 * Syphon and Spout share GPU textures and have a C++ interface only (pxs/av/syphon.h, spout.h). */
#ifndef PXS_C_PXS_AV_H
#define PXS_C_PXS_AV_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(PXS_AV_SHARED)
#if defined(PXS_AV_BUILDING)
#define PXS_AV_API __declspec(dllexport)
#else
#define PXS_AV_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PXS_AV_API __attribute__((visibility("default")))
#else
#define PXS_AV_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PXS_AV_API_VERSION 1

enum {
    PXS_AV_OK = 0,
    PXS_AV_ERR_ARGUMENT = -1,    /* a NULL, a size or a number that cannot be */
    PXS_AV_ERR_UNAVAILABLE = -2, /* not compiled in, or its runtime is missing */
    PXS_AV_ERR_FAILED = -3,      /* the transport or the device refused */
    PXS_AV_ERR_INTERNAL = -4     /* an exception was caught at the boundary: a bug, say it */
};
enum { PXS_AV_NDI = 0, PXS_AV_OMT = 1 };
enum { PXS_AV_BGRA = 1, PXS_AV_BGRX = 2, PXS_AV_RGBA = 3, PXS_AV_RGBX = 4, PXS_AV_UYVY = 5, PXS_AV_V210 = 6 };
#define PXS_AV_NO_TIMECODE INT64_MAX

PXS_AV_API int pxs_av_api_version(void);
PXS_AV_API const char *pxs_av_last_error(void); /* "" when none; valid until the next failure on this thread */

/* ---- video ---- */

typedef struct {
    const uint8_t *data; /* rows from the top down */
    int32_t width, height, stride;
    int32_t format;       /* PXS_AV_BGRA... */
    int32_t fps_n, fps_d;
    int64_t timestamp;    /* 100 ns */
    int64_t timecode;     /* 100 ns from midnight, or PXS_AV_NO_TIMECODE */
} pxs_av_frame;

/* PXS_AV_OK: `transport` can be used (its runtime is found in `folder`, which may be NULL, or on the machine). */
PXS_AV_API int pxs_av_runtime(int transport, const char *folder);

typedef struct {
    const char *name;   /* the source's name */
    const char *folder; /* of the runtime, may be NULL */
    int32_t async;      /* NDI: a frame sent stays the library's until the next send or flush */
    int32_t clock;      /* NDI: send is paced at the frame rate */
    int32_t quality;    /* OMT: 0, 1, 50 or 100 */
} pxs_av_sender_options;
typedef struct pxs_av_sender pxs_av_sender;
PXS_AV_API pxs_av_sender *pxs_av_sender_new(int transport, const pxs_av_sender_options *options);
PXS_AV_API void pxs_av_sender_free(pxs_av_sender *sender);
PXS_AV_API int pxs_av_sender_send(pxs_av_sender *sender, const pxs_av_frame *frame);
PXS_AV_API void pxs_av_sender_flush(pxs_av_sender *sender);
PXS_AV_API int pxs_av_sender_receivers(const pxs_av_sender *sender); /* -1: unknown */

typedef struct pxs_av_finder pxs_av_finder;
PXS_AV_API pxs_av_finder *pxs_av_finder_new(int transport, const char *folder);
PXS_AV_API void pxs_av_finder_free(pxs_av_finder *finder);
/* Looks again and gives the number of sources; their strings are valid until the next call or the finder's end. */
PXS_AV_API int pxs_av_finder_update(pxs_av_finder *finder);
PXS_AV_API const char *pxs_av_finder_source_id(const pxs_av_finder *finder, int index);
PXS_AV_API const char *pxs_av_finder_source_name(const pxs_av_finder *finder, int index);

typedef struct pxs_av_receiver pxs_av_receiver;
/* `preferred_format`: PXS_AV_BGRA (also 0), PXS_AV_RGBA or PXS_AV_UYVY. */
PXS_AV_API pxs_av_receiver *pxs_av_receiver_new(int transport, const char *source_id, int preferred_format, const char *folder);
PXS_AV_API void pxs_av_receiver_free(pxs_av_receiver *receiver);
/* 1: `frame` is filled, its pixels valid until the next capture or the receiver's end; 0: none within the time. */
PXS_AV_API int pxs_av_receiver_capture(pxs_av_receiver *receiver, int timeout_ms, pxs_av_frame *frame);

/* ---- audio: interleaved 32-bit float ---- */

enum { PXS_AV_INPUT = 0, PXS_AV_OUTPUT = 1 };
typedef struct pxs_av_devices pxs_av_devices;
PXS_AV_API pxs_av_devices *pxs_av_devices_new(int direction, int null_backend); /* the default one first */
PXS_AV_API void pxs_av_devices_free(pxs_av_devices *devices);
PXS_AV_API int pxs_av_devices_count(const pxs_av_devices *devices);
PXS_AV_API const char *pxs_av_devices_name(const pxs_av_devices *devices, int index);

typedef struct {
    const char *device; /* NULL or "": the system's default */
    int32_t sample_rate; /* 0: 48000 */
    int32_t channels;    /* 0: 2 */
    int32_t null_backend;
    int32_t buffer_frames; /* the most kept waiting between the device and the caller; 0: 4096 */
} pxs_av_audio_options;
typedef struct pxs_av_audio pxs_av_audio;
PXS_AV_API pxs_av_audio *pxs_av_audio_open(int direction, const pxs_av_audio_options *options);
PXS_AV_API void pxs_av_audio_free(pxs_av_audio *audio);
/* Input: fills `frames` frames, silence where nothing came yet; gives the frames really read. */
PXS_AV_API int pxs_av_audio_read(pxs_av_audio *audio, float *samples, int frames);
/* Output: gives the frames taken (fewer when the buffer is full). */
PXS_AV_API int pxs_av_audio_write(pxs_av_audio *audio, const float *samples, int frames);

#ifdef __cplusplus
}
#endif
#endif
