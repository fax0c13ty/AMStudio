#include "application/PluginHost.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <array>
#include <cmath>

#ifdef Q_OS_MACOS
#include <AudioToolbox/AudioToolbox.h>
#endif

using namespace am;

class PluginTests : public QObject {
    Q_OBJECT

private slots:
    void invalidPlugin()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QVERIFY(QDir(temp.path()).mkdir("empty.vst3"));
        for (const auto &path : {QString("relative.vst3"), temp.path(),
                                 temp.filePath("missing.vst3"), temp.filePath("empty.vst3"),
                                 QString("au:invalid")}) {
            QString error;
            QVERIFY(!PluginHost::create(path, 48000, error));
            QVERIFY(!error.isEmpty());
        }
    }

#ifdef Q_OS_MACOS
    void vstStereo()
    {
        QString error;
        auto first = PluginHost::create(TEST_GAIN_PATH, 48000, error);
        QVERIFY2(first, qPrintable(error));
        auto second = PluginHost::create(TEST_GAIN_PATH, 48000, error);
        QVERIFY2(second, qPrintable(error));
        first.reset();
        float stereo[] = {1.f, -.5f, -.25f, .75f};
        second->process(stereo, 2);
        QCOMPARE(stereo[0], .25f);
        QCOMPARE(stereo[1], -.25f);
        QCOMPARE(stereo[2], -.0625f);
        QCOMPARE(stereo[3], .375f);
    }

    void appleDelay()
    {
        // Identify Apple's system effect by its FourCCs, never by a vendor-supplied name.
        const QString id = QString("au:%1:%2:%3")
            .arg(quint32(kAudioUnitType_Effect), 8, 16, QChar('0'))
            .arg(quint32(kAudioUnitSubType_Delay), 8, 16, QChar('0'))
            .arg(quint32(kAudioUnitManufacturer_Apple), 8, 16, QChar('0'));
        const auto units = PluginHost::audioUnits();
        QVERIFY(std::any_of(units.begin(), units.end(), [&](const PluginInfo &info) {
            return info.id == id && !info.name.isEmpty();
        }));

        QString error;
        auto delay = PluginHost::create(id, 48000, error);
        QVERIFY2(delay, qPrintable(error));
        QVERIFY(error.isEmpty());

        // A left-only impulse should produce a delayed echo, even across uneven blocks.
        std::array<float, 1024> audio{};
        audio[0] = 0.5f;
        delay->process(audio.data(), 137);
        QVERIFY(audio[0] > 0 && audio[0] <= 0.5f);
        float peak = 0;
        for (int block = 0; block < 200; ++block) {
            audio.fill(0);
            delay->process(audio.data(), 512);
            for (int i = 0; i < 1024; i += 2) {
                QVERIFY(std::isfinite(audio[i]));
                QVERIFY(std::abs(audio[i + 1]) < 1e-6f);
                peak = std::max(peak, std::abs(audio[i]));
            }
        }
        QVERIFY(peak > 1e-4f);
    }
#endif
};

QTEST_MAIN(PluginTests)
#include "PluginTests.moc"
