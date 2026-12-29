#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Document.hpp>

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace pongocad::core::commands {

enum class Fault {
    Empty,   ///< without any size or text, or not a number
    Double,  ///< lies exactly on an older object that looks the same
    Overlap, ///< lines or arcs that partly cover each other and look the same
    Gap,     ///< an end that almost reaches another object
    Joinable ///< lines or arcs that continue each other and look the same
};
inline constexpr std::array kFaults{Fault::Empty, Fault::Double, Fault::Overlap, Fault::Gap, Fault::Joinable};

/// One fault and its repair.
struct Problem {
    Fault fault{};
    model::SpaceId space{};
    geometry::BoundingBox area{};
    std::vector<model::EntityId> objects{}; ///< all that take part in it
    std::vector<model::Entity> changed{};   ///< as they are to be
    std::vector<model::EntityId> removed{};
    double gap{0.0}; ///< how wide it is
};

/// AUDIT: of the model and all layouts, in the order of kFaults. Objects on
/// locked layers and the contents of blocks are not repaired, so they are not
/// listed. Ends further apart than `gap` are taken for intended.
[[nodiscard]] std::vector<Problem> findProblems(const model::Document& document, double gap);

/// A millimetre in the units of the drawing.
[[nodiscard]] double usualGap(const model::Document& document) noexcept;

/// Repairs the `chosen` problems and everything of the `whole` kinds in one step.
/// Of chosen problems that share an object only the first is repaired.
/// nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> repairProblems(
    const model::Document& document, double gap, std::span<const Problem> chosen, std::span<const Fault> whole
);

} // namespace pongocad::core::commands
