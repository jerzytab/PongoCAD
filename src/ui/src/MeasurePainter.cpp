#include "MeasurePainter.hpp"

#include <pongocad/ui/CanvasColors.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QFont>
#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QString>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace {

using tools::PreviewMeasure;
using Kind = PreviewMeasure::Kind;

constexpr double kDimensionOffset = 62.0;
constexpr double kAngleRadius = 48.0;
constexpr double kSquare = 34.0;
constexpr double kDot = 2.2;

QPointF unit(const QPointF& v) {
    const double length = std::hypot(v.x(), v.y());
    return length > 0.0 ? v / length : QPointF{};
}

/// The part of the line in the rectangle.
std::optional<QLineF> clipped(const QLineF& line, const QRectF& view) {
    double from = 0.0;
    double to = 1.0;
    const auto cut = [&](double start, double change, double low, double high) {
        if (std::abs(change) < 1e-9) {
            return start >= low && start <= high;
        }
        const auto [enter, leave] = std::minmax({(low - start) / change, (high - start) / change});
        from = std::max(from, enter);
        to = std::min(to, leave);
        return from <= to;
    };
    if (!cut(line.x1(), line.dx(), view.left(), view.right()) || !cut(line.y1(), line.dy(), view.top(), view.bottom())) {
        return std::nullopt;
    }
    return QLineF{line.pointAt(from), line.pointAt(to)};
}

class MeasurePainter {
public:
    MeasurePainter(QPainter& painter, const QRectF& view, const QColor& background) : painter_{painter}, view_{view} {
        QFont font{QStringLiteral("Segoe UI")};
        font.setPixelSize(14);
        painter_.setFont(font);
        background_ = background;
        const bool onPaper = isLight(background);
        grey_ = onPaper ? QColor{0x55, 0x58, 0x5e} : QColor{0xc4, 0xc7, 0xcc};
        orange_ = onPaper ? QColor{0xb8, 0x6a, 0x00} : QColor{0xf0, 0xa0, 0x30};
    }

    void distance(const QPointF& a, const QPointF& b, const QString& text) {
        lineWithNumber(QLineF{a, b}, text, QPen{orange_, 1.0});
    }

    void rightAngle(const QPointF& corner, const QPointF& along, const QPointF& other) {
        painter_.setPen(QPen{orange_, 1.0});
        const QPointF p = corner + along * kSquare;
        const QPointF q = corner + other * kSquare;
        painter_.drawPolyline(std::initializer_list<QPointF>{p, p + other * kSquare, q}.begin(), 3);
    }

    void edge(const QPointF& a, const QPointF& b, const QPointF& away, const QString& text) {
        const QPointF along = unit(b - a);
        QPointF out{-along.y(), along.x()};
        if (QPointF::dotProduct(away - a, out) > 0.0) {
            out = -out;
        }
        const QPointF p = a + out * kDimensionOffset;
        const QPointF q = b + out * kDimensionOffset;
        drawDotted(QLineF{a, p});
        drawDotted(QLineF{b, q});
        lineWithNumber(QLineF{p, q}, text, dotted());
        dot(p);
        dot(q);
    }

    void radius(const QPointF& center, const QPointF& on, const QString& text) {
        lineWithNumber(QLineF{center, on}, text, dotted());
        dot(center);
        dot(on);
    }

    void angle(const QPointF& corner, const QPointF& along, const QPointF& other, const QString& text) {
        const double from = std::atan2(along.y(), along.x());
        const double turn = std::remainder(std::atan2(other.y(), other.x()) - from, 2.0 * std::numbers::pi);
        const auto at = [&](double part) {
            const double angle = from + turn * part;
            return corner + QPointF{std::cos(angle), std::sin(angle)} * kAngleRadius;
        };
        QPainterPath arc{at(0.0)};
        constexpr int kSteps = 24;
        for (int i = 1; i <= kSteps; ++i) {
            arc.lineTo(at(static_cast<double>(i) / kSteps));
        }
        painter_.setBrush(Qt::NoBrush);
        painter_.setPen(dotted());
        painter_.drawPath(arc);
        dot(at(0.0));
        dot(at(1.0));
        for (const double part : {0.5, 0.3, 0.7}) {
            if (number(at(part), text, grey_)) {
                break;
            }
        }
    }

private:
    [[nodiscard]] QPen dotted() const {
        QPen pen{grey_, 1.4};
        pen.setDashPattern({1.4, 2.6});
        return pen;
    }

    void drawDotted(const QLineF& line) {
        if (const auto seen = clipped(line, view_)) {
            painter_.setPen(dotted());
            painter_.drawLine(*seen);
        }
    }

    void dot(const QPointF& at) {
        painter_.setPen(Qt::NoPen);
        painter_.setBrush(grey_);
        painter_.drawEllipse(at, kDot, kDot);
    }

    /// The number goes to the middle of what is seen of the line, or as near
    /// to it as others let it.
    void lineWithNumber(const QLineF& line, const QString& text, const QPen& pen) {
        const auto seen = clipped(line, view_);
        if (!seen) {
            return;
        }
        painter_.setPen(pen);
        painter_.drawLine(*seen);
        for (const double part : {0.5, 0.4, 0.6, 0.3, 0.7, 0.2, 0.8}) {
            if (number(seen->pointAt(part), text, pen.color())) {
                return;
            }
        }
    }

    /// False when there is no room for it.
    bool number(const QPointF& center, const QString& text, const QColor& color) {
        const QFontMetricsF metrics{painter_.font()};
        QRectF box{0.0, 0.0, metrics.horizontalAdvance(text) + 8.0, metrics.height()};
        box.moveCenter(center);
        if (!view_.contains(box) || std::ranges::any_of(taken_, [&](const auto& t) { return t.intersects(box); })) {
            return false;
        }
        taken_.push_back(box);
        painter_.fillRect(box, background_);
        painter_.setPen(color);
        painter_.drawText(box, Qt::AlignCenter, text);
        return true;
    }

    QPainter& painter_;
    QRectF view_;
    QColor background_;
    QColor grey_;
    QColor orange_;
    std::vector<QRectF> taken_; ///< by numbers
};

} // namespace

void drawMeasures(
    QPainter& painter,
    std::span<const PreviewMeasure> measures,
    const std::function<QPointF(const core::geometry::Vec2&)>& toScreen,
    const QRectF& view,
    const QColor& background
) {
    painter.save();
    MeasurePainter out{painter, view, background};
    // On the screen Y runs down.
    const auto way = [](const core::geometry::Vec2& v) { return QPointF{v.x, -v.y}; };
    for (const auto& m : measures) {
        const auto text = QString::fromStdString(m.text);
        switch (m.kind) {
            case Kind::Distance: out.distance(toScreen(m.a), toScreen(m.b), text); break;
            case Kind::Edge: out.edge(toScreen(m.a), toScreen(m.b), toScreen(m.c), text); break;
            case Kind::Radius: out.radius(toScreen(m.a), toScreen(m.b), text); break;
            case Kind::Angle: out.angle(toScreen(m.a), way(m.b), way(m.c), text); break;
            case Kind::RightAngle: out.rightAngle(toScreen(m.a), way(m.b), way(m.c)); break;
        }
    }
    painter.restore();
}

} // namespace pongocad::ui
