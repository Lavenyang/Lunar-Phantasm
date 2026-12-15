#pragma once

#include "GameEntities.h"
#include <QVector>

// 只决定弹幕初态。方向、速度、形状与统一的逐帧更新解耦。
namespace BulletPattern {
enum class Pattern { Ring, Fan, Aimed, Spiral, DoubleSpiral, Flower,
                     Wave, Cross, Star, Rain, Delayed, Polar };
void spawn(QVector<Bullet> &out, Pattern pattern, QVector2D origin,
           QVector2D target, int volley);
}
