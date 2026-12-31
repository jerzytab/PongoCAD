#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/CoordinateSystem.hpp>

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

/// Where a point of one map lies on the other; nullopt: the other does not reach so far.
using MapPoint = std::function<std::optional<geometry::Vec2>(const geometry::Vec2&)>;

/// MAPCONVERT: moves the whole model to another map. Points of lines go exactly where they belong; circles, blocks and
/// images turn and grow as the map does at their middle, and texts only turn. Views of the model follow. Constraints
/// go away, as they hold lengths and directions of the old map. nullptr when a point has no place on the other map.
[[nodiscard]] std::unique_ptr<Command> convertToMap(const model::Document& document, model::CoordinateSystem system, const MapPoint& place);

} // namespace pongocad::core::commands
