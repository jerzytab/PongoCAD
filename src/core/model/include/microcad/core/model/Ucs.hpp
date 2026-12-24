#pragma once

// The user coordinate system (UCS): a moved origin and a turned X axis for
// typing and reading coordinates. Objects always keep world coordinates.

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::model {

class Document;

struct Ucs {
    geometry::Vec2 origin{};
    geometry::Angle angle{}; ///< of the X axis; 0 to a full turn

    [[nodiscard]] bool isWorld() const noexcept;
    [[nodiscard]] bool isTurned() const noexcept;

    [[nodiscard]] geometry::Vec2 toWorld(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] geometry::Vec2 fromWorld(const geometry::Vec2& point) const noexcept;
    /// The same for displacements, which the origin does not change.
    [[nodiscard]] geometry::Vec2 directionToWorld(const geometry::Vec2& direction) const noexcept;
    [[nodiscard]] geometry::Vec2 directionFromWorld(const geometry::Vec2& direction) const noexcept;
    /// With sides along the axes.
    [[nodiscard]] geometry::Polyline rectangle(const geometry::Vec2& cornerA, const geometry::Vec2& cornerB) const;

    [[nodiscard]] bool operator==(const Ucs& other) const noexcept;
};

struct NamedUcs {
    std::string name{};
    Ucs ucs{};

    [[nodiscard]] bool operator==(const NamedUcs&) const noexcept = default;
};

struct UcsState {
    static constexpr std::size_t kMostPrevious = 10;

    Ucs current{};
    std::vector<Ucs> previous{}; ///< for UCS Previous, the newest last; not saved in files
    std::vector<NamedUcs> named{}; ///< the names differ in more than the case

    /// After a change to `next`.
    [[nodiscard]] UcsState changedTo(const Ucs& next) const;
    /// With the current system under a name; one that has it already is replaced.
    [[nodiscard]] UcsState savedAs(const std::string& name) const;
    /// The saved system that is current; empty when there is none such.
    [[nodiscard]] std::string nameOfCurrent() const;
};

/// The system that lies on an object, for UCS Object; `at` is where it was
/// pointed at. None when the object has neither a point nor a direction to take.
[[nodiscard]] std::optional<Ucs> ucsOf(const EntityGeometry& geometry, const geometry::Vec2& at);

/// Where something points, counted from the X axis of the current UCS.
/// `radians` are of the world, here and in the result of parseDirection().
[[nodiscard]] std::string formatDirection(const Document& document, double radians);
[[nodiscard]] std::optional<double> parseDirection(const Document& document, std::string_view text);
/// The same for how far something is turned.
[[nodiscard]] std::string formatTurn(const Document& document, double radians);

} // namespace microcad::core::model
