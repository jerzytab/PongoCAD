#include <microcad/core/commands/Slopes.hpp>

#include "SignObjects.hpp"

#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <format>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

std::string freeName(const model::Document& drawing) {
    for (int n = 1;; ++n) {
        if (auto name = std::format("Skarpa {}", n); !drawing.findBlock(name)) {
            return name;
        }
    }
}

/// The strokes as one object. In the block they are on layer "0" and take the
/// colour of the insert, so that both can be changed in the drawing.
model::Insert asInsert(const std::vector<geo::LineSegment>& strokes, model::Entity look, const model::Document& drawing) {
    look.layerId = model::LayerId{1};
    look.color = model::ColorRgb::fromByBlock();
    std::vector<model::Entity> parts;
    for (const auto& stroke : strokes) {
        parts.push_back(look);
        parts.back().geometry = stroke;
    }
    const auto base = strokes.front().start;
    model::BlockTraits traits;
    traits.uniformScale = true;
    return {model::makeBlock(freeName(drawing), base, std::move(parts), std::move(traits)), base, 1.0, 1.0, {}, {}};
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
    out.addEntity(asInsert(strokes, std::move(look), drawing), layer, drawing.activeColor());
    return out;
}

} // namespace

std::optional<geo::SlopeEdge> slopeEdgeOf(const model::EntityGeometry& geometry) {
    const auto line = model::boundaryCurve(geometry, {}, model::CurveDetail::Fine);
    if (!line || line->vertices.size() < 2) {
        return std::nullopt;
    }
    const auto box = line->boundingBox();
    const double size = box.min.distanceTo(box.max);
    if (!(size > 0.0)) {
        return std::nullopt;
    }
    geo::SlopeEdge out{geo::flattened(*line, size * 1e-4), line->closed};
    if (out.closed && out.points.size() > 1) {
        out.points.pop_back(); // the first one again
    }
    return out;
}

std::expected<model::Document, std::string> slopeBetween(
    const SlopeSide& top, const SlopeSide& foot, const model::Document* sign, double scale, const model::Document& drawing
) {
    const auto upper = slopeEdgeOf(top.line);
    const auto lower = slopeEdgeOf(foot.line);
    if (!upper || !lower) {
        return std::unexpected{"Krawędzią skarpy może być linia, polilinia, łuk, okrąg, elipsa albo splajn."};
    }
    const auto strokes = geo::slopeStrokes(*upper, *lower);
    if (strokes.empty()) {
        return std::unexpected{"Między tymi krawędziami nie ma miejsca na kreski."};
    }
    if (sign == nullptr) {
        return inCurrentLook(top, foot, strokes, drawing);
    }
    // The first polyline shows the top, the second the foot and the first line a stroke.
    const auto block = signBlock(*sign);
    if (!block) {
        return std::unexpected{"Ten znak nie pokazuje, jak rysować skarpę."};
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
        return std::unexpected{"Ten znak nie pokazuje obu krawędzi i kreski skarpy."};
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
    out.add(asWhole, asInsert(strokes, *stroke, drawing));
    return std::move(out.objects);
}

} // namespace microcad::core::commands
