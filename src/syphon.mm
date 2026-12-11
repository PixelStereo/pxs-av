// Syphon, compiled with ARC, from the sources of third_party/syphon (BSD 3-Clause).
#include <pxs/av/syphon.h>

#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <Metal/Metal.h>
#import <Syphon/SyphonMetalClient.h>
#import <Syphon/SyphonServerBase.h>
#import <Syphon/SyphonServerDirectory.h>
#import <Syphon/SyphonSubclassing.h>

namespace pxs::av::syphon {
namespace {

std::string text(NSString *s) { return s ? std::string(s.UTF8String) : std::string(); }

// "Application - Server", either part alone when the other is empty
std::string serverId(NSDictionary *d)
{
    const std::string app = text(d[SyphonServerDescriptionAppNameKey]), name = text(d[SyphonServerDescriptionNameKey]);
    if (app.empty()) return name;
    return name.empty() ? app : app + " - " + name;
}

class MetalServer final : public Server {
public:
    MetalServer(id<MTLDevice> device, SyphonServerBase *server) : m_device(device), m_server(server) {}
    ~MetalServer() override
    {
        @autoreleasepool {
            [m_server stop];
        }
    }
    bool record(void *commandBuffer, void *texture) override
    {
        @autoreleasepool {
            id<MTLTexture> source = (__bridge id<MTLTexture>)texture;
            id<MTLCommandBuffer> commands = (__bridge id<MTLCommandBuffer>)commandBuffer;
            if (!source || !commands || source.pixelFormat != MTLPixelFormatBGRA8Unorm) return false;
            IOSurfaceRef surface = [m_server newSurfaceForWidth:source.width height:source.height options:nil];
            if (!surface) return false;
            const IOSurfaceID surfaceId = IOSurfaceGetID(surface);
            if (!m_texture || m_surfaceId != surfaceId) {
                auto *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                width:source.width
                                                                               height:source.height
                                                                            mipmapped:NO];
                desc.storageMode = MTLStorageModeShared;
                m_texture = [m_device newTextureWithDescriptor:desc iosurface:surface plane:0];
                m_surfaceId = surfaceId;
            }
            CFRelease(surface);
            if (!m_texture) return false;
            id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
            if (!blit) return false;
            [blit copyFromTexture:source
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(0, 0, 0)
                       sourceSize:MTLSizeMake(source.width, source.height, 1)
                        toTexture:m_texture
                 destinationSlice:0
                 destinationLevel:0
                destinationOrigin:MTLOriginMake(0, 0, 0)];
            [blit endEncoding];
            return true;
        }
    }
    void publish() override
    {
        @autoreleasepool {
            [m_server publish];
        }
    }
    bool hasClients() const override { return m_server.hasClients; }
    std::string sourceId() const override
    {
        @autoreleasepool {
            NSString *own = (NSString *)m_server.serverDescription[SyphonServerDescriptionUUIDKey];
            for (NSDictionary *d in [[SyphonServerDirectory sharedDirectory] servers])
                if ([d[SyphonServerDescriptionUUIDKey] isEqual:own]) return serverId(d);
            return std::string();
        }
    }

private:
    id<MTLDevice> m_device;
    SyphonServerBase *m_server;
    id<MTLTexture> m_texture = nil;
    IOSurfaceID m_surfaceId = 0;
};

class MetalClient final : public Client {
public:
    MetalClient(id<MTLDevice> device, std::string id) : m_device(device), m_id(std::move(id)) {}
    ~MetalClient() override
    {
        @autoreleasepool {
            [m_client stop];
            m_client = nil;
            m_image = nil;
        }
    }
    void *frame(int *width, int *height, bool *isNew) override
    {
        @autoreleasepool {
            if (isNew) *isNew = false;
            if (m_client && !m_client.isValid) {
                [m_client stop];
                m_client = nil;
            }
            if (!m_client) {
                for (NSDictionary *d in [[SyphonServerDirectory sharedDirectory] servers]) {
                    if (serverId(d) != m_id) continue;
                    m_client = [[SyphonMetalClient alloc] initWithServerDescription:d device:m_device options:nil newFrameHandler:nil];
                    break;
                }
            }
            if (m_client && m_client.hasNewFrame) {
                id<MTLTexture> image = [m_client newFrameImage];
                if (image) {
                    m_image = image;
                    if (isNew) *isNew = true;
                }
            }
            if (!m_image) return nullptr;
            if (width) *width = int(m_image.width);
            if (height) *height = int(m_image.height);
            return (__bridge void *)m_image;
        }
    }

private:
    id<MTLDevice> m_device;
    std::string m_id;
    SyphonMetalClient *m_client = nil;
    id<MTLTexture> m_image = nil;
};

}  // namespace

std::vector<Source> servers()
{
    std::vector<Source> out;
    @autoreleasepool {
        for (NSDictionary *d in [[SyphonServerDirectory sharedDirectory] servers]) {
            const std::string id = serverId(d);
            out.push_back({id, id});
        }
    }
    return out;
}

std::unique_ptr<Server> createServer(void *device, const std::string &name, std::string *error)
{
    @autoreleasepool {
        id<MTLDevice> d = (__bridge id<MTLDevice>)device;
        SyphonServerBase *server = nil;
        if (d) server = [[SyphonServerBase alloc] initWithName:[NSString stringWithUTF8String:name.c_str()] options:nil];
        if (!server) {
            if (error) *error = "Syphon could not start on this Metal device";
            return nullptr;
        }
        return std::make_unique<MetalServer>(d, server);
    }
}

std::unique_ptr<Client> createClient(void *device, const std::string &sourceId)
{
    id<MTLDevice> d = (__bridge id<MTLDevice>)device;
    return d ? std::make_unique<MetalClient>(d, sourceId) : nullptr;
}

}  // namespace pxs::av::syphon
