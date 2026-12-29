#pragma once

#include <pongocad/core/geometry/Rgb.hpp>

#include <optional>
#include <string>

namespace pongocad::core::model {

/// DWGPROPS: what a drawing says about itself and how it wants to be shown.
struct ProjectSettings {
    std::string title{};
    std::string author{};
    std::string notes{};
    std::optional<geometry::Rgb> background{}; ///< of the model; none: as set in the program
    std::optional<geometry::Rgb> grid{};       ///< its stronger lines; none: from the background

    [[nodiscard]] bool operator==(const ProjectSettings&) const noexcept = default;
};

} // namespace pongocad::core::model
