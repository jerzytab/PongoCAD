#include <pongocad/core/commands/Tables.hpp>

namespace pongocad::core::commands {

TablesBefore::TablesBefore(const model::Document& document)
    : layers_{document.layers()}
    , textStyles_{document.textStyles()}
    , dimensionStyles_{document.dimensionStyles()}
    , leaderStyles_{document.leaderStyles()}
    , multilineStyles_{document.multilineStyles()}
    , tableStyles_{document.tableStyles()}
    , blocks_{document.blocks()}
    , dataSets_{document.dataSets()} {}

void TablesBefore::restore(model::Document& document) const {
    if (document.blocks().size() != blocks_.size()) {
        document.setBlocks(blocks_);
    }
    if (document.tableStyles() != tableStyles_) {
        document.setTableStyles(tableStyles_);
    }
    if (document.multilineStyles() != multilineStyles_) {
        document.setMultilineStyles(multilineStyles_);
    }
    if (document.leaderStyles() != leaderStyles_) {
        document.setLeaderStyles(leaderStyles_);
    }
    if (document.dimensionStyles() != dimensionStyles_) {
        document.setDimensionStyles(dimensionStyles_);
    }
    if (document.textStyles() != textStyles_) {
        document.setTextStyles(textStyles_);
    }
    if (document.dataSets() != dataSets_) {
        document.setDataSets(dataSets_);
    }
    if (document.layers().size() != layers_.size()) {
        document.setLayers(layers_, document.activeLayerId());
    }
}

} // namespace pongocad::core::commands
