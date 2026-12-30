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
        h.setPlayback(true, false); // the file opens before its format is known
        QVERIFY(tv.asked.isEmpty());
        h.setPlayback(true, true);
        QCOMPARE(tv.asked, QList<bool>{true});
        QCOMPARE(busy.count(), 1);
        QTRY_COMPARE(remake.count(), 1);
        QVERIFY(h.wantsSurface());
        QCOMPARE(busy.count(), 1); // still held while the picture comes back
        QTRY_COMPARE(busy.count(), 2);
        QCOMPARE(busy.last().first().toBool(), false);

        h.setPlayback(true, false); // an SDR film next in the queue changes nothing
        h.setPlayback(false, false);
        h.setPlayback(true, true); // straight into another: no flicker
        QTest::qWait(2700);
        QCOMPARE(tv.asked.size(), 1);
        h.setPlayback(false, false);
        QTRY_COMPARE(tv.asked, (QList<bool>{true, false}));
        QTRY_COMPARE(remake.count(), 2);
        QVERIFY(!h.wantsSurface());
    }
    void leavesTheScreenAlone_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("fullscreen");
        QTest::addColumn<bool>("supported");
        QTest::addColumn<bool>("hdrVideo");
        QTest::newRow("off") << "off" << true << true << true;
        QTest::newRow("follow") << "follow" << true << true << true;
        QTest::newRow("in a window") << "auto" << false << true << true;
        QTest::newRow("SDR screen") << "auto" << true << false << true;
        QTest::newRow("SDR film") << "auto" << true << true << false;
    }
    void leavesTheScreenAlone()
    {
        QFETCH(QString, mode);
        QFETCH(bool, fullscreen);
        QFETCH(bool, supported);
        QFETCH(bool, hdrVideo);
        Tv tv;
        tv.screen.supported = supported;
        {
            Hdr h(std::make_unique<FakeBackend>(&tv));
            h.setMode(mode);
            h.setWindow(nullptr);
            h.setFullscreen(fullscreen);
            h.setPlayback(true, hdrVideo);
            h.setPlayback(false, false);
        }
        QVERIFY(tv.asked.isEmpty());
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
            h.setPlayback(true, true);
            h.setMode("off");
            QVERIFY(!h.wantsSurface());
        }
        QVERIFY(tv.asked.isEmpty()); // it wasn't ours to turn off
    }
    void refusal()
    {
        Tv tv;
        tv.refuses = true;
        Hdr h(std::make_unique<FakeBackend>(&tv));
        QSignalSpy busy(&h, &Hdr::switching);
        h.setWindow(nullptr);
        h.setFullscreen(true);
        h.setPlayback(true, true);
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
        h.setPlayback(true, true);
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
            h.setPlayback(true, true);
        }
        QCOMPARE(tv.asked, (QList<bool>{true, false}));
    }
    void details()
    {
        Tv tv;
        Hdr h(std::make_unique<FakeBackend>(&tv)); // a 700-nit screen
        h.setWindow(nullptr);
        HdrInfo film;
        film.valid = true;
        film.maxLuma = 4000;
        film.maxCll = 1200;
        film.maxFall = 180;
        h.setFilmInfo(film);
        h.setOutput(true);
        QVERIFY(!h.info().valid); // off unless asked for
        h.setTellScreen(true);
        QVERIFY(h.info().valid);
        QCOMPARE(h.info().maxLuma, 700.0); // the picture has been eased down to this
        QCOMPARE(h.info().maxCll, 700.0);
        QCOMPARE(h.info().maxFall, 180.0);
        h.setPeak(10000); // left to the TV: the film's own figures
        QVERIFY(h.info() == film);
        film.maxLuma = film.maxCll = film.maxFall = 0; // plenty of files don't say
        h.setPeak(0);
        h.setFilmInfo(film);
        QCOMPARE(h.info().maxLuma, 700.0);
        QCOMPARE(h.info().maxCll, 0.0);
        h.setOutput(false);
        QVERIFY(!h.info().valid);
        h.setOutput(true);
        h.setFilmInfo({}); // back on the home screen
        QVERIFY(!h.info().valid);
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
