#include <microcad/ui/Viewport.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace microcad::ui {

namespace {

// The world origin sits this many pixels from the bottom-left corner when
// the pan offset is zero.
constexpr double kOriginMarginPx = 60.0;
constexpr core::geometry::Vec2 kDefaultPan{50.0, 15.0};
constexpr double kDefaultPixelsPerUnit = 2.4;

} // namespace

void Viewport::setScreenSize(const QSizeF& size) noexcept {
    ++revision_;
    screenSize_ = size;
}

void Viewport::resizeAroundMiddle(const QSizeF& size) noexcept {
    if (screenSize_.isEmpty()) {
        setScreenSize(size); // nothing was seen yet
        return;
    }
    const auto middle = screenToWorld({screenSize_.width() * 0.5, screenSize_.height() * 0.5});
    setScreenSize(size);
    keepWorldPointAt(middle, {size.width() * 0.5, size.height() * 0.5});
}

void Viewport::resizeKeepingHeight(const QSizeF& size) noexcept {
    const double before = screenSize_.height();
    resizeAroundMiddle(size);
    if (before > 0.0 && size.height() > 0.0) {
        zoomAt({size.width() * 0.5, size.height() * 0.5}, size.height() / before);
    }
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
    const auto [c, s] = level_;
    return {c * u - s * v, s * u + c * v};
}

QPointF Viewport::worldToScreen(const core::geometry::Vec2& worldPos) const noexcept {
    const QPointF origin = originScreen();
    const auto [c, s] = level_;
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

core::geometry::Angle Viewport::rotation() const noexcept {
    return level_.angle().normalizedTwoPi();
}

const core::geometry::Vec2& Viewport::levelDirection() const noexcept {
    return level_;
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
    if (!box.isValid()) {
        resetView();
        return;
    }
    const double w = std::max(100.0, screenSize_.width() - 80.0);
    const double h = std::max(100.0, screenSize_.height() - 80.0);
    const double across = std::abs(level_.x);
    const double along = std::abs(level_.y);
    const double boxW = std::max(10.0, across * box.width() + along * box.height()); // as it lies on the screen
    const double boxH = std::max(10.0, along * box.width() + across * box.height());
    pixelsPerUnit_ = std::clamp(std::min(w / boxW, h / boxH) * 0.82, 1e-6, 1e6);

    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(box.center(), QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5});
}

void Viewport::fitBox(const core::geometry::BoundingBox& box, double margin) noexcept {
    ++revision_;
    level_ = {1.0, 0.0};
    const double across = (screenSize_.width() - 2.0 * margin) / std::max(box.width(), 1e-9);
    const double up = (screenSize_.height() - 2.0 * margin) / std::max(box.height(), 1e-9);
    pixelsPerUnit_ = std::clamp(std::min(across, up), 1e-6, 1e6);
    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(box.center(), QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5});
}

void Viewport::showArea(const core::model::ViewArea& area) noexcept {
    ++revision_;
    const double across = screenSize_.width() / std::max(area.width, 1e-9);
    const double up = screenSize_.height() / std::max(area.height, 1e-9);
    pixelsPerUnit_ = std::clamp(std::min(across, up), kMinPixelsPerUnit, kMaxPixelsPerUnit);
    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(area.center, QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5});
}

core::model::ViewArea Viewport::area() const noexcept {
    return {
        screenToWorld(QPointF{screenSize_.width() * 0.5, screenSize_.height() * 0.5}),
        screenSize_.width() / pixelsPerUnit_,
        screenSize_.height() / pixelsPerUnit_,
        rotation(),
    };
}

void Viewport::showAt(const core::geometry::Vec2& world, const QPointF& screen, double pixelsPerUnit) noexcept {
    ++revision_;
    level_ = {1.0, 0.0};
    pixelsPerUnit_ = std::clamp(pixelsPerUnit, kMinPixelsPerUnit, kMaxPixelsPerUnit);
    panOffsetWorld_ = {0.0, 0.0};
    keepWorldPointAt(world, screen);
}

void Viewport::rotateQuarterTurns(int delta) noexcept {
    auto level = level_;
    for (int i = ((delta % 4) + 4) % 4; i > 0; --i) {
        level = {-level.y, level.x};
    }
    turnToDirection(level);
}

void Viewport::turnTo(core::geometry::Angle level) noexcept {
    const auto exact = [](double v) { return std::abs(v) < 1e-12 ? 0.0 : v; }; // cos 90 is not quite 0
    turnToDirection({exact(std::cos(level.radians())), exact(std::sin(level.radians()))});
}

void Viewport::turnToDirection(const core::geometry::Vec2& level) noexcept {
    ++revision_;
    const QPointF centerScreen{screenSize_.width() * 0.5, screenSize_.height() * 0.5};
    const auto centerWorld = screenToWorld(centerScreen);
    level_ = level;
    keepWorldPointAt(centerWorld, centerScreen);
}

void Viewport::resetView() noexcept {
    ++revision_;
    panOffsetWorld_ = kDefaultPan;
    pixelsPerUnit_ = kDefaultPixelsPerUnit;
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

} // namespace microcad::ui
