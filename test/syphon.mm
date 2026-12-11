// A Syphon server and a client in this process: a picture published and received. Skipped without a Metal device.
#include <pxs/av/syphon.h>

#include "check.h"

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <string>
#include <vector>

static void spin() { CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false); }

int main()
{
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) return kSkipped;
        std::string error;
        auto server = pxs::av::syphon::createServer((__bridge void *)device, "pxs-av test", &error);
        CHECK(server);
        if (!server) return done();

        auto *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:64 height:32 mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        id<MTLTexture> source = [device newTextureWithDescriptor:desc];
        std::vector<uint8_t> picture(64 * 32 * 4);
        for (size_t i = 0; i < picture.size(); i += 4) picture[i] = 10, picture[i + 1] = 20, picture[i + 2] = 30, picture[i + 3] = 255;
        [source replaceRegion:MTLRegionMake2D(0, 0, 64, 32) mipmapLevel:0 withBytes:picture.data() bytesPerRow:64 * 4];
        id<MTLCommandQueue> queue = [device newCommandQueue];
        auto publish = [&] {
            id<MTLCommandBuffer> commands = [queue commandBuffer];
            CHECK(server->record((__bridge void *)commands, (__bridge void *)source));
            [commands commit];
            [commands waitUntilCompleted];
            server->publish();
        };

        std::string found;
        for (int i = 0; i < 100 && found.empty(); ++i) {
            spin();
            for (const auto &s : pxs::av::syphon::servers())
                if (s.id.find("pxs-av test") != std::string::npos) found = s.id;
        }
        CHECK(!found.empty());
        auto client = pxs::av::syphon::createClient((__bridge void *)device, found);
        CHECK(client);
        void *image = nullptr;
        int w = 0, h = 0;
        for (int i = 0; client && i < 100 && !image; ++i) {
            publish();
            spin();
            image = client->frame(&w, &h);
        }
        CHECK(image && w == 64 && h == 32);
        if (image) {
            publish();
            spin();
            uint8_t px[4] = {};
            [(__bridge id<MTLTexture>)client->frame(&w, &h) getBytes:px bytesPerRow:4 fromRegion:MTLRegionMake2D(5, 5, 1, 1) mipmapLevel:0];
            CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
            CHECK(server->hasClients());
            bool isNew = true;
            client->frame(&w, &h, &isNew);  // nothing published since the last call
            CHECK(!isNew);
            bool listed = false;
            for (const auto &source : pxs::av::syphon::servers()) listed = listed || source.id == server->sourceId();
            CHECK(listed);
        }
    }
    return done();
}
