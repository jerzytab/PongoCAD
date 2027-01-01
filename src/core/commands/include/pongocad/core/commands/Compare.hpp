#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Document.hpp>

#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pongocad::core::commands {

/// On the way from this drawing to the other one.
enum class Difference { Added, Changed, Removed };

struct Change {
    Difference kind{};
    model::SpaceId space{};
    model::EntityId here{};  ///< none when added
    model::EntityId there{}; ///< in Comparison::other; none when removed
    geometry::BoundingBox area{};
    std::optional<double> moved{}; ///< how far, when the shape is the same
    bool shape{false};
    bool layer{false};
    bool look{false};
    bool data{false}; ///< what is told about it
    bool locked{false}; ///< its layer is, so it is left alone
};

struct Comparison {
    /// The other drawing with the layers, linetypes, layouts and units of this one.
    std::shared_ptr<const model::Document> other{};
    std::vector<Change> changes{};                   ///< by kind
    std::map<model::EntityId, model::EntityId> same{}; ///< objects there and here that are the same one, changed or not
    std::vector<std::string> layers{};               ///< of both, but with another look
    std::vector<std::string> blocks{};               ///< of both, but with other contents
    std::vector<std::string> sheets{};               ///< only in one of them, so not compared
};

/// COMPARE. Objects are the same one by their shape and place, then by the
/// number the drawing gave them, then by the points they have in common.
[[nodiscard]] Comparison compareDrawings(const model::Document& here, const model::Document& there);

/// Of two objects with one number in two versions of a drawing: whether it may be the same one that was changed. A number
/// is given again when the newest object is removed and the file opened anew.
[[nodiscard]] bool isLikelySame(const model::Entity& a, const model::Entity& b);

/// Makes the chosen changes in the drawing that was compared, which must not
/// have changed since. nullptr when there are none that can be made.
[[nodiscard]] std::unique_ptr<Command> takeOver(const model::Document& here, const Comparison& comparison, std::span<const Change> chosen);

} // namespace pongocad::core::commands
