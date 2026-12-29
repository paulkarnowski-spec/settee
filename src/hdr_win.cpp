#include "hdr.h"
#include <QWindow>
#include <QtDebug>
#include <vector>
#include <windows.h>
#include <dxgi1_6.h>

namespace {
// Windows 11 24H2 separated HDR from "advanced colour", which now also covers
// wide-gamut SDR. Declared here because older SDKs don't have them.
struct ColorInfo2
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 flags; // bit 4: HDR supported, bit 5: HDR switched on by the user
    DISPLAYCONFIG_COLOR_ENCODING encoding;
    UINT32 bits;
    UINT32 activeMode; // 2 is HDR
};
struct HdrState
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 enable;
};
constexpr auto kGetInfo2 = DISPLAYCONFIG_DEVICE_INFO_TYPE(15), kSetHdr = DISPLAYCONFIG_DEVICE_INFO_TYPE(16);
constexpr auto kGetInfo = DISPLAYCONFIG_DEVICE_INFO_TYPE(9), kSetAdvanced = DISPLAYCONFIG_DEVICE_INFO_TYPE(10);

struct Target
{
    LUID adapter{};
    UINT32 id = 0;
    bool valid = false;
};

template<typename T> T request(DISPLAYCONFIG_DEVICE_INFO_TYPE type, const Target &t)
{
    T r{};
    r.header.type = type;
    r.header.size = sizeof(T);
    r.header.adapterId = t.adapter;
    r.header.id = t.id;
    return r;
}

HMONITOR monitorOf(QWindow *w)
{
    // Not winId(): that would create a window that's between lives.
    return w && w->handle() ? MonitorFromWindow(reinterpret_cast<HWND>(w->winId()), MONITOR_DEFAULTTONEAREST)
                            : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

Target targetOf(HMONITOR monitor)
{
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(monitor, &mi))
        return {};
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG r;
    do { // the layout can change between the two calls
        UINT32 np = 0, nm = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS)
            return {};
        paths.resize(np);
        modes.resize(nm);
        r = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr);
        paths.resize(np);
    } while (r == ERROR_INSUFFICIENT_BUFFER);
    if (r != ERROR_SUCCESS)
        return {};
    for (const auto &p : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        name.header.size = sizeof(name);
        name.header.adapterId = p.sourceInfo.adapterId;
        name.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS && !wcscmp(name.viewGdiDeviceName, mi.szDevice))
            return {p.targetInfo.adapterId, p.targetInfo.id, true};
    }
    return {};
}

class WindowsBackend : public Hdr::Backend
{
public:
    Hdr::Screen query(QWindow *w) override
    {
        Hdr::Screen s;
        const HMONITOR monitor = monitorOf(w);
        if (const Target t = targetOf(monitor); t.valid) {
            auto two = request<ColorInfo2>(kGetInfo2, t);
            auto one = request<DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO>(kGetInfo, t);
            if (DisplayConfigGetDeviceInfo(&two.header) == ERROR_SUCCESS)
                s.supported = two.flags & (1u << 4);
            else if (DisplayConfigGetDeviceInfo(&one.header) == ERROR_SUCCESS)
                s.supported = (one.value & 1u) && !(one.value & 8u); // supported, not force-disabled
        }
        // Whether it's on comes from DXGI, because that's what Qt goes by when
        // it makes the window's surface. A new factory each time: an old one
        // keeps answering with the state from when it was created.
        IDXGIFactory1 *factory = nullptr;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
            return s;
        IDXGIAdapter1 *adapter = nullptr;
        bool found = false;
        for (UINT a = 0; !found && factory->EnumAdapters1(a, &adapter) == S_OK; ++a) {
            IDXGIOutput *output = nullptr;
            for (UINT o = 0; !found && adapter->EnumOutputs(o, &output) == S_OK; ++o) {
                IDXGIOutput6 *six = nullptr;
                DXGI_OUTPUT_DESC1 d{};
                if (SUCCEEDED(output->QueryInterface(IID_PPV_ARGS(&six)))) {
                    if (SUCCEEDED(six->GetDesc1(&d)) && d.Monitor == monitor) {
                        found = true;
                        s.enabled = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                        s.peak = d.MaxLuminance;
                    }
                    six->Release();
                }
                output->Release();
            }
            adapter->Release();
        }
        factory->Release();
        s.supported |= s.enabled;
        return s;
    }

    bool enable(QWindow *w, bool on) override
    {
        const Target t = targetOf(monitorOf(w));
        if (!t.valid || !set(t, on))
            return false;
        m_changed = t;
        return true;
    }

    void restore() override
    {
        if (m_changed.valid)
            set(m_changed, false);
        m_changed = {};
    }

private:
    static bool set(const Target &t, bool on)
    {
        auto two = request<HdrState>(kSetHdr, t);
        two.enable = on;
        if (DisplayConfigSetDeviceInfo(&two.header) == ERROR_SUCCESS)
            return true;
        auto one = request<DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE>(kSetAdvanced, t);
        one.value = on;
        const LONG r = DisplayConfigSetDeviceInfo(&one.header);
        if (r != ERROR_SUCCESS)
            qWarning("HDR: Windows refused to switch the screen (error %ld)", r);
        return r == ERROR_SUCCESS;
    }
    Target m_changed; // the screen we switched, wherever the window is by now
};
}

std::unique_ptr<Hdr::Backend> Hdr::systemBackend() { return std::make_unique<WindowsBackend>(); }
