#include "hdrinfo.h"
#include <QQuickWindow>
#include <rhi/qrhi.h>
#include <private/qrhid3d11_p.h> // the only way to Qt's swapchain
#include <dxgi1_5.h>

QString sendHdrInfo(QQuickWindow *window, const HdrInfo &info)
{
    if (!window->rhi() || window->rhi()->backend() != QRhi::D3D11 || !window->swapChain())
        return "no Direct3D 11 swapchain";
    IDXGISwapChain *chain = static_cast<QD3D11SwapChain *>(window->swapChain())->swapChain;
    IDXGISwapChain4 *chain4 = nullptr;
    if (!chain || FAILED(chain->QueryInterface(__uuidof(IDXGISwapChain4), reinterpret_cast<void **>(&chain4))))
        return "Windows is too old";
    HRESULT hr;
    if (info.valid) {
        DXGI_HDR_METADATA_HDR10 m{};
        auto xy = [](UINT16 (&to)[2], const double (&from)[2]) {
            for (int i = 0; i < 2; ++i)
                to[i] = UINT16(qRound(from[i] * 50000));
        };
        xy(m.RedPrimary, info.red);
        xy(m.GreenPrimary, info.green);
        xy(m.BluePrimary, info.blue);
        xy(m.WhitePoint, info.white);
        m.MaxMasteringLuminance = UINT(qRound(info.maxLuma));
        m.MinMasteringLuminance = UINT(qRound(info.minLuma * 10000));
        m.MaxContentLightLevel = UINT16(qBound(0, qRound(info.maxCll), 65535));
        m.MaxFrameAverageLightLevel = UINT16(qBound(0, qRound(info.maxFall), 65535));
        hr = chain4->SetHDRMetaData(DXGI_HDR_METADATA_TYPE_HDR10, sizeof m, &m);
    } else {
        hr = chain4->SetHDRMetaData(DXGI_HDR_METADATA_TYPE_NONE, 0, nullptr);
    }
    chain4->Release();
    return SUCCEEDED(hr) ? QString() : "error 0x" + QString::number(quint32(hr), 16);
}
