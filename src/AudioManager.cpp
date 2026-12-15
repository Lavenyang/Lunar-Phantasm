#include "AudioManager.h"

#include <QAudioOutput>
#include <QDebug>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <QUrl>
#include <utility>

// 播放器负责解码音乐，输出设备负责音量。短音效在进入菜单前开始异步加载。
AudioManager::AudioManager()
    : player(new QMediaPlayer(this)), output(new QAudioOutput(this))
{
    player->setAudioOutput(output);
    player->setLoops(QMediaPlayer::Infinite);
    connect(player, &QMediaPlayer::errorOccurred, this, [](auto, const QString &reason) {
        qWarning() << "BGM playback failed:" << reason;
    });
    for (const QString &name : QStringList{"select", "confirm", "shot", "hit", "kill",
                                          "hurt", "graze", "spell", "phase", "clear"}) {
        auto *effect = new QSoundEffect(this);
        connect(effect, &QSoundEffect::statusChanged, this, [effect] {
            if (effect->status() == QSoundEffect::Error)
                qWarning() << "Sound effect unavailable:" << effect->source();
        });
        effect->setSource(QUrl("qrc:/assets/audio/sfx/" + name + ".wav"));
        effects.insert(name, effect);
    }
}

// 同曲目继续播放，使菜单切换和 BOSS 换阶段时音乐不会从头开始。
void AudioManager::music(const QString &name)
{
    const QUrl source("qrc:/assets/audio/bgm/" + name + ".mp3");
    if (player->source() != source)
        player->setSource(source);
    if (!player->isPlaying())
        player->play();
}

// 同类高频事件合并播放，避免连续命中时反复截断起音。
void AudioManager::play(const QString &name)
{
    auto *effect = effects.value(name);
    if (!effect) {
        qWarning() << "Unknown sound effect:" << name;
        return;
    }
    if (!effect->isPlaying() && effect->volume() > 0)
        effect->play();
}

// 两个滑块分别控制音乐和整组音效，Qt 接口接收 0 到 1 的线性值。
void AudioManager::setVolumes(int bgm, int sfx)
{
    output->setVolume(qBound(0, bgm, 100) / 100.0f);
    for (auto *effect : std::as_const(effects))
        effect->setVolume(qBound(0, sfx, 100) / 100.0f);
}
