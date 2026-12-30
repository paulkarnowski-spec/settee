#pragma once
#include <QString>
#include <QtGlobal>

class QQuickWindow;

// HDR10's static metadata: what a film was made on and how bright it gets, for the TV
// to plan its own tone mapping. Nits, and CIE x,y pairs. Not `valid` means send none.
struct HdrInfo
{
    bool valid = false;
    double maxLuma = 0, minLuma = 0; // the screen it was mastered on
    double maxCll = 0, maxFall = 0;  // brightest point, brightest average frame; 0 = not known
    double red[2] = {0.708, 0.292}, green[2] = {0.170, 0.797}, blue[2] = {0.131, 0.046}, white[2] = {0.3127, 0.3290}; // BT.2020
    bool operator==(const HdrInfo &) const = default;

    // What's left once mpv has eased everything down to `peak`.
    HdrInfo limitedTo(double peak) const
    {
        HdrInfo i = *this;
        i.maxLuma = maxLuma > 0 ? qMin(maxLuma, peak) : peak;
        i.maxCll = qMin(maxCll, peak);
        i.maxFall = qMin(maxFall, peak);
        return i;
    }
};

// Windows only. Attaches it to the window's swapchain; call on the render thread. Empty on
// success, otherwise what went wrong. Windows doesn't promise to pass it on to the screen.
QString sendHdrInfo(QQuickWindow *window, const HdrInfo &info);
