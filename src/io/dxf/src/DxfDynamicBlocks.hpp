#pragma once

// Dynamic blocks: the evaluation graphs AutoCAD keeps for blocks whose inserts
// have values of their own, and what it keeps for each such insert.

#include "DxfDrawingConstraints.hpp"

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pongocad::io::dxf {

/// The group an object says with that it is not seen. Before withDynamicBlocks()
/// it has model::Entity::hiddenIn.
inline constexpr int kLooksGroup = 60;

/// What a file says of dynamic blocks. Blocks with other parameters or actions
/// too are left out: their inserts stay ordinary ones that look as they should.
struct RawDynamicBlocks {
    /// The objects AutoCAD has listed for an action that takes whole ones, or
    /// those in the frame of a stretch that it has not.
    struct Selection {
        std::size_t parameter{0};
        std::size_t action{0};
        std::set<std::uint64_t> objects{};       ///< handles
        std::vector<core::geometry::Vec2> others{}; ///< points of the parameters and lists it takes
        bool isLeft{false};
    };
    struct Definition {
        core::model::BlockBehavior behavior{};
        std::vector<Selection> selections{};
        std::vector<std::set<std::uint64_t>> seen{}; ///< handles of the objects of every look
        std::set<std::uint64_t> sorted{};            ///< the objects the looks tell apart
        std::set<std::uint64_t> signs{};             ///< the objects that only show a dimension of a size
        std::set<std::uint64_t> helpers{};           ///< objects only constraints need: AutoCAD shows them in its block editor
        std::vector<double> told{};                  ///< values of measured parameters in the file, by their places

        [[nodiscard]] std::uint32_t hiddenIn(std::uint64_t handle) const;
    };
    /// An insert that shows a changed copy of a block.
    struct Own {
        std::string block;
        std::vector<core::model::ShownParameter> shown{};
        std::string look{}; ///< empty: the first one
        std::vector<std::string> rows{}; ///< names of the chosen ones, by lists; empty: not known
    };
    std::map<std::string, Definition, std::less<>> blocks; ///< by names
    std::unordered_map<std::uint64_t, Own> inserts;        ///< by handles
    std::set<std::string, std::less<>> copies;             ///< blocks only such inserts show, if any
    std::unordered_set<std::uint64_t> hidden;              ///< handles of objects of blocks that are not to be seen
    RawDrawingTies drawing{};
};
[[nodiscard]] RawDynamicBlocks dynamicBlocksIn(const std::string& dxf);

/// The behavior with a frame for every list of objects, and with constraints
/// that name the entities by their ids; nullopt when no frame takes just those
/// or when they do not fit. `handles`: of the entities, by their places.
[[nodiscard]] std::optional<core::model::BlockBehavior> withFrames(
    const RawDynamicBlocks::Definition& definition, const std::vector<core::model::Entity>& entities,
    const std::vector<std::uint64_t>& handles
);

/// A block written for inserts with values of their own.
struct ChangedCopy {
    std::string name; ///< "*U1", "*U2"...
    std::string of;
    std::vector<core::model::BlockValue> values;
    std::size_t look{0}; ///< its number
};
/// The drawing with such blocks, and with inserts that show them; nullopt when
/// there is nothing to change.
[[nodiscard]] std::optional<core::model::Document> withChangedCopies(
    const core::model::Document& document, std::vector<ChangedCopy>& copies
);

/// The finished file with what makes blocks dynamic, the values of their inserts
/// and the constraints between the objects of the drawing.
[[nodiscard]] std::string withDynamicBlocks(
    const std::string& dxf, const core::model::Document& document, const std::vector<ChangedCopy>& copies,
    const std::vector<TiedSpace>& spaces
);

} // namespace pongocad::io::dxf
