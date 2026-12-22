#include "icon.hpp"

#include <QColor>
#include <QPainter>
#include <QPixmap>
#include <QRectF>

namespace punto::tray {

QIcon tray_icon(bool on) {
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 48, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.scale(size / 64.0, size / 64.0);  // the same shape as data/punto.svg
        painter.setBrush(on ? QColor(0x1d, 0x6f, 0xd8) : QColor(0x80, 0x80, 0x80));
        painter.drawRoundedRect(QRectF(2, 2, 60, 60), 12, 12);
        painter.setBrush(Qt::white);
        painter.drawRect(QRectF(16, 16, 32, 8));
        painter.drawRect(QRectF(16, 16, 8, 32));
        painter.drawRect(QRectF(40, 16, 8, 32));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

}  // namespace punto::tray
