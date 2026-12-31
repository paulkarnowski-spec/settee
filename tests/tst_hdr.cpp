#include "hdr.h"
#include <QtTest>

// A TV that takes a while to change mode, as real ones do.
struct Tv
{
    Hdr::Screen screen{true, false, 700};
    bool refuses = false, stuck = false;
    int slow = 1, pending = 0;
    QList<bool> asked;
};
struct FakeBackend : Hdr::Backend
{
    explicit FakeBackend(Tv *t) : tv(t) {}
    Tv *tv;
    Hdr::Screen query(QWindow *) override
    {
        if (tv->pending && --tv->pending == 0)
            tv->screen.enabled = true;
        return tv->screen;
    }
    bool enable(QWindow *, bool on) override
    {
        tv->asked << on;
        if (tv->refuses)
            return false;
        if (!tv->stuck)
            tv->pending = tv->slow + 1;
        return true;
    }
    void restore() override
    {
        tv->asked << false;
        tv->pending = 0;
        tv->screen.enabled = false;
    }
};

class TestHdr : public QObject
{
    Q_OBJECT
private slots:
    void switchesForAFilmAndBack()
    {
        Tv tv;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        QSignalSpy busy(&h, &Hdr::switching), remake(&h, &Hdr::surfaceOutdated);
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, Hdr::Unknown); // the file opens before its format is known
        QVERIFY(tv.asked.isEmpty());
        h.setPlayback(true, Hdr::HdrFilm);
        QCOMPARE(tv.asked, QList<bool>{true});
        QCOMPARE(busy.count(), 1);
        QTRY_COMPARE(remake.count(), 1);
        QVERIFY(h.wantsSurface());
        QCOMPARE(busy.count(), 1); // still held while the picture comes back
        QTRY_COMPARE(busy.count(), 2);
        QCOMPARE(busy.last().first().toBool(), false);

        h.setPlayback(true, Hdr::Ordinary); // an SDR film next in the queue changes nothing
        h.setPlayback(false, Hdr::Unknown);
        h.setPlayback(true, Hdr::HdrFilm); // straight into another: no flicker
        QTest::qWait(2700);
        QCOMPARE(tv.asked.size(), 1);
        h.setPlayback(false, Hdr::Unknown);
        QTRY_COMPARE(tv.asked, (QList<bool>{true, false}));
        QTRY_COMPARE(remake.count(), 2);
        QVERIFY(!h.wantsSurface());
    }
    void leavesTheScreenAlone_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("fullscreen");
        QTest::addColumn<bool>("supported");
        QTest::addColumn<int>("video");
        QTest::newRow("off") << "off" << true << true << int(Hdr::HdrFilm);
        QTest::newRow("follow") << "follow" << true << true << int(Hdr::HdrFilm);
        QTest::newRow("in a window") << "auto" << false << true << int(Hdr::HdrFilm);
        QTest::newRow("SDR screen") << "auto" << true << false << int(Hdr::HdrFilm);
        QTest::newRow("SDR film") << "auto" << true << true << int(Hdr::Ordinary);
        QTest::newRow("HDR films only, RTX HDR") << "film" << true << true << int(Hdr::Enhanced);
    }
    void leavesTheScreenAlone()
    {
        QFETCH(QString, mode);
        QFETCH(bool, fullscreen);
        QFETCH(bool, supported);
        QFETCH(int, video);
        Tv tv;
        tv.screen.supported = supported;
        {
            Hdr h(std::make_unique<FakeBackend>(&tv));
            h.setMode(mode);
            h.setWindow(nullptr);
            h.setFullscreen(fullscreen);
            h.setPlayback(true, Hdr::Video(video));
            h.setPlayback(false, Hdr::Unknown);
        }
        QVERIFY(tv.asked.isEmpty());
    }
    void rtxHdr()
    {
        Tv tv;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, Hdr::Enhanced);
        QCOMPARE(tv.asked, QList<bool>{true}); // automatic
        QTRY_VERIFY(h.wantsSurface());
        h.setMode("film"); // changed during the film
        QCOMPARE(tv.asked, (QList<bool>{true, false}));
        QTRY_VERIFY(!h.wantsSurface());
    }
    void hdrFilmsOnly()
    {
        Tv tv;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        QSignalSpy busy(&h, &Hdr::switching);
        h.setMode("film");
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, Hdr::HdrFilm);
        QCOMPARE(tv.asked, QList<bool>{true});
        QTRY_COMPARE(busy.count(), 2);
        h.setPlayback(true, Hdr::Unknown); // the next file is opening
        QCOMPARE(tv.asked.size(), 1);
        h.setPlayback(true, Hdr::Enhanced); // and turns out to be ordinary
        QCOMPARE(tv.asked, (QList<bool>{true, false}));
        QCOMPARE(busy.count(), 3); // held while the TV changes
        QTRY_COMPARE(busy.count(), 4);
        QCOMPARE(busy.last().first().toBool(), false);
        QVERIFY(!h.wantsSurface());
        h.setPlayback(true, Hdr::HdrFilm); // and on again for the one after
        QCOMPARE(tv.asked, (QList<bool>{true, false, true}));
    }
    void hdrAlreadyOn()
    {
        Tv tv;
        tv.screen.enabled = true;
        {
            Hdr h(std::make_unique<FakeBackend>(&tv));
            h.setWindow(nullptr);
            QVERIFY(h.wantsSurface());
            h.setFullscreen(true);
            h.setPlayback(true, Hdr::HdrFilm);
            h.setMode("off");
            QVERIFY(!h.wantsSurface());
        }
        QVERIFY(tv.asked.isEmpty()); // it wasn't ours to turn off
    }
    void settingsBeforeTheWindow_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("wants");
        QTest::newRow("auto") << "auto" << true;
        QTest::newRow("film") << "film" << true;
        QTest::newRow("follow") << "follow" << true;
        QTest::newRow("off") << "off" << false;
    }
    void settingsBeforeTheWindow() // as at startup, when nobody is listening yet
    {
        QFETCH(QString, mode);
        QFETCH(bool, wants);
        Tv tv;
        tv.screen.enabled = true;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        h.setMode(mode);
        QSignalSpy remake(&h, &Hdr::surfaceOutdated);
        h.setFullscreen(true);
        h.setWindow(nullptr);
        QCOMPARE(remake.count(), wants ? 1 : 0);
        QCOMPARE(h.wantsSurface(), wants);
        QVERIFY(tv.asked.isEmpty());
    }
    void hdrFilmsOnlyWithHdrAlreadyOn()
    {
        Tv tv;
        tv.screen.enabled = true;
        {
            Hdr h(std::make_unique<FakeBackend>(&tv));
            QSignalSpy busy(&h, &Hdr::switching);
            h.setMode("film");
            h.setWindow(nullptr);
            h.setFullscreen(true);
            for (auto v : {Hdr::HdrFilm, Hdr::Ordinary, Hdr::Enhanced})
                h.setPlayback(true, v);
            h.setPlayback(false, Hdr::Unknown);
            QVERIFY(busy.isEmpty());
            QVERIFY(h.wantsSurface());
        }
        QVERIFY(tv.asked.isEmpty()); // only what we turned on gets turned off
    }
    void refusal()
    {
        Tv tv;
        tv.refuses = true;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        QSignalSpy busy(&h, &Hdr::switching);
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, Hdr::HdrFilm);
        QCOMPARE(busy.count(), 2); // held and let go again
        h.refresh();
        QCOMPARE(tv.asked.size(), 1); // no nagging
    }
    void neverComesOn()
    {
        Tv tv;
        tv.stuck = true;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        QSignalSpy busy(&h, &Hdr::switching);
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, Hdr::HdrFilm);
        QTRY_COMPARE_WITH_TIMEOUT(busy.count(), 2, 9000); // the film goes on regardless
        QCOMPARE(tv.asked, (QList<bool>{true, false}));
        h.refresh();
        QCOMPARE(tv.asked.size(), 2);
    }
    void quittingPutsItBack()
    {
        Tv tv;
        {
            Hdr h(std::make_unique<FakeBackend>(&tv));
            h.setWindow(nullptr);
            h.setFullscreen(true);
            h.setPlayback(true, Hdr::HdrFilm);
        }
        QCOMPARE(tv.asked, (QList<bool>{true, false}));
    }
    void peak()
    {
        Tv tv;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        h.setWindow(nullptr);
        QCOMPARE(h.targetPeak(), 700.0);
        h.setPeak(1500);
        QCOMPARE(h.targetPeak(), 1500.0);
        h.setPeak(0);
        tv.screen.peak = 0; // plenty of screens don't say
        h.refresh();
        QCOMPARE(h.targetPeak(), 1000.0);
    }
};
QTEST_GUILESS_MAIN(TestHdr)
#include "tst_hdr.moc"
