#pragma once

#include "GameEngine.h"
#include <algorithm>
#include <cmath>

// 仅测试程序包含此文件。只读局面，输出与真人按键相同的 Input。
// 在静止和八个移动方向中选择一条短期风险较低、同时能对准目标的路线。
inline Input autoPlay(const GameEngine &e)
{
    float target = e.phase ? e.boss.x() : 270;
    if (!e.phase && !e.enemies.isEmpty())
        target = e.enemies.first().pos.x();
    Input best;
    float bestCost = 1e9f;
    for (int speed : {2, 5}) {
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                const QVector2D move = QVector2D(dx, dy).normalized() * (speed == 2 ? 2.f : 4.8f);
                const QVector2D end = e.player + 12 * move;
                if (end.x() < 30 || end.x() > 510 || end.y() < 410 || end.y() > 684)
                    continue;
                float cost = std::abs(end.x() - target) + 0.48f * std::abs(end.y() - 590);
                for (const auto &b : e.bullets) {
                    const QVector2D d = b.pos - e.player;
                    if (d.lengthSquared() > 160 * 160 || e.invincible > 20)
                        continue;
                    // 相对速度投影求接下来 16 帧内的最近距离，优先避开短期碰撞。
                    const QVector2D v = b.vel - move;
                    const float t = std::clamp(-QVector2D::dotProduct(d, v)
                        / std::max(0.001f, v.lengthSquared()), 0.f, 16.f);
                    const float gap = (d + t * v).length() - b.radius - GameEngine::HitRadius;
                    cost += std::max(0.f, 14 - gap) * 10.f;
                    if (gap < 3)
                        cost += (3 - gap) * (18 - t) * 90;
                }
                if (cost < bestCost) {
                    best = {dx < 0, dx > 0, dy < 0, dy > 0, true, speed == 2, false};
                    bestCost = cost;
                }
            }
        }
    }
    best.bomb = bestCost > 2800 && e.bombs > 0 && !e.invincible;
    return best;
}
