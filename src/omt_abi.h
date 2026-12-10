// The parts of libomt.h pxs-av calls, declared again so that building needs no OMT (Open Media Transport, MIT license,
// github.com/openmediatransport/libomt). test/abi_omt.cpp compares them with the real header.
#pragma once

#include <cstdint>

namespace pxs::av::omt::abi {

struct MediaFrame {
    int Type;
    int64_t Timestamp;
    int Codec;
    int Width, Height, Stride;
    int Flags;
    int FrameRateN, FrameRateD;
    float AspectRatio;
    int ColorSpace;
    int SampleRate, Channels, SamplesPerChannel;
    void *Data;
    int DataLength;
    void *CompressedData;
    int CompressedLength;
    void *FrameMetadata;
    int FrameMetadataLength;
};
constexpr int kVideo = 2;  // OMTFrameType_Video
constexpr int kBGRA = 0x41524742, kUYVY = 0x59565955;
constexpr int kBT601 = 601, kBT709 = 709;
constexpr int kFlagAlpha = 2;
constexpr int kPreferUYVY = 0, kPreferBGRA = 2;
constexpr int kReceiveDefault = 0;

}  // namespace pxs::av::omt::abi
