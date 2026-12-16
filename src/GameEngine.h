#pragma once

#include "GameEntities.h"
#include <QStringList>
#include <QVector>

// 单局规则。窗口每 1/60 秒提交一次输入，绘制时只读这些数据。
class GameEngine {
public:
    static constexpr int Width = 540, Height = 720, Fps = 60;
    static constexpr int StageFrames = 110 * Fps, BossLife = 2160;
    static constexpr int Intro = 90, Delay = 45;  // 阶段切入与预警弹的安全帧数
    static constexpr float HitRadius = 6; // 自机受击半径，与低速时的红点一致
    static constexpr int ShotInterval = 5; // 每 5 个逻辑步自动齐射一次
    static constexpr int AllyShotInterval = 8; // 友机射速略慢于玩家，保持辅助定位

    // 友机的耐久和退场时长由设置页传入，reset 时保留。
    struct AllySettings {
        int durability = 3;
        int respawnFrames = 5 * Fps;
    };

    struct AllyState {
        QVector2D pos{214, 636};
        int durability = 3;
        int cooldown = 0, invincible = 0, respawn = 0;
        float tilt = 0;
        bool active = false;
    };

    int frame = 0, score = 0, lives = 3, bombs = 3, kills = 0, graze = 0;
    bool finished = false, cleared = false, slow = false;
    GameMode mode = GameMode::Single;
    AllySettings allySettings;
    AllyState ally;
    QString allyLine;
    int allyLineFrames = 0;
    QVector2D player{270, 620}, boss{270, 128};
    float tilt = 0;
    int invincible = 0, flash = 0;  // 剩余帧数，闪光最长 24 帧
    int phase = 0, phaseFrame = 0, bossHp = BossLife;
    QVector<Enemy> enemies;
    QVector<Bullet> bullets, shots;
    QVector<Particle> particles;
    QStringList sounds;

    void reset();
    void step(const Input &input);
    void step(const Input &input, const Input &allyInput);
    // 联机时用于周期性比较两端的整局状态；只包含会影响规则的数据。
    quint64 stateChecksum() const;

private:
    int cooldown = 0;
    void movePlayer(const Input &input);
    void moveAlly(const Input &input);
    void updateEnemies();
    void enterPhase(int next);
    void updateBoss();
    void updateShots();
    void updateBullets();
    void burst(QVector2D pos, int color, int count);
};
