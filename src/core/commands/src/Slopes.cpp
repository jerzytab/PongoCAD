#include <pongocad/core/commands/Slopes.hpp>

#include "SignObjects.hpp"

#include <pongocad/core/commands/Signs.hpp>
#include <pongocad/core/model/SlopeStrokes.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::core::commands {

namespace {

namespace geo = geometry;

std::string freeName(const model::Document& drawing) {
    for (int n = 1;; ++n) {
        if (auto name = std::format("{}{}", model::kSlopeBlock, n); !drawing.findBlock(name)) {
            return name;
        }
    }
}

/// Its links are empty: PasteCommand finds the edges.
void toBeLinked(model::Document& out, model::EntityId strokes) {
    out.setLinks(strokes, std::make_shared<const model::Links>());
}

/// Without a sign: everything on the current layer, with the current properties.
model::Document inCurrentLook(
    const SlopeSide& top, const SlopeSide& foot, const std::vector<geo::LineSegment>& strokes, const model::Document& drawing
) {
    model::Document out;
    const auto* active = drawing.findLayer(drawing.activeLayerId());
    const auto* same = out.findLayerByName(active->name); // PasteCommand matches layers and linetypes by name
    const auto layer = same != nullptr ? same->id : out.addLayer(active->name, active->color);
    const auto settings = drawing.lineSettings();
    auto linetype = settings.linetype;
    if (const auto* current = drawing.findLinetype(linetype); current != nullptr && !linetype.isByLayer()) {
        linetype = out.defineLinetype(current->name, current->description, current->pattern);
    }
    for (const auto* side : {&top, &foot}) {
        if (side->isDrawn) {
            out.addEntity(side->line, layer, drawing.activeColor(), linetype, settings.lineweight);
        }
    }
    model::Entity look;
    look.linetype = model::LinetypeId::continuous();
    look.lineweight = settings.lineweight;
    toBeLinked(out, out.addEntity(model::slopeInsert(strokes, std::move(look), freeName(drawing)), layer, drawing.activeColor()));
    return out;
}

} // namespace

std::expected<model::Document, std::string> slopeBetween(
    const SlopeSide& top, const SlopeSide& foot, const model::Document* sign, double scale, const model::Document& drawing
) {
    const auto upper = model::slopeEdgeOf(top.line);
    const auto lower = model::slopeEdgeOf(foot.line);
    if (!upper || !lower) {
        return std::unexpected{"The edge of a slope can be a line, polyline, arc, circle, ellipse or spline."};
    }
    const auto strokes = geo::slopeStrokes(*upper, *lower);
    if (strokes.empty()) {
        return std::unexpected{"There is no room for strokes between these edges."};
    }
    if (sign == nullptr) {
        return inCurrentLook(top, foot, strokes, drawing);
    }
    // The first polyline shows the top, the second the foot and the first line a stroke.
    const auto block = signBlock(*sign);
    if (!block) {
        return std::unexpected{"This sign does not show how to draw a slope."};
    }
    std::vector<const model::Entity*> edges;
    const model::Entity* stroke = nullptr;
    for (const auto& part : block->entities) {
        if (std::holds_alternative<geo::Polyline>(part.geometry)) {
            edges.push_back(&part);
        } else if (stroke == nullptr && std::holds_alternative<geo::LineSegment>(part.geometry)) {
            stroke = &part;
        }
    }
    if (edges.size() < 2 || stroke == nullptr) {
        return std::unexpected{"This sign does not show both edges and a stroke of the slope."};
    }
    detail::SignObjects out{*sign, scale, drawing};
    if (top.isDrawn) {
        out.add(*edges[0], top.line);
    }
    if (foot.isDrawn) {
        out.add(*edges[1], foot.line);
    }
    auto asWhole = *stroke;
    asWhole.linetype = {};
    asWhole.lineweight = {};
    toBeLinked(out.objects, out.add(asWhole, model::slopeInsert(strokes, *stroke, freeName(drawing))));
    return std::move(out.objects);
}

} // namespace pongocad::core::commands
