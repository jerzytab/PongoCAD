#pragma once

#include <microcad/core/model/Entity.hpp>

#include <string>
#include <vector>

namespace microcad::core::model {

class Document;
struct LayerTable;

/// LAYERSTATE: how the layers of a drawing were set at some moment.
struct LayerState {
    std::string name;
    std::string description{};
    LayerId active{1};
    /// Known by their ids: a layer renamed since keeps its new name.
    std::vector<Layer> layers{};

    friend bool operator==(const LayerState&, const LayerState&) = default;
};

/// Which settings come back.
struct LayerStateParts {
    bool visible{true};
    bool frozen{true};
    bool locked{true};
    bool color{true};
    bool linetype{true};
    bool lineweight{true};
    bool printed{true};
    bool othersOff{false}; ///< turns off the layers made after the state
};

[[nodiscard]] LayerState captureLayerState(const Document& document, std::string name, std::string description = {});

/// The layers of the drawing set as in `state`. No layer appears or vanishes;
/// the current one is never frozen.
[[nodiscard]] LayerTable layersOfState(const Document& document, const LayerState& state, const LayerStateParts& parts = {});

} // namespace microcad::core::model
