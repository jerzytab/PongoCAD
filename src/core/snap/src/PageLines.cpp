#include <pongocad/core/snap/PageLines.hpp>

#include <pongocad/core/geometry/Ellipse.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <type_traits>
#include <utility>

namespace pongocad::core::snap {

using geometry::Vec2;

namespace {

/// Zoomed out, a whole hatch can lie under the cursor: nobody can point at one of its lines then.
constexpr std::size_t kMost = 100;

/// With the centre, which can be snapped to as well.
geometry::BoundingBox reachOf(const PageLines::Shape& shape) {
    return std::visit([](const auto& item) {
        auto box = item.boundingBox();
        if constexpr (requires { item.center; }) {
            box.expandToInclude(item.center);
        }
        return box;
    }, shape);
}

/// How a page lies in the drawing.
class Placing {
public:
    Placing(const model::RasterImage& page, double width, double height)
        : page_{page}, width_{width}, height_{height}, across_{page.width() / width}, up_{page.height() / height} {
        // Sizes of pages are rounded a little.
        constexpr double kSame = 1e-3;
        even_ = std::abs(across_ / up_ - 1.0) < kSame && std::abs(page.u.dot(page.v)) < kSame * page.width() * page.height();
        mirrored_ = page.u.cross(page.v) < 0.0;
    }

    [[nodiscard]] Vec2 operator()(const Vec2& p) const { return page_.toDrawing({p.x / width_, p.y / height_}); }

    [[nodiscard]] model::EntityGeometry operator()(const geometry::LineSegment& line) const {
        return geometry::LineSegment{(*this)(line.start), (*this)(line.end)};
    }

    [[nodiscard]] model::EntityGeometry operator()(const geometry::Circle& circle) const {
        if (!even_) {
            return (*this)(geometry::Spline::fromEllipse({circle.center, {circle.radius, 0.0}, 1.0, {}, {}}));
        }
        return geometry::Circle{(*this)(circle.center), scaled(circle.radius)};
    }

    [[nodiscard]] model::EntityGeometry operator()(const geometry::Arc& arc) const {
        if (!even_) {
            return (*this)(geometry::Spline::fromEllipse({arc.center, {arc.radius, 0.0}, 1.0, arc.startAngle, arc.endAngle}));
        }
        const auto center = (*this)(arc.center);
        const auto start = ((*this)(arc.startPoint()) - center).angle();
        const auto end = ((*this)(arc.endPoint()) - center).angle();
        return geometry::Arc{center, scaled(arc.radius), mirrored_ ? end : start, mirrored_ ? start : end};
    }

    [[nodiscard]] model::EntityGeometry operator()(geometry::Spline curve) const {
        std::ranges::transform(curve.controls, curve.controls.begin(), [this](const Vec2& p) { return (*this)(p); });
        return curve;
    }

private:
    [[nodiscard]] double scaled(double length) const { return length * std::sqrt(across_ * up_); }

    const model::RasterImage& page_;
    double width_;
    double height_;
    double across_;
    double up_;
    bool even_{true};
    bool mirrored_{false};
};

} // namespace

PageLines::PageLines(double width, double height, std::vector<Shape> shapes)
    : width_{width}, height_{height}, shapes_{std::move(shapes)}, index_{std::max(width, height) / 100.0} {
    for (std::size_t i = 0; i < shapes_.size(); ++i) {
        index_.insert(i, reachOf(shapes_[i]));
    }
}

std::vector<model::EntityGeometry> PageLines::near(const model::RasterImage& page, const Vec2& cursor, double reach) const {
    geometry::BoundingBox area;
    for (const auto& corner : {Vec2{-reach, -reach}, Vec2{reach, -reach}, Vec2{reach, reach}, Vec2{-reach, reach}}) {
        const auto at = page.toImage(cursor + corner);
        area.expandToInclude({at.x * width_, at.y * height_});
    }
    auto keys = index_.query(area);
    if (keys.size() > kMost) {
        std::vector<std::pair<double, index::SpatialIndex::Key>> byDistance;
        for (const auto key : keys) {
            byDistance.emplace_back(std::visit([&](const auto& item) { return item.distanceToPoint(area.center()); }, shapes_[key]), key);
        }
        std::ranges::nth_element(byDistance, byDistance.begin() + kMost);
        byDistance.resize(kMost);
        keys.clear();
        std::ranges::transform(byDistance, std::back_inserter(keys), [](const auto& each) { return each.second; });
    }
    const Placing placed{page, width_, height_};
    std::vector<model::EntityGeometry> out;
    out.reserve(keys.size());
    for (const auto key : keys) {
        out.push_back(std::visit(placed, shapes_[key]));
    }
    return out;
}

} // namespace pongocad::core::snap
