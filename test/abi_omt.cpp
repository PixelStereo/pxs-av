// src/omt_abi.h against libomt.h (compiled when PXS_AV_OMT_INCLUDE_DIR names it).
#include <libomt.h>

#include "omt_abi.h"

#include <cstddef>

namespace abi = pxs::av::omt::abi;
#define SAME(m) static_assert(offsetof(abi::MediaFrame, m) == offsetof(OMTMediaFrame, m) && sizeof(abi::MediaFrame::m) == sizeof(OMTMediaFrame::m), #m)
static_assert(sizeof(abi::MediaFrame) == sizeof(OMTMediaFrame), "size");
SAME(Type); SAME(Timestamp); SAME(Codec); SAME(Width); SAME(Height); SAME(Stride); SAME(Flags); SAME(FrameRateN);
SAME(FrameRateD); SAME(AspectRatio); SAME(ColorSpace); SAME(SampleRate); SAME(Channels); SAME(SamplesPerChannel); SAME(Data);
SAME(DataLength); SAME(CompressedData); SAME(CompressedLength); SAME(FrameMetadata); SAME(FrameMetadataLength);
static_assert(abi::kVideo == OMTFrameType_Video && abi::kBGRA == OMTCodec_BGRA && abi::kUYVY == OMTCodec_UYVY, "codec");
static_assert(abi::kBT601 == OMTColorSpace_BT601 && abi::kBT709 == OMTColorSpace_BT709 && abi::kFlagAlpha == OMTVideoFlags_Alpha, "flags");
static_assert(abi::kPreferUYVY == OMTPreferredVideoFormat_UYVY && abi::kPreferBGRA == OMTPreferredVideoFormat_BGRA, "format");

int main() { return 0; }
