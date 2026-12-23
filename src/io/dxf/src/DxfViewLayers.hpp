#pragma once

// How layers look in single viewports, which libdxfrw skips: XRECORDs in the
// extension dictionary of a layer.

#include <microcad/core/model/Document.hpp>

#include "DxfLayerStates.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace microcad::io::dxf {

struct RawLayerLook {
    std::uint64_t layer{0}; ///< handles
    std::uint64_t viewport{0};
    std::optional<std::uint32_t> color{}; ///< its kind in the highest byte
    std::optional<std::uint64_t> linetype{};
    std::optional<int> lineweight{};
};

/// One for every setting. ASCII DXF only.
[[nodiscard]] std::vector<RawLayerLook> layerLooksIn(const std::string& dxf);

/// Puts them into a finished file, record by record.
class LayerLookWriter {
public:
    /// `dxf`: the file as libdxfrw wrote it; `views`: the looks in every
    /// VIEWPORT, in file order. All of them must outlive the writer.
    LayerLookWriter(const std::string& dxf, const core::model::Document& document, std::vector<std::vector<core::model::LayerLook>> views);

    [[nodiscard]] std::uint64_t handleCount() const noexcept;
    void setFirstHandle(std::uint64_t handle) noexcept { first_ = handle; }
    /// The groups after the handle of a layer.
    [[nodiscard]] std::string layerLink(std::string_view layerHandle) const;
    /// `index`: which VIEWPORT, from 0.
    void addViewport(std::size_t index, std::string_view handle);
    /// For the end of the OBJECTS section.
    [[nodiscard]] std::string objects(const HandleOf& linetype) const;

private:
    struct Layer {
        core::model::LayerId id;
        std::string handle;
    };

    const core::model::Document& document_;
    std::vector<std::vector<core::model::LayerLook>> views_;
    std::vector<Layer> layers_{}; ///< those that look different anywhere
    std::vector<std::string> viewports_{};
    std::uint64_t first_{0};
};

} // namespace microcad::io::dxf
