#include <pongocad/core/model/Lasso.hpp>

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Flatten.hpp>
#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::core::model {

namespace geo = geometry;

namespace {

using Line = std::vector<geo::Vec2>;

/// What an object looks like, as broken lines.
struct Drawn {
    std::vector<Line> lines;
    std::vector<Line> areas; ///< closed, and full inside
};

class Drawer {
public:
    Drawer(const geo::BoundingBox& area, Drawn& out)
        : area_{area}, error_{std::max(1e-4 * std::max(area.width(), area.height()), geo::kDefaultEps)}, out_{out} {}

    void draw(const EntityGeometry& geometry) {
        std::visit([this](const auto& item) { add(item); }, geometry);
    }

private:
    void add(const geo::LineSegment& line) { out_.lines.push_back({line.start, line.end}); }
    void add(const geo::Circle& circle) { out_.lines.push_back(geo::flattened(geo::Arc{circle.center, circle.radius, {}, {}}, error_, true)); }
    void add(const geo::Arc& arc) { out_.lines.push_back(geo::flattened(arc, error_)); }
    void add(const geo::Ellipse& ellipse) { out_.lines.push_back(geo::flattened(ellipse, error_)); }
    void add(const geo::Spline& spline) { out_.lines.push_back(geo::flattened(spline, error_)); }
    void add(const geo::Point& point) { out_.lines.push_back({point.position}); }
    void add(const geo::ConstructionLine& line) {
        if (const auto part = line.within(area_)) {
            add(*part);
        }
    }
    void add(const geo::Polyline& line) {
        out_.lines.push_back(geo::flattened(line, error_));
        if (geo::isWide(line)) {
            std::ranges::move(geo::wideOutlines(line, error_), std::back_inserter(out_.areas));
        }
    }
    void add(const geo::Region& region) {
        std::ranges::for_each(region.loops, [this](const auto& loop) { add(loop); });
    }
    void add(const geo::Hatch& hatch) {
        std::ranges::for_each(hatch.loops, [this](const auto& loop) { add(loop); });
    }
    void add(const geo::Text& text) {
        const auto corners = text.corners();
        out_.areas.emplace_back(corners.begin(), corners.end());
    }
    void add(const geo::Table& table) {
        const auto parts = table.parts();
        std::ranges::for_each(parts.lines, [this](const auto& line) { add(line); });
        std::ranges::for_each(parts.texts, [this](const auto& text) { add(text); });
    }
    void add(const geo::Dimension& dimension) { addParts(dimension.parts()); }
    void add(const geo::Leader& leader) { addParts(leader.parts()); }
    void addParts(const auto& parts) {
        std::ranges::for_each(parts.lines, [this](const auto& line) { add(line); });
        std::ranges::for_each(parts.arcs, [this](const auto& arc) { add(arc); });
        if (!parts.text.content.empty()) {
            add(parts.text);
        }
    }
    void add(const Insert& insert) {
        Entity whole;
        whole.geometry = insert;
        for (const auto& part : partsNear(whole, area_)) {
            draw(part.geometry);
        }
    }
    void add(const Multiline& line) {
        for (const auto pieces = line.pieces(); const auto& piece : pieces.lines) {
            std::visit([this](const auto& shape) { add(shape); }, piece.shape);
        }
    }
    void add(const RasterImage& image) { add(image.frame()); }
    void add(const SheetView& view) { add(view.outline()); }

    geo::BoundingBox area_;
    double error_;
    Drawn& out_;
};

bool crosses(const geo::Vec2& a, const geo::Vec2& b, const geo::Vec2& c, const geo::Vec2& d) noexcept {
    const auto sideOf = [](const geo::Vec2& from, const geo::Vec2& to, const geo::Vec2& p) { return (to - from).cross(p - from) > 0.0; };
    return sideOf(a, b, c) != sideOf(a, b, d) && sideOf(c, d, a) != sideOf(c, d, b);
}

bool crossesOutline(const geo::Vec2& a, const geo::Vec2& b, std::span<const geo::Vec2> outline) noexcept {
    for (std::size_t i = 0; i < outline.size(); ++i) {
        if (crosses(a, b, outline[i], outline[(i + 1) % outline.size()])) {
            return true;
        }
    }
    return false;
}

bool crossesOutline(const Line& line, bool closed, std::span<const geo::Vec2> outline) noexcept {
    for (std::size_t i = closed ? 0 : 1; i < line.size(); ++i) {
        if (crossesOutline(line[(i + line.size() - 1) % line.size()], line[i], outline)) {
            return true;
        }
    }
    return false;
}

Drawn drawn(const EntityGeometry& geometry, const geo::BoundingBox& area) {
    Drawn out;
    Drawer{area, out}.draw(geometry);
    std::erase_if(out.lines, [](const Line& line) { return line.empty(); });
    std::erase_if(out.areas, [](const Line& line) { return line.empty(); });
    return out;
}

} // namespace

bool isInsideLasso(const EntityGeometry& geometry, std::span<const geo::Vec2> outline) {
    if (outline.size() < 3) {
        return false;
    }
    const auto area = geo::BoundingBox::fromPoints(outline);
    if (!isGeometryInsideWindow(geometry, area)) {
        return false;
    }
    auto look = drawn(geometry, area);
    if (const auto* insert = std::get_if<Insert>(&geometry); insert != nullptr && insert->isClipped()) {
        look = {.lines = {}, .areas = {insert->clipOutline()}};
    }
    // Without a crossing one point tells about the whole line.
    const auto isIn = [&](const Line& line, bool closed) { return geo::isInsideOutline(outline, line.front()) && !crossesOutline(line, closed, outline); };
    return !(look.lines.empty() && look.areas.empty()) && std::ranges::all_of(look.lines, [&](const Line& line) { return isIn(line, false); })
        && std::ranges::all_of(look.areas, [&](const Line& line) { return isIn(line, true); });
}

bool touchesLasso(const EntityGeometry& geometry, std::span<const geo::Vec2> outline) {
    if (outline.size() < 2) { // two are a line
        return false;
    }
    const auto area = geo::BoundingBox::fromPoints(outline);
    if (!doesGeometryCrossOrInsideBox(geometry, area)) {
        return false;
    }
    if (const auto* hatch = std::get_if<geo::Hatch>(&geometry); hatch != nullptr && hatch->contains(outline.front())) {
        return true;
    }
    const auto look = drawn(geometry, area);
    const auto touches = [&](const Line& line, bool closed) { return geo::isInsideOutline(outline, line.front()) || crossesOutline(line, closed, outline); };
    return std::ranges::any_of(look.lines, [&](const Line& line) { return touches(line, false); })
        || std::ranges::any_of(look.areas, [&](const Line& line) { return touches(line, true) || geo::isInsideOutline(line, outline.front()); });
}

} // namespace pongocad::core::model
