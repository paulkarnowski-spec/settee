#include "rtx.h"
#include <QtTest>

class TestRtx : public QObject
{
    Q_OBJECT
    const QSize tv{3840, 2160};
private slots:
    void cards()
    {
        QVERIFY(Rtx::capable("NVIDIA GeForce RTX 3060"));
        QVERIFY(!Rtx::capable("NVIDIA GeForce GTX 1080"));
        QVERIFY(!Rtx::capable("AMD Radeon RX 7800 XT"));
        QVERIFY(!Rtx::capable("Microsoft Basic Render Driver"));
    }
    void upscaling()
    {
        const Rtx::Wanted w{true, false};
        QCOMPARE(Rtx::filter(w, {{1920, 1080}}, tv, false), "d3d11vpp=scaling-mode=nvidia:scale=2.0000");
        QCOMPARE(Rtx::filter(w, {{1920, 800}}, tv, false), "d3d11vpp=scaling-mode=nvidia:scale=2.0000"); // fits the width
        QCOMPARE(Rtx::filter(w, {{960, 720}}, tv, false), "d3d11vpp=scaling-mode=nvidia:scale=3.0000");  // and the height
        QCOMPARE(Rtx::filter(w, {{3840, 2160}}, tv, false), "");
        QCOMPARE(Rtx::filter(w, {{3840, 2160}}, {1920, 1080}, false), "");
        QCOMPARE(Rtx::filter(w, {{1920, 1080}, true}, tv, true), "");
        QCOMPARE(Rtx::filter(w, {}, tv, false), "");
    }
    void hdr()
    {
        const Rtx::Wanted w{false, true};
        QCOMPARE(Rtx::filter(w, {{3840, 2160}}, tv, true), "d3d11vpp=nvidia-true-hdr=yes");
        QCOMPARE(Rtx::filter(w, {{3840, 2160}}, tv, false), ""); // the screen isn't in HDR
        QCOMPARE(Rtx::filter(w, {{3840, 2160}, true}, tv, true), "");
    }
    void both()
    {
        QCOMPARE(Rtx::filter({true, true}, {{1280, 720}}, tv, true), "d3d11vpp=scaling-mode=nvidia:scale=3.0000:nvidia-true-hdr=yes");
        QCOMPARE(Rtx::filter({}, {{1280, 720}}, tv, true), "");
    }
};
QTEST_GUILESS_MAIN(TestRtx)
#include "tst_rtx.moc"
