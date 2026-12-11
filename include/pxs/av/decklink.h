// Blackmagic DeckLink and UltraStudio (SDI / HDMI): the ports of the machine, the modes each one plays, pictures played
// out and captured, with their timecode (RP188, else VITC). The driver (Desktop Video) is loaded at run time: without it
// there is simply no port.
//
// Unlike the network transports, a card drives its callers: playout and capture run on the driver's threads.
#pragma once

#include <pxs/av/convert.h>
#include <pxs/av/video.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pxs::av::decklink {

// An SMPTE timecode, as a card carries it.
struct Timecode {
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
    int frames = 0;          // below the timecode rate (24, 25 or 30): above 30 pictures a second, it counts pairs
    bool dropFrame = false;  // 29.97 drop-frame counting
};
inline bool operator==(const Timecode &a, const Timecode &b)
{
    return a.hours == b.hours && a.minutes == b.minutes && a.seconds == b.seconds && a.frames == b.frames &&
           a.dropFrame == b.dropFrame;
}
inline bool operator!=(const Timecode &a, const Timecode &b) { return !(a == b); }

// The driver's version, "12.4"; empty: no driver.
std::string driverVersion();

// The ports that play out and those that take a signal in; none without a driver or a card. Source::id lasts (the card's
// persistent ID, else its topological ID, else its name); Source::name is "DeckLink Duo (1)".
std::vector<Source> outputPorts();
std::vector<Source> inputPorts();
// The modes an output port (its id or name; empty: the first) plays. Empty: no such port.
std::vector<DisplayMode> outputModes(const std::string &port);
// The ports and modes are looked up once and kept: asking the driver over and over makes and drops its connections to
// the system each time, and a crash in macOS's libdispatch came with it. rescan() looks again at the next call (a card
// plugged in, an UltraStudio connected).
void rescan();
// How many times the driver was asked for its ports.
int lookups();

struct OutputOptions {
    std::string port;  // Source::id or name from outputPorts(); empty: the first one
    // DisplayMode::key, played at once (black until the first picture). Empty: the mode of the first picture's size and
    // rate (bestMode).
    std::string mode;
};

struct OutputStatus {
    std::string port;   // its name
    std::string error;  // why nothing plays and nothing will: the output is to be created again
    bool playing = false;
    DisplayMode mode;                           // while playing
    PixelFormat format = PixelFormat::Unknown;  // what goes to the card: Bgra or Uyvy
    int sourceWidth = 0;                        // the last picture's size; another one than the mode's is scaled
    int sourceHeight = 0;
    int late = 0;  // frames the card showed late or dropped
};

// A picture played out. The card's clock asks for each frame and gets the latest one sent, again if none came since: the
// application's rate and the output's need not match. send() from one thread; status() from any.
class Output {
public:
    virtual ~Output() = default;
    // Copies a Bgra or Bgrx picture. `timecode`: carried with it (RP188 in HD, VITC in SD), and counted on while the
    // picture is repeated. false: not taken (another format, or the output has failed).
    virtual bool send(const VideoFrame &frame, const Timecode *timecode = nullptr) = 0;
    virtual OutputStatus status() const = 0;
};
// nullptr: no such port, a mode it does not play, or the driver is not there. A port still held by another output is not
// an error here: it is tried again at the first send(), so that an output can replace one before that one is destroyed.
std::unique_ptr<Output> createOutput(const OutputOptions &options, std::string *error = nullptr);

struct InputFrame {
    // Uyvy (8-bit 4:2:2), V210 (10-bit) or Bgra (an RGB signal), as the card gives it. data == nullptr: no signal.
    VideoFrame video;
    std::optional<Timecode> timecode;  // may be there without a picture
};

struct InputStatus {
    std::string port;  // its name
    std::string mode;  // the mode coming in, "1080p25"; empty until one is detected
    PixelFormat format = PixelFormat::Unknown;
    bool signal = false;
    bool receiving = false;  // frames have come from the card (with or without a signal)
};

// Capture, in whatever mode comes in (format detection). Several inputs on one port share its capture.
class Input {
public:
    virtual ~Input() = default;  // no call to the callback once this returns
    virtual InputStatus status() const = 0;
};
// The callback runs in the driver's thread for each frame: it returns quickly and neither opens nor destroys an input.
// The frame is valid during the call only.
using InputCallback = std::function<void(const InputFrame &)>;
std::unique_ptr<Input> openInput(const std::string &port, InputCallback callback, std::string *error = nullptr);

}  // namespace pxs::av::decklink
