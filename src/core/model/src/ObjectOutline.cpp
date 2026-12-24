#include <microcad/core/model/ObjectOutline.hpp>

#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>

#include <algorithm>
#include <variant>

namespace microcad::core::model {

namespace geo = geometry;

std::vector<geo::Vec2> outlineOf(const EntityGeometry& geometry) {
    std::vector<geo::Vec2> out;
    const auto box = searchBounds(geometry);
    const double error = (box.width() + box.height()) / 2000.0;
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        auto closed = *polyline;
        closed.closed = true;
        out = geo::flattened(closed, error);
    } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        out = geo::flattened(geo::Arc{circle->center, circle->radius, {}, {}}, error, true);
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry); ellipse != nullptr && ellipse->isFull()) {
        out = geo::flattened(*ellipse, error);
    } else if (const auto* spline = std::get_if<geo::Spline>(&geometry); spline != nullptr && spline->closed) {
        out = geo::flattened(*spline, error);
    } else if (const auto* region = std::get_if<geo::Region>(&geometry); region != nullptr && region->loops.size() == 1) {
        out = geo::flattened(region->loops.front(), error);
    }
    const auto same = [](const geo::Vec2& a, const geo::Vec2& b) { return geo::areClose(a, b); };
    out.erase(std::ranges::unique(out, same).begin(), out.end());
    while (out.size() > 1 && same(out.front(), out.back())) {
        out.pop_back();
    }
    return out;
}

} // namespace microcad::core::model
