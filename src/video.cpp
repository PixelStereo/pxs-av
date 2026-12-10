#include <pxs/av/video.h>

namespace pxs::av {

int minimumStride(PixelFormat format, int width)
{
    if (width <= 0 || width > 1 << 20) return 0;
    switch (format) {
    case PixelFormat::Bgra:
    case PixelFormat::Bgrx:
    case PixelFormat::Rgba:
    case PixelFormat::Rgbx: return width * 4;
    case PixelFormat::Uyvy: return (width + 1) / 2 * 4;
    case PixelFormat::V210: return ((width + 47) / 48) * 128;
    case PixelFormat::Unknown: break;
    }
    return 0;
}

bool isValid(const VideoFrame &f)
{
    const int row = minimumStride(f.format, f.width);
    // The transports take sizes in an int: a picture beyond that is refused
    return f.data && row > 0 && f.height > 0 && f.stride >= row && int64_t(f.stride) * f.height <= INT32_MAX && f.fpsN > 0
        && f.fpsD > 0;
}

}  // namespace pxs::av
