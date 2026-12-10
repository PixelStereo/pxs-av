// A stand-in for libomt: the same functions, a "network" that is this process. Like the real one, it needs its codec
// (fake_vmx.cpp) loaded before it.
#include "omt_abi.h"

#include <map>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#define FAKE extern "C" __declspec(dllexport)
static bool codecLoaded() { return GetModuleHandleW(L"libvmx.dll") != nullptr; }
#else
#include <dlfcn.h>
#define FAKE extern "C" __attribute__((visibility("default")))
static bool codecLoaded() { return dlsym(RTLD_DEFAULT, "fake_vmx_marker") != nullptr; }
#endif

using namespace pxs::av::omt::abi;

namespace {
struct Send {
    std::string name;
    MediaFrame frame{};
    std::vector<uint8_t> pixels;
    int serial = 0;
};
struct Recv {
    std::string name;
    MediaFrame frame{};
    std::vector<uint8_t> pixels;
    int seen = 0;
};
std::map<std::string, Send *> senders;
std::vector<std::string> names;
std::vector<char *> pointers;
}  // namespace

FAKE void *omt_send_create(const char *name, int)
{
    if (!codecLoaded()) return nullptr;
    auto *s = new Send;
    s->name = name;
    senders[s->name] = s;
    return s;
}
FAKE void omt_send_destroy(void *p)
{
    auto *s = static_cast<Send *>(p);
    senders.erase(s->name);
    delete s;
}
FAKE int omt_send(void *p, MediaFrame *f)
{
    auto *s = static_cast<Send *>(p);
    s->frame = *f;
    const auto *data = static_cast<const uint8_t *>(f->Data);
    s->pixels.assign(data, data + f->DataLength);
    ++s->serial;
    return f->DataLength;
}
FAKE int omt_send_connections(void *) { return 1; }
FAKE char **omt_discovery_getaddresses(int *n)
{
    names.clear();
    pointers.clear();
    for (const auto &s : senders) names.push_back(s.first);
    for (auto &s : names) pointers.push_back(&s[0]);
    *n = int(pointers.size());
    return pointers.data();
}
FAKE void *omt_receive_create(const char *address, int, int, int)
{
    auto *r = new Recv;
    r->name = address;
    return r;
}
FAKE void omt_receive_destroy(void *p) { delete static_cast<Recv *>(p); }
FAKE MediaFrame *omt_receive(void *p, int, int)
{
    auto *r = static_cast<Recv *>(p);
    const auto it = senders.find(r->name);
    if (it == senders.end() || it->second->serial == r->seen) return nullptr;
    r->seen = it->second->serial;
    r->frame = it->second->frame;
    r->pixels = it->second->pixels;
    r->frame.Data = r->pixels.data();
    return &r->frame;
}
