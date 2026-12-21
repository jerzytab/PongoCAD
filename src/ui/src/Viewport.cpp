#include <opencad2d/ui/Viewport.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace opencad2d::ui {

namespace {

// The world origin sits this many pixels from the bottom-left corner when
// the pan offset is zero.
constexpr double kOriginMarginPx = 60.0;
constexpr core::geometry::Vec2 kDefaultPan{50.0, 15.0};
constexpr double kDefaultPixelsPerUnit = 2.4;

struct QuarterTurn {
    double c;
    double s;
};

QuarterTurn rotationFor(int quarterTurns) noexcept {
    switch (quarterTurns) {
        case 1:
            return {0.0, 1.0};
        case 2:
            return {-1.0, 0.0};
        case 3:
            return {0.0, -1.0};
        default:
            return {1.0, 0.0};
    }
}

} // namespace

void Viewport::setScreenSize(const QSizeF& size) noexcept {
    ++revision_;
    screenSize_ = size;
}

QSizeF Viewport::screenSize() const noexcept {
    return screenSize_;
}

QPointF Viewport::originScreen() const noexcept {
    return QPointF{
        kOriginMarginPx + panOffsetWorld_.x * pixelsPerUnit_,
        screenSize_.height() - kOriginMarginPx - panOffsetWorld_.y * pixelsPerUnit_
    };
}

core::geometry::Vec2 Viewport::screenToWorld(const QPointF& screenPos) const noexcept {
    const QPointF origin = originScreen();
    const double u = (screenPos.x() - origin.x()) / pixelsPerUnit_;
    const double v = (origin.y() - screenPos.y()) / pixelsPerUnit_;
    const auto [c, s] = rotationFor(quarterTurns_);
    return {c * u - s * v, s * u + c * v};
}

QPointF Viewport::worldToScreen(const core::geometry::Vec2& worldPos) const noexcept {
    const QPointF origin = originScreen();
    const auto [c, s] = rotationFor(quarterTurns_);
    const double u = c * worldPos.x + s * worldPos.y;
    const double v = -s * worldPos.x + c * worldPos.y;
    return {origin.x() + u * pixelsPerUnit_, origin.y() - v * pixelsPerUnit_};
}

double Viewport::pixelsPerUnit() const noexcept {
    return pixelsPerUnit_;
}

double Viewport::pixelsToWorld(double pixels) const noexcept {
    return pixels / pixelsPerUnit_;
}

int Viewport::quarterTurns() const noexcept {
    return quarterTurns_;
}

void Viewport::panByScreenDelta(double dx, double dy) noexcept {
    ++revision_;
    panOffsetWorld_.x += dx / pixelsPerUnit_;
    panOffsetWorld_.y -= dy / pixelsPerUnit_;
}

void Viewport::keepWorldPointAt(const core::geometry::Vec2& world, const QPointF& screen) noexcept {
    const QPointF current = worldToScreen(world);
    panByScreenDelta(screen.x() - current.x(), screen.y() - current.y());
}

void Viewport::zoomAt(const QPointF& anchorScreen, double factor) noexcept {
    ++revision_;
    const auto anchorWorld = screenToWorld(anchorScreen);
    pixelsPerUnit_ = std::clamp(pixelsPerUnit_ * factor, kMinPixelsPerUnit, kMaxPixelsPerUnit);
    keepWorldPointAt(anchorWorld, anchorScreen);
}

void Viewport::zoomToBox(const core::geometry::BoundingBox& box) noexcept {
    ++revision_;
    quarterTurns_ = 0;
    if (!box.isValid()) {
        resetView();
        return;
    }
    const double w = std::max(100.0, screenSize_.width() - 80.0);
    const double h = std::max(100.0, screenSize_.height() - 80.0);
    const double boxW = std::max(10.0, box.width());
    const double boxH = std::max(10.0, box.height());
    pixelsPerUnit_ = std::clamp(std::min(w / boxW, h / boxH) * 0.82, 1e-6, 1e6);

    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(box.center(), QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5});
}

void Viewport::fitBox(const core::geometry::BoundingBox& box, double margin) noexcept {
    ++revision_;
    quarterTurns_ = 0;
    const double across = (screenSize_.width() - 2.0 * margin) / std::max(box.width(), 1e-9);
    const double up = (screenSize_.height() - 2.0 * margin) / std::max(box.height(), 1e-9);
    pixelsPerUnit_ = std::clamp(std::min(across, up), 1e-6, 1e6);
    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(box.center(), QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5});
}

void Viewport::showAt(const core::geometry::Vec2& world, const QPointF& screen, double pixelsPerUnit) noexcept {
    ++revision_;
    quarterTurns_ = 0;
    pixelsPerUnit_ = std::clamp(pixelsPerUnit, kMinPixelsPerUnit, kMaxPixelsPerUnit);
    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(world, screen);
}

void Viewport::rotateQuarterTurns(int delta) noexcept {
    ++revision_;
    const QPointF centerScreen{screenSize_.width() * 0.5, screenSize_.height() * 0.5};
    const auto centerWorld = screenToWorld(centerScreen);
    quarterTurns_ = ((quarterTurns_ + delta) % 4 + 4) % 4;
    keepWorldPointAt(centerWorld, centerScreen);
}

void Viewport::resetView() noexcept {
    ++revision_;
    panOffsetWorld_ = kDefaultPan;
    pixelsPerUnit_ = kDefaultPixelsPerUnit;
    quarterTurns_ = 0;
}

core::geometry::BoundingBox Viewport::visibleWorldBounds() const noexcept {
    const double w = screenSize_.width();
    const double h = screenSize_.height();
    const std::array<core::geometry::Vec2, 4> corners{
        screenToWorld(QPointF{0.0, 0.0}),
        screenToWorld(QPointF{w, 0.0}),
        screenToWorld(QPointF{0.0, h}),
        screenToWorld(QPointF{w, h})
    };
    return core::geometry::BoundingBox::fromPoints(corners);
}

std::uint64_t Viewport::revision() const noexcept {
    return revision_;
}

double Viewport::gridMinorStep(double minPixels) const noexcept {
    constexpr double kBaseMinorWorld = 10.0;
    const double rawScale = minPixels / (kBaseMinorWorld * pixelsPerUnit_);
    const double exponent = std::ceil(std::log(rawScale) / std::log(5.0));
    return kBaseMinorWorld * std::pow(5.0, exponent);
}

} // namespace opencad2d::ui
