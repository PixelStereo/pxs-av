// Spout2 (BSD 2-Clause, third_party/spout2), Direct3D 11 only. Windows only. Never run: see README.
#include <pxs/av/spout.h>

#include "SpoutDX.h"

#include <d3d11.h>

#include <chrono>
#include <mutex>
#include <set>

namespace pxs::av::spout {
namespace {

class DxSender final : public Sender {
public:
    DxSender() = default;
    ~DxSender() override { m_sender.ReleaseSender(); }
    bool open(ID3D11Device *device, const std::string &name)
    {
        if (!device || !m_sender.OpenDirectX11(device)) return false;
        m_sender.SetSenderName(name.c_str());
        return true;
    }
    bool send(void *texture) override { return texture && m_sender.SendTexture(static_cast<ID3D11Texture2D *>(texture)); }
    std::string sourceId() const override { return m_sender.GetName(); }

private:
    mutable spoutDX m_sender;  // GetName() is not const
};

class DxReceiver final : public Receiver {
public:
    DxReceiver(ID3D11Device *device, std::string name) : m_device(device), m_name(std::move(name)) {}
    ~DxReceiver() override
    {
        if (m_texture) m_texture->Release();
        m_receiver.ReleaseReceiver();
        m_receiver.CloseDirectX11();
    }
    void *frame(int *width, int *height, bool *isNew) override
    {
        if (isNew) *isNew = false;
        if (!m_open) {
            if (!m_receiver.OpenDirectX11(m_device)) return nullptr;
            m_receiver.SetReceiverName(m_name.c_str());  // that sender only (waited for when it is not there)
            m_open = true;
        }
        // Not there: looked for again twice a second, not at every call (Spout waits a little each time it lets go)
        const auto now = std::chrono::steady_clock::now();
        if (!(m_gone && now < m_retry)) {
            m_gone = !m_receiver.ReceiveTexture(&m_texture) || !m_receiver.IsConnected();
            if (m_gone) m_retry = now + std::chrono::milliseconds(500);
            else if (m_receiver.IsUpdated()) {  // a new sender, or another size: copied from the next call on
                if (!resize()) return nullptr;
            } else if (isNew) *isNew = m_receiver.IsFrameNew();
        }
        if (!m_texture) return nullptr;
        if (width) *width = m_width;
        if (height) *height = m_height;
        return m_texture;
    }
    bool connected() const override { return m_open && !m_gone; }

private:
    static bool supported(DXGI_FORMAT format)
    {
        switch (format) {
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8X8_UNORM:
        case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R16G16B16A16_UNORM:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R32G32B32A32_FLOAT: return true;
        default: return false;
        }
    }
    bool resize()
    {
        const DXGI_FORMAT format = m_receiver.GetSenderFormat();
        const int w = int(m_receiver.GetSenderWidth()), h = int(m_receiver.GetSenderHeight());
        if (m_texture) m_texture->Release(), m_texture = nullptr;
        if (w <= 0 || h <= 0 || !supported(format)) return false;
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = UINT(w);
        d.Height = UINT(h);
        d.MipLevels = 1;
        d.ArraySize = 1;
        d.Format = format;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(m_device->CreateTexture2D(&d, nullptr, &m_texture))) return false;
        m_width = w;
        m_height = h;
        return true;
    }
    ID3D11Device *m_device;
    std::string m_name;
    spoutDX m_receiver;
    ID3D11Texture2D *m_texture = nullptr;  // ours (SpoutDX copies the sender's frames into it)
    int m_width = 0, m_height = 0;
    bool m_open = false, m_gone = false;
    std::chrono::steady_clock::time_point m_retry;
};

}  // namespace

std::vector<Source> senders()
{
    // One list for the program's life (it keeps the shared memory of the names open)
    static spoutSenderNames names;
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<Source> out;
    if (names.GetSenderCount() <= 0) return out;  // also drops the senders that closed without saying so
    std::set<std::string> set;
    if (!names.GetSenderNames(&set)) return out;
    for (const std::string &s : set)
        if (!s.empty()) out.push_back({s, s});
    return out;
}

std::unique_ptr<Sender> createSender(void *device, const std::string &name, std::string *error)
{
    auto s = std::make_unique<DxSender>();
    if (s->open(static_cast<ID3D11Device *>(device), name)) return s;
    if (error) *error = "Spout could not start on this Direct3D 11 device";
    return nullptr;
}

std::unique_ptr<Receiver> createReceiver(void *device, const std::string &sourceId)
{
    if (!device) return nullptr;
    return std::make_unique<DxReceiver>(static_cast<ID3D11Device *>(device), sourceId);
}

}  // namespace pxs::av::spout
