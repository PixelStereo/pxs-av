// A second, ordinary miniaudio in the same program (as pxs-qt compiles one): it links, and both work.
#define NOMINMAX
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#include <miniaudio.h>

#include <pxs/av/audio.h>

#include "check.h"

int main()
{
    ma_context context;
    const ma_backend silent = ma_backend_null;
    CHECK(ma_context_init(&silent, 1, nullptr, &context) == MA_SUCCESS);
    CHECK(!pxs::av::audio::devices(pxs::av::audio::Direction::Output, nullptr, true).empty());
    ma_context_uninit(&context);
    return done();
}
