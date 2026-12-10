// NDI(R), through the NDI runtime loaded at run time: building needs no NDI SDK, and a machine without it gets a clear
// error. NDI is a registered trademark of Vizrt NDI AB (https://ndi.video).
//
// Looked for: LoadOptions::folder, NDI_RUNTIME_DIR_V6, NDI_RUNTIME_DIR_V5, next to the program, then the usual places.
#pragma once

#include <pxs/av/video.h>

namespace pxs::av::ndi {

// The library file that would be loaded, without loading it (to show it); empty: none found on disk.
std::string locate(const LoadOptions &options = {});

// Loads the library once (never unloaded). A failed attempt is tried again at the next call.
Runtime runtime(const LoadOptions &options = {});

// All three give nullptr, with `error` saying why, when the runtime is missing or too old.
// Sends Bgra, Bgrx, Rgba, Rgbx and Uyvy.
std::unique_ptr<VideoSender> createSender(const SenderOptions &options, std::string *error = nullptr);
// `sourceId`: Source::id from a finder ("MACHINE (Name)").
std::unique_ptr<VideoReceiver> createReceiver(const std::string &sourceId, const ReceiverOptions &options = {},
                                              std::string *error = nullptr);
std::unique_ptr<Finder> createFinder(const LoadOptions &options = {}, std::string *error = nullptr);

}  // namespace pxs::av::ndi
