// Video frames, and the senders, receivers and finders every network transport implements. No Qt, no graphics API.
#pragma once

#include <climits>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pxs::av {

// Packed formats only: one plane, `stride` bytes per row.
enum class PixelFormat { Unknown = 0, Bgra = 1, Bgrx = 2, Rgba = 3, Rgbx = 4, Uyvy = 5, V210 = 6 };

// No timecode (also NDI's "synthesize one").
constexpr int64_t kNoTimecode = INT64_MAX;

// A view of a picture: it owns nothing. Rows run from the top of the picture to the bottom.
struct VideoFrame {
    const uint8_t *data = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0;
    PixelFormat format = PixelFormat::Unknown;
    int fpsN = 60;
    int fpsD = 1;
    int64_t timestamp = 0;           // 100 ns units, any origin
    int64_t timecode = kNoTimecode;  // 100 ns from midnight
};

// The bytes one row of `width` pixels takes at least (0: unknown format).
int minimumStride(PixelFormat format, int width);
// A frame a sender can read: data, positive sizes and rate, a known format and a stride that holds a row.
bool isValid(const VideoFrame &frame);

// Something on the network or on the machine that can be received.
struct Source {
    std::string id;    // what a receiver is opened with
    std::string name;  // what to show
};

// Where a runtime library (NDI, OMT) is looked for: `folder`, then the transport's environment variables, then next to the
// program and next to pxs-av itself, then (searchSystem) the places its installer uses and the system's search path.
struct LoadOptions {
    std::string folder;        // UTF-8
    bool searchSystem = true;  // false: `folder` only (tests, an application that wants only what it ships)
};

struct Runtime {
    bool ok = false;
    std::string path;   // the library loaded
    std::string error;  // why there is none
};

struct SenderOptions {
    std::string name = "pxs-av";
    LoadOptions load;
    // NDI only: send_video_async. The buffer of a frame sent then stays the library's until the next send() or flush().
    bool async = false;
    // NDI only: the library paces send() at the frame rate.
    bool clock = false;
    // OMT only: 0 automatic, 1 low, 50 medium, 100 high.
    int quality = 0;
};

// One thread at a time for each object.
class VideoSender {
public:
    virtual ~VideoSender() = default;
    // false: the frame was not sent (invalid, or a format the transport does not take).
    virtual bool send(const VideoFrame &frame) = 0;
    // The last frame's buffer is the caller's again (NDI asynchronous sending).
    virtual void flush() {}
    // Receivers connected, -1 when the transport does not say.
    virtual int receivers() const { return -1; }
};

struct ReceiverOptions {
    std::string name = "pxs-av";  // how this receiver introduces itself (NDI)
    LoadOptions load;
    // The format asked for: Bgra, Rgba or Uyvy. A transport may deliver another one (the frame says which); OMT has no
    // RGBA and gives BGRA.
    PixelFormat preferred = PixelFormat::Bgra;
    // NDI only: the source's small preview stream, for a receiver that needs little more than the timecodes.
    bool lowBandwidth = false;
};

// Pulled: no thread and no callback of its own. One thread at a time for each object.
class VideoReceiver {
public:
    virtual ~VideoReceiver() = default;
    // The next picture, waited for at most `timeoutMs`. nullptr: none. The frame and its pixels stay valid until the next
    // call or the receiver's destruction.
    virtual const VideoFrame *capture(int timeoutMs) = 0;
};

// Keeps listening while it lives: the sources of a network take a moment to be found.
class Finder {
public:
    virtual ~Finder() = default;
    virtual std::vector<Source> sources() = 0;
};

}  // namespace pxs::av
