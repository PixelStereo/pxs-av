// The parts of the NDI SDK's C interface pxs-av calls, declared again so that building needs no SDK: they match
// Processing.NDI.structs.h, Find.h, Send.h and Recv.h of SDK 5 and 6 (those headers are MIT licensed, copyright Vizrt
// NDI AB). test/abi_ndi.cpp compares them with the real headers.
#pragma once

#include <cstdint>

namespace pxs::av::ndi::abi {

struct SendCreate {
    const char *p_ndi_name;
    const char *p_groups;
    bool clock_video, clock_audio;
};
struct VideoFrameV2 {
    int xres, yres;
    uint32_t FourCC;
    int frame_rate_N, frame_rate_D;
    float picture_aspect_ratio;
    int frame_format_type;
    int64_t timecode;
    uint8_t *p_data;
    int line_stride_in_bytes;
    const char *p_metadata;
    int64_t timestamp;
};
struct FindCreate {
    bool show_local_sources;
    const char *p_groups;
    const char *p_extra_ips;
};
struct Source {
    const char *p_ndi_name;
    const char *p_url_address;
};
struct RecvCreateV3 {
    Source source_to_connect_to;
    int color_format;  // NDIlib_recv_color_format_e
    int bandwidth;     // NDIlib_recv_bandwidth_e
    bool allow_video_fields;
    const char *p_ndi_recv_name;
};

constexpr uint32_t fourcc(char a, char b, char c, char d)
{
    return uint32_t(uint8_t(a)) | (uint32_t(uint8_t(b)) << 8) | (uint32_t(uint8_t(c)) << 16) | (uint32_t(uint8_t(d)) << 24);
}
constexpr uint32_t kBGRA = fourcc('B', 'G', 'R', 'A'), kBGRX = fourcc('B', 'G', 'R', 'X');
constexpr uint32_t kRGBA = fourcc('R', 'G', 'B', 'A'), kRGBX = fourcc('R', 'G', 'B', 'X');
constexpr uint32_t kUYVY = fourcc('U', 'Y', 'V', 'Y');
constexpr int kProgressive = 1;
constexpr int kRecvBGRX_BGRA = 0, kRecvUYVY_BGRA = 1, kRecvRGBX_RGBA = 2;
constexpr int kRecvBandwidthLowest = 0;
constexpr int kRecvBandwidthHighest = 100;
constexpr int kFrameVideo = 1;

}  // namespace pxs::av::ndi::abi
