# pxs-av

Live audio and video for Pixel Stereo applications: network video, GPU texture sharing, video cards and sound cards.
C++17, no Qt, with a C interface for Flutter (`dart:ffi`) and other languages.

pxs-av moves frames and samples. Drawing pictures and widgets stays in
[pxs-qt](https://github.com/PixelStereo/pxs-qt) or in the applications.

## Status

| Transport | Send | Receive | State |
| --- | --- | --- | --- |
| NDI | video | video | working; tested with the NDI 6 runtime on macOS |
| OMT | video | video | working; tested with libomt on macOS |
| Sound cards (miniaudio) | playback | capture | working; tested on the silent device only |
| Syphon (macOS) | Metal texture | Metal texture | working; tested in one process |
| Spout (Windows) | D3D11 texture | D3D11 texture | ported from NyxMap, compiled in CI, **never run**, off by default |
| DeckLink, UltraStudio | playout, with timecode | capture, with timecode | ported from NyxMap; ports, modes and capture tried on an UltraStudio 4K Mini without a signal (macOS), **playout never run** |

CI builds and tests on Linux, macOS and Windows. No real runtime, card or device has been tried on Windows or Linux.

### To do

- DeckLink: try playout, a signal coming in (format detection, timecode) and Linux and Windows on real cards; audio.
- Try Spout (CI only compiles it) and the real runtimes and devices on Linux and Windows.
- NDI and OMT audio and metadata; interlaced video; 10-bit formats on the network transports.
- C interface for Syphon, Spout and DeckLink, and a Dart package.
- CMake install and package config.
- Move NyxMap's Syphon, Spout, DeckLink and sound cards to pxs-av. NyxMap must then drop its own Syphon target: both define the
  same Objective-C classes. pxs-qt may keep its copy of miniaudio, which links beside pxs-av's.

## Used by

[NyxMap](https://github.com/PixelStereo/NyxMap) (NDI and OMT), and [pxs-qt](https://github.com/PixelStereo/pxs-qt)'s `pxs::atc` module (ATC
timecode over NDI and OMT), which [Synop](https://github.com/PixelStereo/Synop) uses.

## Runtimes

NDI and OMT are loaded when first used: building needs neither, and without them every call fails with a message.

| | Looked for, in order |
| --- | --- |
| NDI | the folder given, `NDI_RUNTIME_DIR_V6`, `NDI_RUNTIME_DIR_V5`, next to the program, the installer's places |
| OMT (`libomt` and `libvmx` together) | the folder given, `OMT_LIBRARY_DIR`, next to the program, `/usr/local/lib` |

On Linux, OMT needs the Avahi service: without it libomt would end the process, so pxs-av refuses first.

```sh
python3 scripts/build_omt.py build/runtimes/omt        # git, .NET 8 SDK, clang++
python3 scripts/fetch_ndi.py --accept-ndi-sdk-license build/runtimes/ndi   # read https://ndi.video/sdk/ first
```

DeckLink needs Blackmagic's driver, Desktop Video, loaded when first used from where its installer puts it: without it
there is no port. Building needs nothing but this repository on Linux and macOS; on Windows, MIDL (a Visual Studio
developer prompt), without which the module is turned off with a warning.

## Build

```sh
git submodule update --init
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

From a parent project:

```cmake
add_subdirectory(third_party/pxs-av)
target_link_libraries(app PRIVATE pxs-av::ndi pxs-av::omt pxs-av::audio)
```

| Target | Option (default) | Header |
| --- | --- | --- |
| `pxs-av::core` | always | `pxs/av/video.h`, `convert.h` |
| `pxs-av::ndi` | `PXS_AV_NDI` (ON) | `pxs/av/ndi.h` |
| `pxs-av::omt` | `PXS_AV_OMT` (ON) | `pxs/av/omt.h` |
| `pxs-av::audio` | `PXS_AV_AUDIO` (ON) | `pxs/av/audio.h` |
| `pxs-av::syphon` | `PXS_AV_SYPHON` (ON, macOS) | `pxs/av/syphon.h` |
| `pxs-av::spout` | `PXS_AV_SPOUT` (OFF, Windows) | `pxs/av/spout.h` |
| `pxs-av::decklink` | `PXS_AV_DECKLINK` (ON) | `pxs/av/decklink.h` |
| `pxs-av::c` | always | `pxs/c/pxs_av.h` |
| `pxs_av` (shared `libpxs_av`) | `PXS_AV_BUILD_SHARED_C` (OFF) | `pxs/c/pxs_av.h` |

## Use

```cpp
#include <pxs/av/ndi.h>

std::string error;
auto sender = pxs::av::ndi::createSender({"My show"}, &error);
if (sender) {
    pxs::av::VideoFrame frame;  // a view of your pixels, rows from the top down
    frame.data = pixels;
    frame.width = 1920;
    frame.height = 1080;
    frame.stride = 1920 * 4;
    frame.format = pxs::av::PixelFormat::Bgra;
    sender->send(frame);
}
```

- Receivers are **pulled**: `capture(timeout)` returns a frame valid until the next call. pxs-av starts no thread; each
  object is used from one thread at a time.
- DeckLink is the exception: a card drives its callers. Playout and capture run on the driver's threads; an output
  repeats the latest picture sent at the card's rate, and an input calls back for each frame.
- Times are in 100 ns units. NDI carries a timestamp and a timecode; OMT carries one value, the timecode when there is one.
- `SenderOptions::async` (NDI): the buffer of a sent frame stays the library's until the next `send()` or `flush()`.
- On macOS and iOS the application declares and asks for the microphone and local network permissions itself.
- Syphon learns of servers through the main run loop.

## Tests

The tests need no hardware, SDK or network: NDI and OMT run against stand-in libraries, audio on miniaudio's silent
device, DeckLink on what needs no card. Optional, with what is on the machine:

```sh
PXS_AV_NDI_RUNTIME=/path/to/ndi PXS_AV_OMT_RUNTIME=/path/to/omt ctest --test-dir build   # real send and receive
PXS_AV_DECKLINK_INPUT= ctest --test-dir build -R decklink_input -V    # captures 3 s from the first port
PXS_AV_DECKLINK_OUTPUT= ctest --test-dir build -R decklink_output -V  # plays 5 s of colour bars out of it
cmake -S . -B build -DPXS_AV_NDI_INCLUDE_DIR="/path/to/NDI SDK/include" -DPXS_AV_OMT_INCLUDE_DIR=/path/to/libomt
```

The second checks the declared structures against the SDKs' headers.

## Dependencies

Submodules pinned to commits: miniaudio 0.11.25, Spout2 2.007.018, and Syphon-Framework at `f476167`, a commit of its
main branch: its last release tag (`5`) is more than a hundred commits old.

In the tree: the headers of Blackmagic's DeckLink SDK 12.0 (`third_party/decklink`, Boost Software License).

## Licence

AGPL-3.0-only, with an [additional permission](LICENSE-EXCEPTION.md) for the NDI runtime and the DeckLink driver, or a
commercial licence: see [LICENSING.md](LICENSING.md). Ship [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) with a
binary. [CONTRIBUTING.md](CONTRIBUTING.md) says on what terms contributions are accepted.
