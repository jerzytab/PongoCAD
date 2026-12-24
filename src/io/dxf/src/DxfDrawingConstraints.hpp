#pragma once

// Constraints and dimensions between the objects of a drawing. AutoCAD keeps
// them as those of a block, in the record of the model or of a layout, and
// shows the dimensions as hidden DIMENSION objects on a layer of their own.

#include "DxfConstraints.hpp"

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace microcad::io::dxf {

inline constexpr std::string_view kConstraintLayer = "*ADSK_CONSTRAINTS";

/// What a file says of them.
struct RawDrawingTies {
    std::vector<RawConstraints> spaces{}; ///< of the model and of the layouts
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> vertices{}; ///< identifiers of those of polylines, by handles
    std::unordered_set<std::uint64_t> signs{}; ///< hidden dimensions, which are no objects of the drawing
    std::unordered_set<std::uint64_t> named{}; ///< the seen ones, with texts as "d1=100"
};

/// The constraints of the document that has been read. What does not fit the
/// objects is left out. `ids`: of the objects, by handles.
[[nodiscard]] core::model::BlockBehavior tiesOf(
    const RawDrawingTies& raw, const core::model::Document& document, const std::unordered_map<std::uint64_t, core::model::EntityId>& ids
);

/// The tied objects of the model or of a layout, as if they were a block, with
/// what AutoCAD can have of their constraints.
struct TiedSpace {
    std::string record; ///< the name of its BLOCK_RECORD
    core::model::BlockPtr contents;
    std::vector<core::model::EntityId> objects; ///< ids in the drawing, by their places
};
/// `layoutRecord`: the name for a layout by its place.
[[nodiscard]] std::vector<TiedSpace> tiedSpaces(const core::model::Document& document, const std::function<std::string(std::size_t)>& layoutRecord);

/// Tells the object with constraints that a record is of, until the file is finished.
[[nodiscard]] std::string tieMark(core::model::EntityId id);
[[nodiscard]] std::optional<core::model::EntityId> markedTie(const Group& group);

/// The hidden dimensions. `handles` and `dependencies` are by the places of the parameters.
[[nodiscard]] std::string dimensionsOf(
    const TiedSpace& space, const std::vector<std::string>& handles, const std::vector<std::string>& dependencies, std::string_view owner,
    std::string_view style, bool onSheet
);

} // namespace microcad::io::dxf
