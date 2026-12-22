#pragma once

#include <microcad/core/model/Document.hpp>

#include <deque>
#include <optional>
#include <vector>

namespace microcad::core::model {

struct LayerTable {
    std::vector<Layer> layers{};
    LayerId active{};
};

/// Earlier states of the layers, for WARSTWAPOPRZ: goes back in the layers
/// without touching what was drawn since.
class LayerHistory {
public:
    /// Call after every change of the drawing. A return to the state before,
    /// by undo, takes that state off the history.
    void note(const Document& document);
    /// The layers as they were before the last change that can be taken back;
    /// nullopt when there is none. Names stay, and so do layers added since;
    /// deleted ones do not come back. The caller puts the result in the drawing.
    [[nodiscard]] std::optional<LayerTable> takePrevious(const Document& document);
    /// For another drawing.
    void clear() noexcept;

private:
    std::optional<LayerTable> current_{};
    std::deque<LayerTable> earlier_{};
};

} // namespace microcad::core::model
