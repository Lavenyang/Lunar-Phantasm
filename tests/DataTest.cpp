#include "AudioManager.h"
#include "DatabaseManager.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <QSqlQueryModel>
#include <QTemporaryDir>
#include <QTest>
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QAudioBuffer>
#include <QAudioBufferOutput>
#endif

// 只在临时目录与内存中写入测试数据，绝不打开正式战绩文件。
class DataTest : public QObject {
    Q_OBJECT
private slots:
    void records()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("db/对局.sqlite");
        {
            DatabaseManager db;
            QVERIFY2(db.open(path), qPrintable(db.error()));
            QCOMPARE(db.stats().total, 0);
            QCOMPARE(db.stats().highScore, 0);
            QVERIFY(db.insert({200, 7500, false, 3, 5, 0, 2}));
            QVERIFY(db.insert({800, 195200, true, 21, 7, 1, 3}));
            QVERIFY(db.insert({300, 45000, false, 6, 8, 0, 0}));
        }

        // 销毁旧连接后重新打开，从磁盘恢复；同时存在的内存库仍为空。
        DatabaseManager db, isolated;
        QVERIFY(db.open(path));
        QVERIFY(isolated.open(":memory:"));
        QCOMPARE(isolated.stats().total, 0);
        const auto stats = db.stats();
        QCOMPARE(stats.total, 3);
        QCOMPARE(stats.clears, 1);
        QCOMPARE(stats.highScore, 800);
        QSqlQueryModel model;
        QVERIFY2(db.load(&model, -1, true, true), qPrintable(db.error()));
        QVERIFY(db.error().isEmpty());
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.columnCount(), 6);
        const auto cell = [&model](int row, int column) { return model.index(row, column).data().toInt(); };
        QCOMPARE(cell(0, 1), 800);
        QCOMPARE(cell(0, 2), 195200);
        QCOMPARE(cell(0, 3), 1);
        QCOMPARE(cell(0, 4), 21);
        QCOMPARE(cell(0, 5), 7);
        QVERIFY(db.load(&model, 0, true, false));
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(cell(0, 1), 200);
        QCOMPARE(cell(1, 1), 300);
        QVERIFY(db.load(&model, 1, false, true));
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(cell(0, 1), 800);
        QVERIFY(db.load(&model, -1, false, true));
        QCOMPARE(cell(0, 1), 300);
        QVERIFY(db.load(&model, -1, false, false));
        QCOMPARE(cell(0, 1), 200);
        QCOMPARE(db.stats().total, 3);
    }

    void failures()
    {
        DatabaseManager db;
        QSqlQueryModel model;
        QVERIFY(!db.insert({}));
        QVERIFY(!db.error().isEmpty());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        // 以目录充当 SQLite 文件，验证文件打开失败和随后的连接恢复。
        QVERIFY(!db.open(directory.path()));
        QVERIFY(!db.error().isEmpty());
        QVERIFY(db.open(":memory:"));
        QVERIFY(!db.load(&model, 2, false, false));
        QVERIFY(!db.load(nullptr, 1, true, true));
        QVERIFY(!db.error().isEmpty());
        QVERIFY(db.load(&model, -1, false, false));
        QVERIFY(db.error().isEmpty());
    }

    void music()
    {
        AudioManager audio;
        auto *player = audio.findChild<QMediaPlayer *>();
        QVERIFY(player && player->audioOutput());
        QCOMPARE(player->loops(), int(QMediaPlayer::Infinite));
        audio.setVolumes(24, 50);
        QCOMPARE(player->audioOutput()->volume(), .24f);
        audio.setVolumes(0, 0); // 自动化测试静音，仍要求真实解码和播放进度。
        QCOMPARE(player->audioOutput()->volume(), 0.f);
        qInfo() << "Default audio device present:" << !QMediaDevices::defaultAudioOutput().isNull();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QAudioBufferOutput tap;
        player->setAudioBufferOutput(&tap);
        int frames = 0;
        connect(&tap, &QAudioBufferOutput::audioBufferReceived, &tap,
                [&frames](const QAudioBuffer &buffer) { frames += buffer.frameCount(); });
#endif
        for (const QString &name : QStringList{"menu", "stage", "boss"}) {
            audio.music(name);
            QCOMPARE(player->source().fileName(), name + ".mp3");
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
            frames = 0;
#endif
            QTRY_VERIFY_WITH_TIMEOUT(player->isPlaying() && player->position() >= 150, 5000);
            QCOMPARE(player->error(), QMediaPlayer::NoError);
            QVERIFY(player->duration() > 40000);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
            // FFmpeg 后端支持从播放器读取 PCM，其他后端只验证播放状态及进度。
            if (qEnvironmentVariable("QT_MEDIA_BACKEND") == "ffmpeg")
                QVERIFY(frames > 0);
            qInfo() << name << "decoded frames" << frames << "duration ms" << player->duration();
#endif
            const auto before = player->position();
            audio.music(name);
            QVERIFY(player->position() >= before);
            // 用可寻址的本地 MP3 加速验证曲尾回绕，无需等待整首音乐。
            QVERIFY(player->isSeekable());
            player->setPosition(player->duration() - 420);
            QTRY_VERIFY_WITH_TIMEOUT(player->position() > 30000, 1500);
            QTRY_VERIFY_WITH_TIMEOUT(player->position() < 1800 && player->isPlaying(), 3000);
            QCOMPARE(player->error(), QMediaPlayer::NoError);
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        player->setAudioBufferOutput(nullptr);
#endif
    }

    void effects()
    {
        AudioManager audio;
        const auto effects = audio.findChildren<QSoundEffect *>();
        QCOMPARE(effects.size(), 10);
        audio.setVolumes(100, -5);
        for (auto *effect : effects)
            QCOMPARE(effect->volume(), 0.f);
        audio.setVolumes(0, 1);
        for (auto *effect : effects) {
            QCOMPARE(effect->volume(), .01f);
            const QString name = effect->source().fileName().chopped(4);
            QTRY_COMPARE_WITH_TIMEOUT(effect->status(), QSoundEffect::Ready, 5000);
            QVERIFY(!effect->isPlaying());
            if (!QMediaDevices::defaultAudioOutput().isNull()) {
                audio.play(name);
                QVERIFY2(effect->isPlaying(), qPrintable(name));
                effect->stop();
            }
        }
        if (QMediaDevices::defaultAudioOutput().isNull())
            QSKIP("音效已加载。本机没有音频设备，跳过实际播放断言。");
    }
    // 快速切换会取消尚未加载完的旧曲目。最后选定的曲目必须真正开始解码。
    void switchMusic()
    {
        AudioManager audio;
        auto *player = audio.findChild<QMediaPlayer *>();
        QVERIFY(player);
        audio.setVolumes(0, 0);
        for (int n = 0; n < 3; ++n) {
            audio.music("stage");
            audio.music("boss");
            audio.music("menu");
        }
        QTRY_VERIFY_WITH_TIMEOUT(player->isPlaying() && player->position() > 200, 6000);
        QCOMPARE(player->source().fileName(), QString("menu.mp3"));
        QCOMPARE(player->error(), QMediaPlayer::NoError);
    }
};

QTEST_GUILESS_MAIN(DataTest)
#include "DataTest.moc"
