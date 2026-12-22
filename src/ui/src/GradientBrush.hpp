#pragma once

#include <microcad/core/geometry/Hatch.hpp>

#include <QBrush>
#include <QLinearGradient>
#include <QLineF>
#include <QRadialGradient>

namespace microcad::ui {

/// `place` takes a world point to the painter. `gray`: for one-colour prints.
template <typename Place>
[[nodiscard]] QBrush gradientBrush(const core::geometry::GradientFill& fill, Place place, int alpha = 255, bool gray = false) {
    const QPointF from = place(fill.from);
    const QPointF to = place(fill.to);
    QGradientStops stops;
    for (const auto& [at, color] : fill.stops) {
        QColor shown{color.r, color.g, color.b};
        if (gray) {
            const int level = qGray(shown.rgb());
            shown = QColor{level, level, level};
        }
        shown.setAlpha(alpha);
        stops.append({at, shown});
    }
    if (fill.radial) {
        QRadialGradient radial{from, QLineF{from, to}.length()};
        radial.setStops(stops);
        return radial;
    }
    QLinearGradient linear{from, to};
    linear.setStops(stops);
    return linear;
}

} // namespace microcad::ui
