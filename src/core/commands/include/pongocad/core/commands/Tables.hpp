#pragma once

#include <pongocad/core/model/Document.hpp>

#include <vector>

namespace pongocad::core::commands {

/// What objects of another drawing bring with them, as it was before, for undo.
class TablesBefore {
public:
    TablesBefore() = default;
    explicit TablesBefore(const model::Document& document);

    /// The objects that use what goes away must be gone already.
    void restore(model::Document& document) const;

private:
    std::vector<model::Layer> layers_{};
    model::TextStyles textStyles_{};
    model::DimensionStyles dimensionStyles_{};
    model::LeaderStyles leaderStyles_{};
    model::MultilineStyles multilineStyles_{};
    model::TableStyles tableStyles_{};
    std::vector<model::BlockPtr> blocks_{};
    std::vector<model::DataSet> dataSets_{};
};

} // namespace pongocad::core::commands
