#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/CoordinateSystem.hpp>
#include <pongocad/core/model/MapContents.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string_view>

namespace pongocad::core::commands {

/// MAPSYSTEM: says on what map the drawing lies; the objects stay as they are.
class SetCoordinateSystemCommand final : public Command {
public:
    explicit SetCoordinateSystemCommand(model::CoordinateSystem system) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::CoordinateSystem other_; ///< the one the drawing does not have now
};

/// The files of maps under the drawing, or the project area.
class SetMapContentsCommand final : public Command {
public:
    explicit SetMapContentsCommand(model::MapContents contents, std::string_view description = "MAP") noexcept;

    [[nodiscard]] std::string_view description() const noexcept override { return description_; }
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::MapContents other_; ///< those the drawing does not have now
    std::string_view description_; ///< a literal
};

/// Where a point of one map lies on the other; nullopt: the other does not reach so far.
using MapPoint = std::function<std::optional<geometry::Vec2>(const geometry::Vec2&)>;

/// MAPCONVERT: moves the whole model to another map. Points of lines go exactly where they belong; circles, blocks and
/// images turn and grow as the map does at their middle, and texts only turn. Views of the model follow. Constraints
/// go away, as they hold lengths and directions of the old map. nullptr when a point has no place on the other map.
[[nodiscard]] std::unique_ptr<Command> convertToMap(const model::Document& document, model::CoordinateSystem system, const MapPoint& place);

} // namespace pongocad::core::commands
