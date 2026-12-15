#pragma once

#include <QHash>
#include <QObject>

class QMediaPlayer;
class QAudioOutput;
class QSoundEffect;

// 一路循环音乐和一组预加载短音效，均由 Qt 的父子对象机制回收。
class AudioManager : public QObject {
public:
    AudioManager();
    void music(const QString &name);
    void play(const QString &name);
    void setVolumes(int bgm, int sfx);

private:
    QMediaPlayer *player;
    QAudioOutput *output;
    QHash<QString, QSoundEffect *> effects;
};
