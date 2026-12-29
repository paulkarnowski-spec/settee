#include "history.h"
#include <QtTest>

class TestHistory : public QObject
{
    Q_OBJECT
    static MediaEntry film(const QString &id)
    {
        MediaEntry e;
        e.kind = MediaEntry::Video;
        e.id = e.url = id;
        e.title = id;
        return e;
    }
private slots:
    void resume()
    {
        QTemporaryDir d;
        {
            History h(d.filePath("sub/h.json"));
            h.record(film("half"), 3000, 6000);
            h.record(film("begun"), 5, 6000);
            h.record(film("credits"), 5800, 6000);
        } // saved on the way out
        History h(d.filePath("sub/h.json"));
        QCOMPARE(h.resumePosition("half"), 3000.0);
        QCOMPARE(h.progress("half"), 0.5);
        QCOMPARE(h.resumePosition("begun"), 0.0);
        QCOMPARE(h.resumePosition("credits"), 0.0);
        QCOMPARE(h.progress("credits"), 1.0);
        QCOMPARE(h.recent().size(), 1);
        h.forget("half");
        QVERIFY(h.recent().isEmpty());
    }
    void titles()
    {
        QCOMPARE(Media::displayTitle("Some.Show.S01E02.mkv"), QString("Some Show S01E02"));
        QCOMPARE(Media::displayTitle("Vol. 2 (2017).mkv"), QString("Vol. 2 (2017)"));
        QCOMPARE(Media::displayTitle("Film.5.1.mkv"), QString("Film 5.1"));
        const QString p = QString::fromUtf8("C:/Vidéos/日本 #1?.mkv");
        QCOMPARE(Media::pathFromThumbId(Media::thumbUrlFor(p).section('/', -1)), p);
    }
};
QTEST_GUILESS_MAIN(TestHistory)
#include "tst_history.moc"
