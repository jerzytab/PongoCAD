#include <microcad/core/model/LayerState.hpp>

#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/LayerHistory.hpp>

#include <algorithm>
#include <utility>

namespace microcad::core::model {

LayerState captureLayerState(const Document& document, std::string name, std::string description) {
    return {std::move(name), std::move(description), document.activeLayerId(), document.layers()};
}

LayerTable layersOfState(const Document& document, const LayerState& state, const LayerStateParts& parts) {
    LayerTable out{document.layers(), document.activeLayerId()};
    if (document.findLayer(state.active) != nullptr) {
        out.active = state.active;
    }
    for (auto& layer : out.layers) {
        const auto saved = std::ranges::find(state.layers, layer.id, &Layer::id);
        if (saved == state.layers.end()) {
            layer.visible = layer.visible && (!parts.othersOff || layer.id == out.active);
        } else {
            layer.visible = parts.visible ? saved->visible : layer.visible;
            layer.frozen = parts.frozen ? saved->frozen : layer.frozen;
            layer.locked = parts.locked ? saved->locked : layer.locked;
            layer.color = parts.color ? saved->color : layer.color;
            layer.lineweight = parts.lineweight ? saved->lineweight : layer.lineweight;
            layer.printed = parts.printed ? saved->printed : layer.printed;
            if (parts.linetype) {
                layer.linetype = document.findLinetype(saved->linetype) != nullptr ? saved->linetype : LinetypeId::continuous();
            }
        }
        layer.frozen = layer.frozen && layer.id != out.active;
    }
    return out;
}

} // namespace microcad::core::model
