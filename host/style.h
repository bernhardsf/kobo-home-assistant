#pragma once
#include <QPainter>

namespace KoboHA {
// Match the reader dashboard's two CSS pixels at the Clara's 2x scale.
// Keep the painted outline on the original touch rectangle.
inline void drawControlFrame(QPainter &p,const QRect &bounds){
    constexpr int radius=4;
    p.drawRoundedRect(bounds,radius,radius);
}
}
