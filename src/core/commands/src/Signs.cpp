#include <microcad/core/commands/Signs.hpp>

#include "SignObjects.hpp"

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/PolylineOffset.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

/// A point well inside a polygon: its centre of mass, or the middle of its
/// widest place at that height.
geo::Vec2 middleOf(const geo::Polyline& outline) {
    const auto& v = outline.vertices;
    const auto base = v.front().position; // far from 0,0 the products lose digits
    double area = 0.0;
    geo::Vec2 sum;
    for (std::size_t i = 0; i < v.size(); ++i) {
        const auto a = v[i].position - base;
        const auto b = v[(i + 1) % v.size()].position - base;
        const double cross = a.x * b.y - b.x * a.y;
        area += cross;
        sum += (a + b) * cross;
    }
    const auto box = outline.boundingBox();
    if (geo::isZero(area)) {
        return (box.min + box.max) / 2.0;
    }
    const auto middle = base + sum / (3.0 * area);
    if (geo::isInsideLoops(std::array{outline}, middle)) {
        return middle;
    }
    std::vector<double> crossings;
    for (std::size_t i = 0; i < v.size(); ++i) {
        const auto& a = v[i].position;
        const auto& b = v[(i + 1) % v.size()].position;
        if ((a.y > middle.y) != (b.y > middle.y)) {
            crossings.push_back(a.x + (middle.y - a.y) / (b.y - a.y) * (b.x - a.x));
        }
    }
    std::ranges::sort(crossings);
    auto best = middle;
    double widest = 0.0;
    for (std::size_t i = 1; i < crossings.size(); i += 2) {
        if (const double width = crossings[i] - crossings[i - 1]; width > widest) {
            widest = width;
            best.x = (crossings[i] + crossings[i - 1]) / 2.0;
        }
    }
    return best;
}

/// The polyline beside `path`: to the left when `distance` is positive.
std::vector<geo::Polyline> beside(const geo::Polyline& path, double distance) {
    for (std::size_t i = 0; i < path.segmentCount(); ++i) {
        const auto a = path.vertices[i].position;
        const auto b = path.vertices[(i + 1) % path.vertices.size()].position;
        if (geo::areClose(a, b)) {
            continue;
        }
        const auto along = b - a;
        const auto left = geo::Vec2{-along.y, along.x} * (distance > 0.0 ? 1e-3 : -1e-3);
        return geo::offsetPolyline(path, std::abs(distance), (a + b) / 2.0 + left);
    }
    return {};
}

/// A small part at the first corner of the sample as it stands in the corner of
/// `path` between two sides; it leans with them when they are not square.
geo::Polyline inCorner(const geo::Polyline& part, const geo::Vec2& from, const geo::Vec2& corner, const geo::Vec2& u, const geo::Vec2& v) {
    auto out = part;
    for (auto& vertex : out.vertices) {
        const auto at = vertex.position - from;
        vertex.position = corner + u * at.x + v * at.y;
    }
    return out;
}

/// The parts of the sample that stand at its first corner, in every corner.
void addCorners(
    const model::BlockDefinition& block, const model::Entity& outline, const geo::Polyline& path, double scale, detail::SignObjects& out
) {
    const auto& sample = std::get<geo::Polyline>(outline.geometry).vertices;
    std::vector<geo::Vec2> corners;
    for (const auto& vertex : path.vertices) {
        if (corners.empty() || !geo::areClose(corners.back(), vertex.position)) {
            corners.push_back(vertex.position);
        }
    }
    if (corners.size() > 1 && geo::areClose(corners.front(), corners.back())) {
        corners.pop_back();
    }
    const double turn = geo::signedArea(path) > 0.0 ? 1.0 : -1.0;
    for (const auto& part : block.entities) {
        const auto* shape = std::get_if<geo::Polyline>(&part.geometry);
        const auto box = part.boundingBox();
        const auto nearest = std::ranges::min_element(sample, {}, [&](const auto& v) {
            return v.position.distanceTo((box.min + box.max) / 2.0);
        });
        if (shape == nullptr || part.id == outline.id || nearest != sample.begin()) {
            continue; // in the other corners only for the picture
        }
        for (std::size_t i = 0; i < corners.size(); ++i) {
            auto u = (corners[(i + 1) % corners.size()] - corners[i]).normalized();
            auto v = (corners[(i + corners.size() - 1) % corners.size()] - corners[i]).normalized();
            const double bend = (u.x * v.y - u.y * v.x) * turn;
            constexpr double kStraight = 0.26; // sine of 15 degrees
            if (std::abs(bend) < kStraight) {
                continue;
            }
            if (bend < 0.0) { // the outline goes around it: inside is on the other side
                u = u * -1.0;
                v = v * -1.0;
            }
            out.add(part, inCorner(*shape, sample.front().position, corners[i], u * scale, v * scale));
        }
    }
}

} // namespace

model::BlockPtr signBlock(const model::Document& sign) {
    if (sign.entities().empty()) {
        return nullptr;
    }
    const auto* insert = std::get_if<model::Insert>(&sign.entities().front().geometry);
    return insert != nullptr && insert->block && insert->block->traits.sign != model::SignKind::Symbol ? insert->block : nullptr;
}

std::expected<model::Document, std::string> signAlong(
    const model::Document& sign, const geo::Polyline& path, double scale, const model::Document& drawing
) {
    const auto block = signBlock(sign);
    const auto isPolyline = [](const model::Entity& e) { return std::holds_alternative<geo::Polyline>(e.geometry); };
    const auto first = block ? std::ranges::find_if(block->entities, isPolyline) : std::vector<model::Entity>::const_iterator{};
    if (!block || first == block->entities.end()) {
        return std::unexpected{"Ten znak nie ma linii, według której można rysować."};
    }
    const bool outline = block->traits.sign != model::SignKind::Line;
    if (path.vertices.size() < (outline ? 3U : 2U)) {
        return std::unexpected{outline ? "Obrys potrzebuje co najmniej trzech punktów." : "Linia potrzebuje dwóch punktów."};
    }
    const auto sample = std::get<geo::Polyline>(first->geometry);
    const auto sampleBox = sample.boundingBox();
    const auto start = path.vertices.front().position;
    const auto turn = [&] {
        const auto side = path.vertices[1].position - start;
        return block->traits.sign == model::SignKind::AreaAlong ? geo::Angle::fromRadians(std::atan2(side.y, side.x)) : geo::Angle{};
    }();

    detail::SignObjects made{sign, scale, drawing};
    auto& out = made.objects;
    const auto add = [&](const model::Entity& part, model::EntityGeometry geometry) { return made.add(part, std::move(geometry)); };

    auto line = path;
    line.closed = path.closed || outline;
    // A line sign may have no polyline on the line itself, only at its sides.
    const auto main = outline ? add(*first, line) : model::EntityId{};
    if (block->traits.sign == model::SignKind::AreaCorners) {
        addCorners(*block, *first, line, scale, made);
        return std::move(out);
    }
    for (const auto& part : block->entities) {
        if (outline && part.id == first->id) {
            continue;
        }
        if (const auto* other = std::get_if<geo::Polyline>(&part.geometry)) {
            double distance = 0.0;
            if (outline) {
                distance = other->boundingBox().min.y - sampleBox.min.y; // inwards
                distance *= geo::signedArea(line) > 0.0 ? 1.0 : -1.0;
            } else {
                distance = other->vertices.front().position.y - block->base.y;
            }
            for (auto& parallel : geo::isZero(distance) ? std::vector{line} : beside(line, distance * scale)) {
                add(part, std::move(parallel));
            }
        } else if (!outline) {
            continue;
        } else if (const auto* fill = std::get_if<geo::Hatch>(&part.geometry)) {
            auto hatch = *fill;
            hatch.loops = {line};
            hatch.scale *= scale;
            hatch.origin = start + ((fill->origin - sample.vertices.front().position) * scale).rotated(turn);
            hatch.rotation = geo::Angle::fromRadians(hatch.rotation.radians() + turn.radians()).normalizedTwoPi();
            const auto id = add(part, std::move(hatch));
            out.setLinks(id, model::linksOf(out, *out.findEntity(id), std::array{main}));
        } else {
            const auto from = (sampleBox.min + sampleBox.max) / 2.0;
            add(part, model::translateGeometry(model::scaleGeometry(part.geometry, from, scale), middleOf(line) - from));
        }
    }
    return std::move(out);
}

} // namespace microcad::core::commands
