#include "rtx.h"

bool Rtx::capable(const QString &card)
{
    return card.contains("NVIDIA", Qt::CaseInsensitive) && card.contains("RTX", Qt::CaseInsensitive);
}

double Rtx::scaleFor(const Video &v, const QSize &screen)
{
    if (v.size.isEmpty() || screen.isEmpty() || v.hdr)
        return 1;
    const double s = qMin(double(screen.width()) / v.size.width(), double(screen.height()) / v.size.height());
    return s < 1.1 ? 1 : s; // not worth the work, or shrinking
}

QString Rtx::filter(const Wanted &w, const Video &v, const QSize &screen, bool screenInHdr)
{
    const double s = w.upscale ? scaleFor(v, screen) : 1;
    const bool hdr = w.hdr && screenInHdr && !v.hdr && !v.size.isEmpty();
    if (s == 1 && !hdr)
        return {};
    QStringList o;
    if (s != 1)
        o << "scaling-mode=nvidia" << "scale=" + QString::number(s, 'f', 4);
    if (hdr)
        o << "nvidia-true-hdr=yes";
    return "d3d11vpp=" + o.join(':');
}
