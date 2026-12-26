#pragma once

// QSELECT: pick objects by type, layer and colour.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <optional>
#include <span>
#include <vector>

namespace pongocad::tools {

enum class QuickSelectType { Any, Line, ConstructionLine, Ray, Circle, Arc, Polyline, Multiline, Point, Ellipse, Spline, Text, Dimension, Leader, Table, Hatch, Region, Insert, Image };

struct QuickSelectQuery {
    QuickSelectType type{QuickSelectType::Any};
    std::optional<core::model::LayerId> layer; ///< nullopt: any layer
    bool layerNot{false};                      ///< "≠" instead of "="
    std::optional<core::model::ColorRgb> color; ///< nullopt: any colour
    bool colorNot{false};
    bool withinSelection{false}; ///< search the current selection, not the drawing
};

/// In the current space, in sight and not on a locked layer.
[[nodiscard]] bool canBeSelected(const core::model::Document& document, const core::model::Entity& entity);

/// Ids of the matching objects, in draw order. Objects on hidden, frozen or
/// locked layers are never selected (as with a selection window).
[[nodiscard]] std::vector<core::model::EntityId> quickSelect(
    const core::model::Document& document,
    const QuickSelectQuery& query,
    std::span<const core::model::EntityId> currentSelection
);

} // namespace pongocad::tools
