#pragma once
#include <QPainter>
#include <QPainterPath>

// 菜单与战斗共用 4:3 画布，战场内的物理坐标独立于界面缩放。
namespace Artwork {
inline constexpr QSize Canvas{1008,756};
inline constexpr QRect Field{44,18,540,720};

inline QTransform fit(QSize size)
{
    const double s = qMin(double(size.width())/Canvas.width(),double(size.height())/Canvas.height());
    return QTransform(s,0,0,s,(size.width()-Canvas.width()*s)/2,(size.height()-Canvas.height()*s)/2);
}

// 粗衬线字用于标题菜单，系统缺少首选字体时保留同类字形。
inline QFont display(int size)
{
    QFont font;
    font.setFamilies({"Bookman Old Style","Georgia","Cambria","Times New Roman"});
    font.setBold(true);
    font.setPixelSize(size);
    return font;
}

// 按实际墨迹边界对齐。先描外沿再填字面，缩小后仍能分辨数字。
inline void outlined(QPainter &p, const QString &text, const QFont &font, QPointF anchor,
                     const QColor &fill, double stroke, Qt::Alignment align = Qt::AlignHCenter)
{
    QPainterPath letters;
    letters.addText(0,0,font,text);
    const auto box = letters.boundingRect();
    const double x = align == Qt::AlignRight ? box.right() :
                     align == Qt::AlignLeft ? box.left() : box.center().x();
    letters.translate(anchor.x()-x,anchor.y()-box.center().y());
    p.strokePath(letters,QPen(QColor(27,16,36,95),stroke+2.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.strokePath(letters,QPen(QColor("#180f1e"),stroke,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.fillPath(letters,fill);
}
}
