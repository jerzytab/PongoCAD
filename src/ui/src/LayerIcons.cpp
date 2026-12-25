#include "LayerIcons.hpp"

#include <microcad/ui/Theme.hpp>

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <cmath>

namespace microcad::ui {

namespace {

/// 16 by 16, with enough pixels for a scaled screen.
QPixmap makePixmap() {
    QPixmap pix{48, 48};
    pix.setDevicePixelRatio(3.0);
    pix.fill(Qt::transparent);
    return pix;
}

} // namespace

QIcon bulbIcon(bool on) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor glass = on ? QColor{0xf5, 0xd0, 0x3b} : QColor{0x55, 0xb4, 0xc6};
    const QColor outline = on ? QColor{0xb8, 0x8d, 0x0b} : QColor{0x2f, 0x75, 0x86};
    p.setPen(QPen{outline, 1.0});
    p.setBrush(glass);
    p.drawEllipse(QPointF{8.0, 6.5}, 4.6, 4.6);
    p.setBrush(QColor{0x9d, 0xa0, 0xa8});
    p.setPen(QPen{QColor{0x5a, 0x5d, 0x63}, 0.8});
    p.drawRect(QRectF{6.0, 10.5, 4.0, 3.5});
    return QIcon{Theme::icon(pix)};
}

QIcon freezeIcon(bool frozen) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    if (frozen) {
        // Blue snowflake
        p.setPen(QPen{QColor{0x54, 0x8a, 0xf7}, 1.4});
        for (int i = 0; i < 3; ++i) {
            const double a = static_cast<double>(i) * 3.14159265358979 / 3.0;
            const double dx = std::cos(a) * 6.0;
            const double dy = std::sin(a) * 6.0;
            p.drawLine(QPointF{8.0 - dx, 8.0 - dy}, QPointF{8.0 + dx, 8.0 + dy});
        }
    } else {
        // Yellow sun
        p.setPen(QPen{QColor{0xf5, 0xc5, 0x2b}, 1.2});
        for (int i = 0; i < 8; ++i) {
            const double a = static_cast<double>(i) * 3.14159265358979 / 4.0;
            p.drawLine(
                QPointF{8.0 + std::cos(a) * 4.6, 8.0 + std::sin(a) * 4.6},
                QPointF{8.0 + std::cos(a) * 7.0, 8.0 + std::sin(a) * 7.0}
            );
        }
        p.setPen(QPen{QColor{0xc9, 0x96, 0x0c}, 1.0});
        p.setBrush(QColor{0xf7, 0xd3, 0x4a});
        p.drawEllipse(QPointF{8.0, 8.0}, 3.4, 3.4);
    }
    return QIcon{Theme::icon(pix)};
}

QIcon lockIcon(bool locked) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor body = locked ? QColor{0xe0, 0xa8, 0x2e} : QColor{0xb4, 0xb8, 0xbf};
    p.setPen(QPen{QColor{0x6f, 0x73, 0x7a}, 1.4});
    p.setBrush(Qt::NoBrush);
    QPainterPath shackle;
    if (locked) {
        shackle.moveTo(5.0, 8.0);
        shackle.lineTo(5.0, 5.5);
        shackle.arcTo(QRectF{5.0, 2.0, 6.0, 7.0}, 180.0, -180.0);
        shackle.lineTo(11.0, 8.0);
    } else {
        shackle.moveTo(5.0, 8.0);
        shackle.lineTo(5.0, 4.5);
        shackle.arcTo(QRectF{5.0, 1.0, 6.0, 7.0}, 180.0, -180.0);
    }
    p.drawPath(shackle);
    p.setPen(QPen{QColor{0x5a, 0x4a, 0x22}, 0.8});
    p.setBrush(body);
    p.drawRoundedRect(QRectF{3.5, 8.0, 9.0, 6.5}, 1.2, 1.2);
    return QIcon{Theme::icon(pix)};
}

QIcon printerIcon(bool printed) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor line = printed ? QColor{0xce, 0xd0, 0xd6} : QColor{0x7a, 0x7e, 0x85};
    p.setPen(QPen{line, 1.1});
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF{4.5, 1.5, 7.0, 4.5}); // the paper going in
    p.setBrush(printed ? QColor{0x6f, 0x73, 0x7a} : QColor{0x43, 0x45, 0x4a});
    p.drawRoundedRect(QRectF{1.5, 6.0, 13.0, 5.5}, 1.0, 1.0);
    p.setBrush(printed ? QColor{Qt::white} : QColor{0x43, 0x45, 0x4a});
    p.drawRect(QRectF{4.5, 9.5, 7.0, 5.0}); // and out
    if (!printed) {
        p.setPen(QPen{QColor{0xe0, 0x4f, 0x4f}, 1.6});
        p.drawLine(QPointF{2.5, 13.5}, QPointF{13.5, 2.5});
    }
    return QIcon{Theme::icon(pix)};
}

QIcon viewFreezeIcon(std::optional<bool> frozen) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    // The frame of a view, with a small sun or snowflake at its corner.
    p.setPen(QPen{frozen ? QColor{0xb4, 0xb8, 0xbf} : QColor{0x55, 0x58, 0x5e}, 1.2});
    p.drawPolyline(QPolygonF{{7.0, 11.5}, {1.5, 11.5}, {1.5, 1.5}, {13.0, 1.5}, {13.0, 6.0}});
    constexpr int kRays = 4;
    const QPointF center{11.0, 11.0};
    const QColor color = !frozen ? QColor{0x55, 0x58, 0x5e} : *frozen ? QColor{0x54, 0x8a, 0xf7} : QColor{0xf5, 0xc5, 0x2b};
    p.setPen(QPen{color, 1.2});
    const int lines = frozen.value_or(false) ? 3 : kRays;
    for (int i = 0; i < lines; ++i) {
        const double a = static_cast<double>(i) * 3.14159265358979 / lines;
        const QPointF ray{std::cos(a) * 4.2, std::sin(a) * 4.2};
        p.drawLine(center - ray, center + ray);
    }
    if (!frozen.value_or(false)) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(center, 2.4, 2.4);
    }
    return QIcon{Theme::icon(pix)};
}

} // namespace microcad::ui
