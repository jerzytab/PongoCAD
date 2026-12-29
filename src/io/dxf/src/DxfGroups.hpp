#pragma once

// Groups of objects: GROUP objects in the dictionary ACAD_GROUP.

#include <pongocad/core/model/Document.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace pongocad::io::dxf {

struct RawGroup {
    std::string name; ///< as in the file; empty when it has none
    std::string description;
    std::vector<std::uint64_t> objects; ///< handles
};

/// The larger ones first: of groups within groups only the outer one is kept.
[[nodiscard]] std::vector<RawGroup> groupsIn(const std::string& dxf);

/// Goes among the groups of an object until withGroups().
[[nodiscard]] std::string groupMark(core::model::EntityId id);
/// Last of all, as it needs the handles the objects end up with.
[[nodiscard]] std::string withGroups(std::string dxf, const core::model::Document& document);

} // namespace pongocad::io::dxf
