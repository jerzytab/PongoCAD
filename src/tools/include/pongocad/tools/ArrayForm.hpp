#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ucs.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::tools {

/// Where one copy goes: turned around the centre, then moved.
struct ArrayPlacement {
    core::geometry::Vec2 centre{};
    core::geometry::Angle turn{};
    core::geometry::Vec2 delta{};

    [[nodiscard]] core::model::EntityGeometry of(const core::model::EntityGeometry& geometry) const;
};

/// More new objects than this in one array are a mistake.
inline constexpr std::size_t kMostArrayed = 100'000;

/// The copies, in the order of drawing.
[[nodiscard]] std::unique_ptr<core::commands::Command> arrayCommand(
    const core::model::Document& document, std::span<const core::model::EntityId> objects, std::span<const ArrayPlacement> placements
);

/// What the window of ARRAYCLASSIC is filled in with. Points are of the world,
/// angles in degrees, counterclockwise.
struct ArrayForm {
    /// Which two of the three values of a polar array are given.
    enum class Method { CountAndFill, CountAndStep, FillAndStep };

    bool polar{false};
    int rows{4};
    int columns{4};
    double rowSpacing{1.0};
    double columnSpacing{1.0};
    double angle{0.0}; ///< of the rows, from the X axis of the UCS

    core::geometry::Vec2 centre{};
    Method method{Method::CountAndFill};
    int count{4}; ///< with the original
    double fill{360.0};
    double step{90.0};
    bool turnItems{true};
    std::optional<core::geometry::Vec2> base{}; ///< of the objects; none: their middle

    /// With the value that the method leaves out worked out from the others.
    [[nodiscard]] ArrayForm completed() const;
    /// In English, or null when objects can be arrayed so.
    [[nodiscard]] const char* problem(std::size_t objects) const;
    /// Without the original.
    [[nodiscard]] std::vector<ArrayPlacement> placements(const core::model::Ucs& ucs, const core::geometry::Vec2& middle) const;
};

/// Of all the objects together.
[[nodiscard]] core::geometry::Vec2 middleOf(const core::model::Document& document, std::span<const core::model::EntityId> objects);

/// What can be shown in the drawing in place of typing.
enum class ArrayPick { Objects, Preview, Spacings, RowSpacing, ColumnSpacing, Angle, Centre, Fill, Step, Base };
[[nodiscard]] std::size_t pointsFor(ArrayPick pick) noexcept;
/// Takes as many points as pointsFor() says.
void takePoints(ArrayForm& form, ArrayPick pick, std::span<const core::geometry::Vec2> points, const core::model::Ucs& ucs);

} // namespace pongocad::tools
