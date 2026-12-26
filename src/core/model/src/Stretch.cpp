#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <algorithm>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace pongocad::core::model {

namespace {

using geometry::BoundingBox;
using geometry::Vec2;

/// The windows that cut an object, and where they take its points.
class Pull {
public:
    explicit Pull(std::vector<StretchMove> moves) : moves_{std::move(moves)} {}

    [[nodiscard]] bool takes(const Vec2& point) const noexcept {
        return std::ranges::any_of(moves_, [&](const StretchMove& m) { return m.window.contains(point); });
    }
    [[nodiscard]] Vec2 at(const Vec2& point) const noexcept {
        Vec2 delta{};
        for (const auto& move : moves_) {
            if (move.window.contains(point)) {
                delta += move.delta;
            }
        }
        return delta;
    }

private:
    std::vector<StretchMove> moves_;
};

/// Keeps the height of the arc over its chord, so a flat arc stays flat.
std::optional<EntityGeometry> stretchArc(const geometry::Arc& arc, const Pull& pull) {
    if (!pull.takes(arc.startPoint()) && !pull.takes(arc.endPoint())) {
        return std::nullopt;
    }
    const auto startDelta = pull.at(arc.startPoint());
    const auto endDelta = pull.at(arc.endPoint());
    if (geometry::areClose(startDelta, endDelta)) {
        return translateGeometry(arc, startDelta);
    }
    const Vec2 start = arc.startPoint() + startDelta;
    const Vec2 end = arc.endPoint() + endDelta;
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

std::optional<EntityGeometry> stretchSpline(const geometry::Spline& spline, const Pull& pull) {
    const auto grips = spline.gripPoints();
    if (std::ranges::none_of(grips, [&](const Vec2& p) { return pull.takes(p); })) {
        return std::nullopt;
    }
    const auto first = pull.at(grips.front());
    if (std::ranges::all_of(grips, [&](const Vec2& p) { return geometry::areClose(pull.at(p), first); })) {
        return translateGeometry(spline, first);
    }
    auto result = spline;
    for (std::size_t i = 0; i < grips.size(); ++i) {
        if (pull.takes(grips[i])) {
            result = result.withGripMoved(i, grips[i] + pull.at(grips[i]));
        }
    }
    return result;
}

std::optional<EntityGeometry> stretchDimension(
    const geometry::Dimension& dimension, const Pull& pull
) {
    using Kind = geometry::DimensionKind;
    const auto measured = dimension.definitionPoints();
    if (dimension.isRadial()) {
        // The circle it measures either moves whole or stays.
        const auto centre = dimension.kind != Kind::Diameter
            ? dimension.first
            : geometry::midpoint(dimension.first, dimension.second);
        return pull.takes(centre) ? std::optional{translateGeometry(dimension, pull.at(centre))} : std::nullopt;
    }
    auto result = dimension;
    bool changed = false;
    for (Vec2* point : {&result.first, &result.second, &result.vertex, &result.linePoint}) {
        const bool used = point == &result.vertex ? dimension.kind == Kind::Angular || dimension.kind == Kind::ArcLength
            : point == &result.second ? dimension.kind != Kind::Ordinate
                                      : true;
        if (!used) {
            continue;
        }
        if (pull.takes(*point)) {
            *point += pull.at(*point);
            changed = true;
        }
    }
    return changed ? std::optional<EntityGeometry>{std::move(result)} : std::nullopt;
}

/// Moves the vertices inside; arcs between them keep their angle.
bool stretchVertices(geometry::Polyline& polyline, const Pull& pull) {
    bool changed = false;
    for (auto& vertex : polyline.vertices) {
        if (pull.takes(vertex.position)) {
            vertex.position += pull.at(vertex.position);
            changed = true;
        }
    }
    return changed;
}

std::optional<EntityGeometry> stretchCut(const EntityGeometry& geom, const Pull& pull) {
    const auto movedWith = [&](const auto& item, const Vec2& anchor) {
        return pull.takes(anchor) ? std::optional{translateGeometry(item, pull.at(anchor))} : std::nullopt;
    };
    return std::visit(
        [&](const auto& item) -> std::optional<EntityGeometry> {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                if (!pull.takes(item.start) && !pull.takes(item.end)) {
                    return std::nullopt;
                }
                return geometry::LineSegment{item.start + pull.at(item.start), item.end + pull.at(item.end)};
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                auto result = item;
                return stretchVertices(result, pull) ? std::optional<EntityGeometry>{std::move(result)}
                                                              : std::nullopt;
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                auto result = item;
                bool changed = false;
                for (auto& loop : result.loops) {
                    changed = stretchVertices(loop, pull) || changed;
                }
                return changed ? std::optional<EntityGeometry>{std::move(result)} : std::nullopt;
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return stretchArc(item, pull);
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return stretchSpline(item, pull);
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                if (std::ranges::none_of(item.gripPoints(), [&](const Vec2& p) { return pull.takes(p); })) {
                    return std::nullopt;
                }
                return item.withPointsMoved([&](const Vec2& p) { return p + pull.at(p); });
            } else if constexpr (std::is_same_v<T, Multiline>) {
                if (std::ranges::none_of(item.points, [&](const Vec2& p) { return pull.takes(p); })) {
                    return std::nullopt;
                }
                return item.withPointsMoved([&](const Vec2& p) { return p + pull.at(p); });
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                return stretchDimension(item, pull);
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

} // namespace

std::optional<EntityGeometry> stretchGeometry(const EntityGeometry& geom, const BoundingBox& window, const Vec2& delta) {
    const StretchMove move{window, delta};
    return stretchGeometry(geom, std::span{&move, 1});
}

std::optional<EntityGeometry> stretchGeometry(const EntityGeometry& geom, std::span<const StretchMove> moves) {
    // Those around the whole object move it as it is, the others change its shape.
    std::vector<StretchMove> cutting;
    Vec2 whole{};
    for (const auto& move : moves) {
        if (isGeometryInsideWindow(geom, move.window)) {
            whole += move.delta;
        } else {
            cutting.push_back(move);
        }
    }
    const bool moved = cutting.size() < moves.size();
    auto changed = cutting.empty() ? std::nullopt : stretchCut(geom, Pull{std::move(cutting)});
    if (!moved) {
        return changed;
    }
    return translateGeometry(changed ? *changed : geom, whole);
}

} // namespace pongocad::core::model
