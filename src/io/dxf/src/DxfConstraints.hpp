#pragma once

// Constraints and dimensions of blocks as AutoCAD keeps them: a network of
// what depends on what, with a group of constraints and with variables.

#include "DxfObjects.hpp"

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/BlockParameters.hpp>
#include <microcad/core/model/ConstraintSolver.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace microcad::io::dxf {

/// A dimension that shapes a block.
struct RawMeasure {
    core::model::BlockMeasure measure{};
    std::string name{};
    std::string formula{};  ///< may be just a number; empty: only its value is known
    double value{0.0};      ///< angles in degrees
    std::uint64_t sign{0};  ///< the handle of its parameter, or of a DIMENSION that only the block has
};

/// What a network says. Places have handles instead of ids, and of polylines
/// the identifiers of the first vertex of a side instead of its number.
struct RawConstraints {
    std::vector<core::model::BlockConstraint> constraints{};
    std::vector<RawMeasure> measures{};
    std::vector<core::model::BlockVariable> variables{}; ///< those that formulas need
};

enum class Unknown {
    Refuse, ///< a block has to change just as in AutoCAD
    Skip
};
/// nullopt when there is something MicroCAD does not have and it is not to be
/// skipped. `find` gives records by handles.
[[nodiscard]] std::optional<RawConstraints> constraintsIn(
    const Kept& network, const std::function<const Kept*(std::uint64_t)>& find, Unknown unknown = Unknown::Refuse
);

/// The number of the side of a polyline that begins at a vertex. `identifiers`:
/// of the vertices; empty: the file has none, and they are numbered from 1.
[[nodiscard]] std::optional<std::uint32_t> sideOf(const std::vector<std::uint32_t>& identifiers, std::uint32_t vertex);
[[nodiscard]] core::model::BlockParameter parameterOf(const RawMeasure& dimension);
/// Whether it says that neighbouring sides of a polyline meet, as they always do.
[[nodiscard]] bool isOneCorner(const core::model::BlockConstraint& constraint, const core::model::EntityLookup& find);
/// Whether a measured parameter has the value the file tells. The formula of an
/// angle is changed when the file has another one of the four between two lines.
[[nodiscard]] bool meetsTold(core::model::BlockParameter& parameter, double told);

// ---------------------------------------------------------------- writing

/// What AutoCAD can call the dimensions and the variables of a block: letters,
/// digits and "_", and size does not matter.
struct NetworkNames {
    std::vector<std::string> parameters{}; ///< by their places; those without a measure too
    std::vector<std::string> formulas{};
    std::vector<std::string> variables{};
    std::vector<std::string> variableFormulas{};
};
/// nullopt when a formula needs something AutoCAD does not have.
[[nodiscard]] std::optional<NetworkNames> networkNames(const core::model::BlockBehavior& behavior);

/// What AutoCAD writes next to a dimension.
[[nodiscard]] std::string shownDimension(const NetworkNames& names, const core::model::BlockBehavior& behavior, std::size_t parameter);

[[nodiscard]] bool canBeTied(const core::model::EntityGeometry& geometry);
/// Whether AutoCAD has all the constraints and dimensions of the block. It is
/// not known how it keeps those of texts, points, inserts and bent sides.
[[nodiscard]] bool canWriteConstraints(const core::model::BlockDefinition& block);

struct NetworkPlan {
    const core::model::BlockDefinition& block;
    std::vector<std::string> objects;      ///< handles of the entities, by their places
    std::vector<std::string> parameters;   ///< the same of what shows the measured parameters; the rest is empty
    std::vector<std::string> dependencies; ///< handles to be used for what joins those with the network
    std::string handle;
    std::string owner;  ///< a dictionary
    std::string parent; ///< the network of the drawing
    int index{1};       ///< which one there it is
    std::function<std::string()> next; ///< gives free handles
    bool ofDrawing{false}; ///< its dimensions are objects instead of parameters
};
struct WrittenNetwork {
    std::string records;
    std::map<std::string, std::string, std::less<>> reactors; ///< groups for the entities, by their handles
    std::map<std::string, int, std::less<>> counts;           ///< of records, by their kinds
};
[[nodiscard]] WrittenNetwork networkOf(const NetworkPlan& plan);

/// The network of a drawing, which has `networks` of blocks.
[[nodiscard]] std::string rootNetwork(const std::string& handle, const std::string& owner, const std::vector<std::string>& networks);

} // namespace microcad::io::dxf
