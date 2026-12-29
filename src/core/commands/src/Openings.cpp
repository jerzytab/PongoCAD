#include <pongocad/core/commands/Openings.hpp>

#include "SignObjects.hpp"

#include <pongocad/core/commands/Signs.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <utility>
#include <variant>

namespace pongocad::core::commands {

namespace {

namespace geo = geometry;

double lengthOf(const std::vector<model::EntityGeometry>& pieces) {
    double sum = 0.0;
    for (const auto& piece : pieces) {
        sum += model::curveLength(piece).value_or(0.0);
    }
    return sum;
}

} // namespace

std::expected<model::Insert, std::string> openingInsert(
    const model::BlockDefinition& sign, const Opening& opening, double scale, std::string name
) {
    const auto width = opening.second - opening.first;
    if (width.length() <= geo::kDefaultEps) {
        return std::unexpected{"The posts must be in different places."};
    }
    const auto first = std::ranges::find_if(sign.entities, [](const auto& e) { return std::holds_alternative<geo::Polyline>(e.geometry); });
    if (first == sign.entities.end() || std::get<geo::Polyline>(first->geometry).vertices.size() < 2) {
        return std::unexpected{"This sign has no line between the posts."};
    }
    const auto& sample = std::get<geo::Polyline>(first->geometry).vertices;
    const auto from = sample.front().position;
    const auto to = sample.back().position;
    // In the block the first post is at 0,0 and the other one along X.
    const geo::Vec2 post{width.length(), 0.0};
    const std::array places{std::pair{from, geo::Vec2{}}, std::pair{(from + to) / 2.0, post / 2.0}, std::pair{to, post}};
    const auto toSide = opening.side - opening.first;
    const bool below = width.x * toSide.y - width.y * toSide.x < 0.0;

    std::vector<model::Entity> parts;
    for (const auto& part : sign.entities) {
        auto out = part;
        if (part.id == first->id) {
            out.geometry = geo::Polyline{{{geo::Vec2{}, 0.0}, {post, 0.0}}, false};
        } else {
            const auto box = part.boundingBox();
            const auto middle = (box.min + box.max) / 2.0;
            const auto& [there, here] = *std::ranges::min_element(places, {}, [&](const auto& p) { return p.first.distanceTo(middle); });
            out.geometry = model::translateGeometry(model::scaleGeometry(part.geometry, there, scale), here - there);
            if (below) {
                out.geometry = model::mirrorGeometry(out.geometry, {}, {1.0, 0.0});
            }
        }
        out.linetypeScale *= scale;
        parts.push_back(std::move(out));
    }
    return model::Insert{
        model::makeBlock(std::move(name), {}, std::move(parts)), opening.first, 1.0, 1.0, width.angle().normalizedTwoPi(), {}
    };
}

std::expected<model::Document, std::string> openingAt(
    const model::Document& sign, const Opening& opening, double scale, const model::Document& drawing
) {
    const auto block = signBlock(sign);
    if (!block) {
        return std::unexpected{"This sign does not show how to draw a gate."};
    }
    std::string name;
    for (int n = 1; name.empty() || drawing.findBlock(name); ++n) {
        name = std::format("{} {}", block->name, n);
    }
    auto insert = openingInsert(*block, opening, scale, std::move(name));
    if (!insert) {
        return std::unexpected{insert.error()};
    }
    detail::SignObjects out{sign, 1.0, drawing};
    out.add({}, std::move(*insert));
    return std::move(out.objects);
}

std::vector<model::EntityGeometry> withGap(
    const model::EntityGeometry& fence, const geo::Vec2& first, const geo::Vec2& second
) {
    if (!model::curveLength(fence)) {
        return {};
    }
    // A closed curve loses what lies on the way it runs, so both ways are tried.
    auto one = model::breakGeometry(fence, first, second).value_or(std::vector<model::EntityGeometry>{});
    auto other = model::breakGeometry(fence, second, first).value_or(std::vector<model::EntityGeometry>{});
    return lengthOf(one) >= lengthOf(other) ? one : other;
}

} // namespace pongocad::core::commands
