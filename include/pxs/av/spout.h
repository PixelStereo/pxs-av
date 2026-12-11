// Spout (Windows): Direct3D 11 textures shared between applications. D3D objects pass as void*.
#pragma once

#include <pxs/av/video.h>

namespace pxs::av::spout {

std::vector<Source> senders();

class Sender {
public:
    virtual ~Sender() = default;
    virtual bool send(void *texture) = 0;  // ID3D11Texture2D*, on the sender's device
    // The Source::id of this sender in senders() (Spout renames a second sender of a name), to leave it out of a list.
    virtual std::string sourceId() const = 0;
};
// `device`: ID3D11Device*.
std::unique_ptr<Sender> createSender(void *device, const std::string &name, std::string *error = nullptr);

class Receiver {
public:
    virtual ~Receiver() = default;
    // The sender's picture copied into a texture of the receiver (ID3D11Texture2D*, first row the top), in the sender's
    // format: BGRA8, BGRX8 or RGBA8 (UNORM or sRGB), R10G10B10A2, RGBA16 (UNORM or float) or RGBA32 float. Valid until the
    // next call. When the sender goes away, its last picture is kept. nullptr: none yet.
    // `isNew`: false when it is the picture the last call gave.
    virtual void *frame(int *width, int *height, bool *isNew = nullptr) = 0;
    virtual bool connected() const = 0;
};
std::unique_ptr<Receiver> createReceiver(void *device, const std::string &sourceId);

}  // namespace pxs::av::spout
