// Syphon (macOS): Metal textures shared between applications, without a copy to the CPU. Metal objects pass as void* so
// that this header stays C++.
#pragma once

#include <pxs/av/video.h>

namespace pxs::av::syphon {

// The servers of the machine. Syphon learns of them through the main run loop: an application without one sees none.
std::vector<Source> servers();

class Server {
public:
    virtual ~Server() = default;
    // Encodes the copy of `texture` (id<MTLTexture>, BGRA8Unorm) into the server's surface on `commandBuffer`
    // (id<MTLCommandBuffer>, with no encoder open). First row: the bottom of the picture, as Syphon expects.
    virtual bool record(void *commandBuffer, void *texture) = 0;
    // Announces the recorded picture to the clients, once the command buffer has completed.
    virtual void publish() = 0;
    virtual bool hasClients() const = 0;
};
// `device`: id<MTLDevice>.
std::unique_ptr<Server> createServer(void *device, const std::string &name, std::string *error = nullptr);

class Client {
public:
    virtual ~Client() = default;
    // The newest picture as an id<MTLTexture> owned by the client, valid until the next call; nullptr: none yet.
    virtual void *frame(int *width, int *height) = 0;
};
// `sourceId`: Source::id from servers(). The server is looked for again at each frame() until it appears.
std::unique_ptr<Client> createClient(void *device, const std::string &sourceId);

}  // namespace pxs::av::syphon
