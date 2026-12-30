#include <pongocad/core/model/RasterImage.hpp>

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>

namespace pongocad::core::model {

namespace geo = geometry;

bool RasterImage::isValid() const noexcept {
    const auto isShare = [](int value) { return value >= 0 && value <= 100; };
    const auto isFinite = [](const geo::Vec2& p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    const double area = std::abs(u.cross(v));
    return !file.empty() && page >= 0 && pixelsWide > 0 && pixelsHigh > 0 && isFinite(position) && isFinite(u) && isFinite(v)
        && area > 1e-12 * u.length() * v.length() && isShare(brightness) && isShare(contrast) && isShare(fade)
        && std::ranges::all_of(clip.outline, isFinite);
}

int RasterImage::pagePixels(double inches) noexcept {
    constexpr double kMost = 400'000.0; // more than the longest page a PDF usually has
    const double pixels = inches * kPagePixelsPerInch;
    return pixels > 1.0 ? static_cast<int>(std::lround(std::min(pixels, kMost))) : 1;
}

std::string RasterImage::fileName() const {
    return file.substr(file.find_last_of("/\\") + 1);
}

geometry::Vec2 RasterImage::toImage(const geometry::Vec2& inDrawing) const noexcept {
    const auto from = inDrawing - position;
    const double area = u.cross(v);
    return {from.cross(v) / area, u.cross(from) / area};
}

std::vector<geometry::Vec2> RasterImage::clipOutline() const {
    auto out = clip.outline;
    std::ranges::transform(out, out.begin(), [this](const geo::Vec2& p) { return toDrawing(p); });
    return out;
}

std::vector<geometry::Vec2> RasterImage::outline() const {
    return isClipped() ? clipOutline() : std::vector{position, position + u, position + u + v, position + v};
}

geometry::Polyline RasterImage::frame() const {
    geo::Polyline line;
    line.closed = true;
    for (const auto& p : outline()) {
        line.vertices.emplace_back(p, 0.0);
    }
    return line;
}

RasterImage RasterImage::withGripMoved(std::size_t index, const geometry::Vec2& to) const {
    auto out = *this;
    if (isClipped()) {
        if (index < clip.outline.size()) {
            out.clip.outline[index] = toImage(to);
            if (!geo::isSimpleOutline(out.clip.outline)) {
                return *this;
            }
        }
        return out;
    }
    const auto corners = outline();
    if (index >= corners.size()) {
        return out;
    }
    const auto still = corners[(index + 2) % 4];
    const auto diagonal = corners[index] - still;
    const double factor = (to - still).dot(diagonal) / diagonal.lengthSquared();
    constexpr double kSmallest = 1e-6;
    return factor > kSmallest ? withPointsMoved([&](const geo::Vec2& p) { return still + (p - still) * factor; }) : out;
}

geometry::BoundingBox RasterImage::boundingBox() const noexcept {
    return geo::BoundingBox::fromPoints(outline());
}

geometry::Vec2 RasterImage::closestPoint(const geometry::Vec2& point) const noexcept {
    return frame().closestPoint(point);
}

double RasterImage::distanceToPoint(const geometry::Vec2& point) const noexcept {
    return frame().distanceToPoint(point);
}

} // namespace pongocad::core::model
