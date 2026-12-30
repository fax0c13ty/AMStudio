#include "application/Export.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <algorithm>

using namespace am;

class ExportTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;

private slots:
    void patternWave()
    {
        auto p = makeProject(Preset::Empty);
        p.patterns.emplace_back().notes[0].push_back({});
        p.clips.push_back({0, 0, Bar, 0, "unused-missing.wav"});
        QFile file(dir.filePath("Паттерн 2.wav"));
        ExportJob job(p, {file.fileName(), 1});
        QSignalSpy progress(&job, &ExportJob::progress);
        job.start();
        QTRY_VERIFY(job.isFinished());
        QVERIFY2(job.errorString().isEmpty(), qPrintable(job.errorString()));
        QVERIFY(!job.cancelled());
        QVERIFY(progress.size() > 2);
        QCOMPARE(progress.first().first().toInt(), 0);
        QCOMPARE(progress.last().first().toInt(), 100);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto wav = file.readAll();
        constexpr int bytes = 2 * 48000 * 4; // One bar at 120 BPM, stereo 16-bit.
        QCOMPARE(wav.size(), 44 + bytes);
        QCOMPARE(wav.left(4), "RIFF");
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 4), bytes + 36);
        QCOMPARE(wav.mid(8, 8), "WAVEfmt ");
        QCOMPARE(qFromLittleEndian<quint16>(wav.constData() + 20), 1);
        QCOMPARE(qFromLittleEndian<quint16>(wav.constData() + 22), 2);
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 24), 48000);
        QCOMPARE(qFromLittleEndian<quint16>(wav.constData() + 34), 16);
        QCOMPARE(wav.mid(36, 4), "data");
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 40), bytes);
        QVERIFY(wav.mid(44) != QByteArray(bytes, '\0'));
    }

    void songAndSampler()
    {
        struct Constant final : MasterEffect {
            int largest = 0;
            void process(float *stereo, int frames) noexcept override
            {
                largest = std::max(largest, frames);
                std::fill_n(stereo, frames * 2, .25f);
            }
        };
        auto effect = std::make_shared<Constant>();
        auto p = makeProject(Preset::Empty);
        const auto sample = dir.filePath("source.wav");
        ExportJob source(p, {.path = sample, .effect = effect});
        source.start();
        QTRY_VERIFY(source.isFinished());
        QVERIFY2(source.errorString().isEmpty(), qPrintable(source.errorString()));
        QVERIFY(effect->largest > 0 && effect->largest <= 512);

        p.loopEnd = Bar;
        p.channels[0].samplePath = sample.toStdString();
        p.patterns[0].notes[0].push_back({60, 0, Bar, 127});
        p.clips.push_back({0, Bar, Bar, 0, {}});
        p.clips.push_back({1, 2 * Bar, PPQ, 0, sample.toStdString()});
        QFile file(dir.filePath("song.wav"));
        ExportJob song(p, {.path = file.fileName(), .song = true});
        song.start();
        QTRY_VERIFY_WITH_TIMEOUT(song.isFinished(), 10000);
        QVERIFY2(song.errorString().isEmpty(), qPrintable(song.errorString()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto pcm = file.readAll().mid(44);
        constexpr int bar = 2 * 48000 * 4;
        QCOMPARE(pcm.size(), 2 * bar + bar / 4);
        QCOMPARE(pcm.left(bar), QByteArray(bar, '\0'));
        QVERIFY(qFromLittleEndian<qint16>(pcm.constData() + bar + 4000) > 1000);
        QVERIFY(qFromLittleEndian<qint16>(pcm.constData() + 2 * bar + 4000) > 8000);
    }

    void failedOrCancelledExportKeepsOriginal()
    {
        QFile file(dir.filePath("existing.wav"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("original");
        file.close();
        auto p = makeProject(Preset::Beat);
        ExportOptions options{file.fileName()};
        ExportJob refused(p, options);
        refused.start();
        QTRY_VERIFY(refused.isFinished());
        QVERIFY(!refused.errorString().isEmpty());

        options.overwrite = true;
        ExportJob cancelled(p, options);
        connect(&cancelled, &ExportJob::progress, this, [&](int progress) {
            if (progress >= 25)
                cancelled.requestInterruption();
        }, Qt::DirectConnection);
        cancelled.start();
        QTRY_VERIFY(cancelled.isFinished());
        QVERIFY(cancelled.cancelled());

        p.channels[0].samplePath = dir.filePath("missing.wav").toStdString();
        ExportJob missing(p, options);
        missing.start();
        QTRY_VERIFY(missing.isFinished());
        QVERIFY(missing.errorString().contains("missing.wav"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "original");
    }

    void fileCreatedDuringRenderNeedsApproval()
    {
        const auto path = dir.filePath("late.wav");
        const auto project = makeProject(Preset::Beat);
        ExportJob first(project, {path});
        connect(&first, &ExportJob::progress, this, [&](int percent) {
            if (percent == 99) {
                QFile other(path);
                if (other.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                    other.write("another export");
            }
        }, Qt::DirectConnection);
        first.start();
        QTRY_VERIFY(first.isFinished());
        QVERIFY(!first.errorString().isEmpty());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "another export");
        file.close();
        ExportJob approved(project, {.path = path, .overwrite = true});
        approved.start();
        QTRY_VERIFY(approved.isFinished());
        QVERIFY2(approved.errorString().isEmpty(), qPrintable(approved.errorString()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.read(4), "RIFF");
    }

    void compressed_data()
    {
        QTest::addColumn<QString>("format");
        QTest::newRow("FLAC") << QString("flac");
        QTest::newRow("MP3") << QString("mp3");
    }

    void compressed()
    {
        if (ExportJob::ffmpegPath().isEmpty())
            QSKIP("FFmpeg not installed");
        QFETCH(QString, format);
        QFile file(dir.filePath("mix." + format));
        ExportJob job(makeProject(Preset::Beat), {file.fileName()});
        job.start();
        QTRY_VERIFY_WITH_TIMEOUT(job.isFinished(), 10000);
        QVERIFY2(job.errorString().isEmpty(), qPrintable(job.errorString()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.size() > 10000);
        if (format == "flac")
            QCOMPARE(file.read(4), "fLaC");
        else
            QCOMPARE(file.read(3), "ID3");
    }
};

QTEST_MAIN(ExportTests)
#include "ExportTests.moc"
