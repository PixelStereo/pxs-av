// Spout (Windows): Direct3D 11 textures shared between applications. D3D objects pass as void*.
#pragma once

#include <pxs/av/video.h>

namespace pxs::av::spout {

std::vector<Source> senders();

class Sender {
public:
    virtual ~Sender() = default;
    virtual bool send(void *texture) = 0;  // ID3D11Texture2D*, on the sender's device
};
// `device`: ID3D11Device*.
std::unique_ptr<Sender> createSender(void *device, const std::string &name, std::string *error = nullptr);

class Receiver {
public:
    virtual ~Receiver() = default;
    // The sender's picture copied into a texture of the receiver (ID3D11Texture2D*, BGRA8 or RGBA8, first row the top),
    // valid until the next call. When the sender goes away, its last picture is kept. nullptr: none yet.
    virtual void *frame(int *width, int *height) = 0;
    virtual bool connected() const = 0;
};
std::unique_ptr<Receiver> createReceiver(void *device, const std::string &sourceId);

}  // namespace pxs::av::spout
