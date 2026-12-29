#pragma once

// Saved states of layers, which libdxfrw skips: XRECORDs in the dictionary
// ACAD_LAYERSTATES, which belongs to the table of layers.

#include <pongocad/core/model/Document.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

struct RawLayerState {
    struct Settings {
        std::uint64_t layer{0}; ///< handles
        std::uint64_t linetype{0};
        int flags{0};
        int aci{7};
        std::optional<int> trueColor{};
        int lineweight{-3};
    };
    std::string name;
    std::string description;
    std::string active; ///< a name
    std::vector<Settings> layers;
};

/// ASCII DXF only.
[[nodiscard]] std::vector<RawLayerState> layerStatesIn(const std::string& dxf);

/// How many handles layerStateObjects() takes.
[[nodiscard]] std::uint64_t layerStateHandles(const core::model::Document& document) noexcept;

/// The dictionaries and records for the end of the OBJECTS section; the first
/// one, with the handle `first`, is the extension dictionary of the table `owner`.
/// The functions give handles by names, empty for unknown ones.
using HandleOf = std::function<std::string_view(std::string_view name)>;
[[nodiscard]] std::string layerStateObjects(
    const core::model::Document& document, std::uint64_t first, std::string_view owner, const HandleOf& layer,
    const HandleOf& linetype
);

} // namespace pongocad::io::dxf
