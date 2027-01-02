#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/model/Document.hpp>

#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pongocad::core::commands {

/// Where a shape is drawn once more: as an insert of it would stand.
struct ShapeCopy {
    std::vector<model::EntityId> objects{};
    geometry::Vec2 position{};
    geometry::Angle rotation{};
    bool mirrored{false};
};

/// The same shape drawn many times.
struct Repeat {
    std::vector<model::EntityId> sample{};
    geometry::Vec2 base{}; ///< the middle of the sample
    std::vector<ShapeCopy> copies{};
};

/// Other places of the current space where the same objects stand in the same arrangement, also turned or mirrored.
/// They must look the same and carry the same data. Objects on locked layers are left alone. nullopt when the objects
/// cannot be looked for: sheet views, annotative objects and lines without an end.
[[nodiscard]] std::optional<Repeat> findCopies(const model::Document& document, std::span<const model::EntityId> sample);

/// Small shapes drawn at least three times in the current space, those that take most objects first. A shape is what
/// touches; one that touches a large object, such as a symbol on a pipe, is found only by findCopies().
[[nodiscard]] std::vector<Repeat> findRepeats(const model::Document& document);

struct NamedRepeat {
    Repeat repeat;
    std::string name;
};
/// Makes a block of each and puts inserts in the places of all its copies, in one step. Names must be new. The error is
/// a message for the user.
[[nodiscard]] std::expected<std::unique_ptr<Command>, std::string> repeatsToBlocks(
    const model::Document& document, std::span<const NamedRepeat> repeats
);

} // namespace pongocad::core::commands
