#include "common/screengrabber.h"

#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>

namespace nazar {

CapturedScreen grabPrimaryScreen()
{
    CapturedScreen result;
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen)
        return result;
    const QPixmap pixmap = screen->grabWindow(0);
    if (pixmap.isNull())
        return result;
    result.image = pixmap.toImage().convertToFormat(QImage::Format_RGB32);
    result.image.setDevicePixelRatio(1.0);
    const qreal dpr = screen->devicePixelRatio();
    const QRect g = screen->geometry();
    result.physicalOrigin = QPoint(qRound(g.x() * dpr), qRound(g.y() * dpr));
    return result;
}

} // namespace nazar
