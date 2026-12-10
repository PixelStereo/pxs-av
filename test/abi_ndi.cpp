// src/ndi_abi.h against the NDI SDK's own headers (compiled when PXS_AV_NDI_INCLUDE_DIR names them).
#include <Processing.NDI.Lib.h>

#include "ndi_abi.h"

#include <cstddef>

namespace abi = pxs::av::ndi::abi;
#define SAME_SIZE(a, b) static_assert(sizeof(abi::a) == sizeof(b), "size of " #b)
#define SAME(a, b, m, n) static_assert(offsetof(abi::a, m) == offsetof(b, n) && sizeof(abi::a::m) == sizeof(b::n), #b "::" #n)
#define SAME_M(a, b, m) SAME(a, b, m, m)

SAME_SIZE(SendCreate, NDIlib_send_create_t);
SAME_M(SendCreate, NDIlib_send_create_t, p_ndi_name);
SAME_M(SendCreate, NDIlib_send_create_t, p_groups);
SAME_M(SendCreate, NDIlib_send_create_t, clock_video);
SAME_M(SendCreate, NDIlib_send_create_t, clock_audio);
SAME_SIZE(VideoFrameV2, NDIlib_video_frame_v2_t);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, xres);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, yres);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, FourCC);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, frame_rate_N);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, frame_rate_D);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, picture_aspect_ratio);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, frame_format_type);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, timecode);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, p_data);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, line_stride_in_bytes);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, p_metadata);
SAME_M(VideoFrameV2, NDIlib_video_frame_v2_t, timestamp);
SAME_SIZE(FindCreate, NDIlib_find_create_t);
SAME_M(FindCreate, NDIlib_find_create_t, show_local_sources);
SAME_M(FindCreate, NDIlib_find_create_t, p_groups);
SAME_M(FindCreate, NDIlib_find_create_t, p_extra_ips);
SAME_SIZE(Source, NDIlib_source_t);
SAME_M(Source, NDIlib_source_t, p_ndi_name);
SAME_M(Source, NDIlib_source_t, p_url_address);
SAME_SIZE(RecvCreateV3, NDIlib_recv_create_v3_t);
SAME_M(RecvCreateV3, NDIlib_recv_create_v3_t, source_to_connect_to);
SAME_M(RecvCreateV3, NDIlib_recv_create_v3_t, color_format);
SAME_M(RecvCreateV3, NDIlib_recv_create_v3_t, bandwidth);
SAME_M(RecvCreateV3, NDIlib_recv_create_v3_t, allow_video_fields);
SAME_M(RecvCreateV3, NDIlib_recv_create_v3_t, p_ndi_recv_name);

static_assert(abi::kBGRA == uint32_t(NDIlib_FourCC_video_type_BGRA) && abi::kBGRX == uint32_t(NDIlib_FourCC_video_type_BGRX), "BGR");
static_assert(abi::kRGBA == uint32_t(NDIlib_FourCC_video_type_RGBA) && abi::kRGBX == uint32_t(NDIlib_FourCC_video_type_RGBX), "RGB");
static_assert(abi::kUYVY == uint32_t(NDIlib_FourCC_video_type_UYVY), "UYVY");
static_assert(abi::kProgressive == NDIlib_frame_format_type_progressive && abi::kFrameVideo == NDIlib_frame_type_video, "types");
static_assert(abi::kRecvBGRX_BGRA == NDIlib_recv_color_format_BGRX_BGRA && abi::kRecvUYVY_BGRA == NDIlib_recv_color_format_UYVY_BGRA, "recv");
static_assert(abi::kRecvRGBX_RGBA == NDIlib_recv_color_format_RGBX_RGBA && abi::kRecvBandwidthHighest == NDIlib_recv_bandwidth_highest, "recv");

int main() { return 0; }
