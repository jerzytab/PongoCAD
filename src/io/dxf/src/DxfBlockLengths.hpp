#pragma once

// Dynamic blocks: the evaluation graphs AutoCAD keeps for blocks whose inserts
// have lengths of their own, and what it keeps for each such insert.

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace microcad::io::dxf {

/// What a file says of lengths. Blocks with other parameters or actions too are
/// left out: their inserts stay ordinary ones that look as they should.
struct RawBlockLengths {
    std::map<std::string, core::model::BlockLengths, std::less<>> blocks; ///< by names
    /// By handles of inserts that show a stretched copy: an empty block with the
    /// name of the right one and the lengths, see withLengthsOf().
    std::unordered_map<std::uint64_t, core::model::BlockPtr> inserts;
    std::set<std::string, std::less<>> copies; ///< blocks only such inserts show
};
[[nodiscard]] RawBlockLengths blockLengthsIn(const std::string& dxf);

/// A block written for inserts with lengths of their own.
struct StretchedCopy {
    std::string name; ///< "*U1", "*U2"...
    std::string of;
    std::vector<double> lengths;
};
/// The drawing with such blocks, and with inserts that show them; nullopt when
/// there is nothing to change.
[[nodiscard]] std::optional<core::model::Document> withStretchedCopies(
    const core::model::Document& document, std::vector<StretchedCopy>& copies
);

/// The finished file with the lengths of the blocks and of their inserts.
[[nodiscard]] std::string withBlockLengths(
    const std::string& dxf, const core::model::Document& document, const std::vector<StretchedCopy>& copies
);

} // namespace microcad::io::dxf
