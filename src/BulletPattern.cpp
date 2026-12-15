#include "BulletPattern.h"
#include <cmath>

namespace BulletPattern {
// x 向右、y 向下，角度 0 朝右，π/2 朝下。volley 是同一种花样的第几轮。
void spawn(QVector<Bullet> &out, Pattern pattern, QVector2D origin,
           QVector2D target, int volley)
{
    constexpr float turn = 6.2831853f;
    constexpr float down = turn / 4;
    const float spin = volley * 0.115f;
    const QVector2D aim = target - origin;

    // 统一从极坐标转换到屏幕速度。判定半径取实心部分，忽略发光的外沿。
    auto send = [&](float angle, float speed, Shape shape, int color,
                    Motion motion = Motion::Straight) {
        constexpr float radii[] = {4, 3, 4, 5, 4, 9, 5, 3, 6};
        static_assert(sizeof(radii) / sizeof(float) == int(Shape::Count));
        const QVector2D dir(std::cos(angle), std::sin(angle));
        const float offset = motion == Motion::Delayed ? 70.f : 0.f;
        out.append({origin + offset * dir, speed * dir, shape, color, radii[int(shape)], motion});
    };

    switch (pattern) {
    case Pattern::Ring: // 一周均分，每轮稍稍错开缺口
        for (int i = 0; i < 20; ++i)
            send(spin + i * turn / 20, 1.85f, Shape::Orb, volley % 2 ? 3 : 6);
        break;
    case Pattern::Fan:
        for (int i = -3; i <= 3; ++i)
            send(down + i * 0.26f, 2.f, Shape::Rice, 5);
        break;
    case Pattern::Aimed: // 发射时锁定，飞行时不追踪
        for (int i = 0; i < 3; ++i)
            send(std::atan2(aim.y(), aim.x()), 2.1f + i * 0.4f, Shape::Diamond, 0);
        break;
    case Pattern::Spiral:
        for (int i = 0; i < 5; ++i)
            send(i * turn / 5 + spin * 1.8f, 1.8f, Shape::Rice, 2);
        break;
    case Pattern::DoubleSpiral:
        for (int i = 0; i < 7; ++i) {
            send(i * turn / 7 + spin, 2.1f, Shape::Rice, 6);
            send((i + 0.5f) * turn / 7 - spin, 1.75f, Shape::Diamond, 1);
        }
        break;
    case Pattern::Flower: // 六次余弦起伏，弹速差逐渐拉出花瓣
        for (int i = 0; i < 60; ++i) {
            const float a = i * turn / 60;
            send(a + spin, 1.75f + 0.53f * std::cos(6 * a), Shape::Petal, i % 2 ? 5 : 2);
        }
        break;
    case Pattern::Wave:
        for (int i = -4; i <= 4; ++i)
            send(down + i * 0.17f, 2.f, Shape::Butterfly, 3, Motion::Wave);
        break;
    case Pattern::Cross: // 四臂各有一串速度不同的针弹
        for (int arm = 0; arm < 4; ++arm)
            for (int i = 0; i < 6; ++i)
                send(turn / 8 + arm * turn / 4 + spin, 1.3f + 0.29f * i, Shape::Needle, 4);
        break;
    case Pattern::Star: // 每条边在星尖与内角间线性插值，形成五角星轮廓
        for (int i = 0; i < 10; ++i) {
            const float a = i * turn / 10 - down - spin;
            const float b = a + turn / 10;
            const QVector2D from = (i % 2 ? 1.14f : 2.45f) * QVector2D(std::cos(a), std::sin(a));
            const QVector2D to = (i % 2 ? 2.45f : 1.14f) * QVector2D(std::cos(b), std::sin(b));
            for (int j = 0; j < 5; ++j) {
                const auto v = from + (to - from) * (j / 5.f);
                send(std::atan2(v.y(), v.x()), v.length(), Shape::Star, j == 0 ? 4 : 5);
            }
        }
        break;
    case Pattern::Rain: // 错位雨线，整排缓慢横移
        for (int i = 0; i < 16; ++i) {
            origin = {16.f + 34 * i + 14 * std::sin(spin * 2), -8.f - 10 * (i % 3)};
            send(down, 2.3f, Shape::Needle, i % 2 ? 1 : 6);
        }
        break;
    case Pattern::Delayed:
        for (int i = 0; i < 20; ++i)
            send(spin + i * turn / 20, 2.4f, Shape::Halo, 7, Motion::Delayed);
        break;
    case Pattern::Polar: // 两种频率叠加，半径 r = t × speed(角度)，每轮转动主轴
        for (int i = 0; i < 80; ++i) {
            const float a = i * turn / 80;
            const float speed = 1.75f + 0.47f * std::cos(4 * a) + 0.24f * std::sin(8 * a);
            send(a + spin, speed, i % 10 ? Shape::Diamond : Shape::Jade, i % 2 ? 2 : 4);
        }
        break;
    }
}
}
