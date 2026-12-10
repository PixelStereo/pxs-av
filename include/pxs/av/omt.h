// OMT (Open Media Transport, MIT), through libomt and its codec libvmx loaded at run time from the same folder.
//
// Looked for: LoadOptions::folder, OMT_LIBRARY_DIR, next to the program, then the usual places.
//
// On Linux libomt announces and finds sources through Avahi and ends the process when avahi-daemon is not running: every
// function here checks for it first and fails instead.
#pragma once

#include <pxs/av/video.h>

namespace pxs::av::omt {

Runtime runtime(const LoadOptions &options = {});
// The library file that would be loaded, without loading it (to show it); empty: none found on disk.
std::string locate(const LoadOptions &options = {});

// Sends Bgra, Bgrx and Uyvy. OMT carries one time per frame: VideoFrame::timecode when there is one, else timestamp.
// A received frame gives it as `timestamp`.
std::unique_ptr<VideoSender> createSender(const SenderOptions &options, std::string *error = nullptr);
// `sourceId`: an address from a finder.
std::unique_ptr<VideoReceiver> createReceiver(const std::string &sourceId, const ReceiverOptions &options = {},
                                              std::string *error = nullptr);
std::unique_ptr<Finder> createFinder(const LoadOptions &options = {}, std::string *error = nullptr);

}  // namespace pxs::av::omt
