#pragma once

#include <QDragEnterEvent>
#include <QMimeData>

namespace pongocad::test {

/// Data dragged over a widget. The constructor taking a QPoint is deprecated in Qt 6.12, and Debian's Qt 6.8 has no other.
inline QDragEnterEvent dragEnter(const QMimeData& data) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    return QDragEnterEvent{QPointF{10.0, 10.0}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
#else
    return QDragEnterEvent{QPoint{10, 10}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
#endif
}

} // namespace pongocad::test
