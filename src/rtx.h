#pragma once
#include <QSize>
#include <QString>
#include <QStringList>

// NVIDIA's RTX Video: AI upscaling, and turning ordinary video into HDR. The driver
// does both inside mpv's d3d11vpp filter; this decides when to ask for them.
namespace Rtx {
bool capable(const QString &graphicsCard);

struct Video
{
    QSize size;       // as shown, after the pixel shape is applied
    bool hdr = false; // already HDR: nothing to add
};
struct Wanted
{
    bool upscale = false, hdr = false;
};
// What will really be done, given the video and where it's going.
double scaleFor(const Video &v, const QSize &screen); // 1 when there's nothing to gain
QString filter(const Wanted &w, const Video &v, const QSize &screen, bool screenInHdr); // empty for none
}
