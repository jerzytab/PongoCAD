#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Entity.hpp>

#include <algorithm>
#include <type_traits>
#include <vector>

namespace microcad::core::model {

namespace {

using geometry::BoundingBox;
using geometry::Vec2;

/// Keeps the height of the arc over its chord, so a flat arc stays flat.
std::optional<EntityGeometry> stretchArc(const geometry::Arc& arc, const BoundingBox& window, const Vec2& delta) {
    const bool startMoves = window.contains(arc.startPoint());
    const bool endMoves = window.contains(arc.endPoint());
    if (startMoves == endMoves) {
        return startMoves ? std::optional{translateGeometry(arc, delta)} : std::nullopt;
    }
    const Vec2 start = arc.startPoint() + (startMoves ? delta : Vec2{});
    const Vec2 end = arc.endPoint() + (endMoves ? delta : Vec2{});
    const auto chord = end - start;
    if (chord.length() <= geometry::kDefaultEps) {
        return std::nullopt;
    }
    // Arcs run counter-clockwise, so they bulge to the right of the chord.
    const double height = arc.midPoint().distanceTo(geometry::midpoint(arc.startPoint(), arc.endPoint()));
    const auto top = geometry::midpoint(start, end) - chord.perpCcw().normalized() * height;
    const auto stretched = geometry::Arc::fromThreePoints(start, top, end);
    return stretched ? std::optional<EntityGeometry>{*stretched} : std::nullopt;
}

std::optional<EntityGeometry> stretchSpline(const geometry::Spline& spline, const BoundingBox& window, const Vec2& delta) {
    const auto grips = spline.gripPoints();
    const auto inside = static_cast<std::size_t>(
        std::ranges::count_if(grips, [&](const Vec2& p) { return window.contains(p); })
    );
    if (inside == 0) {
        return std::nullopt;
    }
    if (inside == grips.size()) {
        return translateGeometry(spline, delta);
    }
    auto result = spline;
    for (std::size_t i = 0; i < grips.size(); ++i) {
        if (window.contains(grips[i])) {
            result = result.withGripMoved(i, grips[i] + delta);
        }
    }
    return result;
}

std::optional<EntityGeometry> stretchDimension(
    const geometry::Dimension& dimension, const BoundingBox& window, const Vec2& delta
) {
    using Kind = geometry::DimensionKind;
    const auto measured = dimension.definitionPoints();
    if (dimension.kind == Kind::Radius || dimension.kind == Kind::Diameter) {
        // The circle it measures either moves whole or stays.
        const auto centre = dimension.kind == Kind::Radius
            ? dimension.first
            : geometry::midpoint(dimension.first, dimension.second);
        return window.contains(centre) ? std::optional{translateGeometry(dimension, delta)} : std::nullopt;
    }
    auto result = dimension;
    bool changed = false;
    for (Vec2* point : {&result.first, &result.second, &result.vertex, &result.linePoint}) {
        if (point == &result.vertex && dimension.kind != Kind::Angular) {
            continue;
        }
        if (window.contains(*point)) {
            *point += delta;
            changed = true;
        }
    }
    return changed ? std::optional<EntityGeometry>{std::move(result)} : std::nullopt;
}

/// Moves the vertices inside; arcs between them keep their angle.
bool stretchVertices(geometry::Polyline& polyline, const BoundingBox& window, const Vec2& delta) {
    bool changed = false;
    for (auto& vertex : polyline.vertices) {
        if (window.contains(vertex.position)) {
            vertex.position += delta;
            changed = true;
        }
    }
    return changed;
}

} // namespace

std::optional<EntityGeometry> stretchGeometry(
    const EntityGeometry& geom, const BoundingBox& window, const Vec2& delta
) {
    if (isGeometryInsideWindow(geom, window)) {
        return translateGeometry(geom, delta);
    }
    const auto movedWith = [&](const auto& item, const Vec2& anchor) {
        return window.contains(anchor) ? std::optional{translateGeometry(item, delta)} : std::nullopt;
    };
    return std::visit(
        [&](const auto& item) -> std::optional<EntityGeometry> {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                const bool start = window.contains(item.start);
                const bool end = window.contains(item.end);
                if (!start && !end) {
                    return std::nullopt;
                }
                return geometry::LineSegment{
                    start ? item.start + delta : item.start, end ? item.end + delta : item.end
                };
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                auto result = item;
                return stretchVertices(result, window, delta) ? std::optional<EntityGeometry>{std::move(result)}
                                                              : std::nullopt;
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                auto result = item;
                bool changed = false;
                for (auto& loop : result.loops) {
                    changed = stretchVertices(loop, window, delta) || changed;
                }
                return changed ? std::optional<EntityGeometry>{std::move(result)} : std::nullopt;
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return stretchArc(item, window, delta);
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return stretchSpline(item, window, delta);
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                if (std::ranges::none_of(item.points, [&](const Vec2& p) { return window.contains(p); })) {
                    return std::nullopt;
                }
                return item.withPointsMoved([&](const Vec2& p) { return window.contains(p) ? p + delta : p; });
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                return stretchDimension(item, window, delta);
            } else if constexpr (std::is_same_v<T, geometry::Circle> || std::is_same_v<T, geometry::Ellipse>) {
                return movedWith(item, item.center);
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return movedWith(item, item.base);
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                return movedWith(item, item.centroid());
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return std::nullopt; // moves only as a whole
            } else {
                return movedWith(item, item.position);
            }
        },
        geom
    );
}

} // namespace microcad::core::model
