#include "steam.h"
#include "vdf.h"
#include <QtTest>

class TestVdf : public QObject
{
    Q_OBJECT
    // What Steam writes, including a key this code knows nothing about.
    const QByteArray sample = QByteArrayLiteral(
        "\0shortcuts\0"
        "\0" "0\0"
        "\2appid\0\x78\x56\x34\x92"
        "\1AppName\0Emulator\0"
        "\1Exe\0\"C:\\Games\\emu.exe\"\0"
        "\7Mystery\0\1\2\3\4\5\6\7\x08"
        "\0tags\0\1" "0\0Favourite\0\x08"
        "\x08"
        "\x08\x08");
private slots:
    void roundTrip()
    {
        const auto v = Vdf::parse(sample);
        QVERIFY(v);
        QCOMPARE(Vdf::write(*v), sample);
    }
    void rejectsDamage()
    {
        for (int n = 1; n < sample.size(); ++n)
            QVERIFY2(!Vdf::parse(sample.left(n)), qPrintable(QString::number(n)));
        QVERIFY(!Vdf::parse(sample + "x"));
        QVERIFY(!Vdf::parse("not a vdf"));
    }
    void addsWithoutTouchingOthers()
    {
        quint32 id = 0;
        bool there = true;
        const QByteArray out = Steam::withShortcut(sample, "/opt/settee", "--fullscreen", &id, &there);
        QVERIFY(!there);
        QVERIFY(id & 0x80000000u);
        // everything before the closing markers is still there, byte for byte
        QVERIFY(out.startsWith(sample.left(sample.size() - 2)));
        auto v = Vdf::parse(out);
        QVERIFY(v);
        auto &list = (*v)[0].children;
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[1].key, QByteArray("1"));
        QCOMPARE(list[1].find("appid")->toUInt(), id);
        QCOMPARE(list[1].find("LaunchOptions")->value, QByteArray("--fullscreen"));

        quint32 again = 0;
        QCOMPARE(Steam::withShortcut(out, "/opt/settee", "--fullscreen", &again, &there), out);
        QVERIFY(there);
        QCOMPARE(again, id);
    }
    void startsFromNothing()
    {
        quint32 id = 0;
        bool there = false;
        const auto v = Vdf::parse(Steam::withShortcut({}, "/opt/settee", {}, &id, &there));
        QVERIFY(v);
        QCOMPARE((*v)[0].key, QByteArray("shortcuts"));
        QCOMPARE((*v)[0].children.size(), 1);
    }
    void refusesDamagedFile()
    {
        quint32 id = 0;
        bool there = false;
        QVERIFY(Steam::withShortcut("garbage", "/opt/settee", {}, &id, &there).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestVdf)
#include "tst_vdf.moc"
