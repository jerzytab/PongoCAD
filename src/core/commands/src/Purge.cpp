#include <pongocad/core/commands/Purge.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/model/References.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <set>
#include <string_view>
#include <utility>

namespace pongocad::core::commands {

namespace {

template <typename Item>
bool has(const std::vector<Item>& items, const Item& item) {
    return std::ranges::find(items, item) != items.end();
}

/// What the objects that stay need. Styles are known by their table entries, as
/// names in objects may differ in case.
struct Needed {
    std::set<std::uint64_t> layers{};
    std::set<std::uint32_t> linetypes{};
    std::set<const geometry::TextStyle*> textStyles{};
    std::set<const geometry::DimensionStyle*> dimensionStyles{};
    std::set<const geometry::LeaderStyle*> leaderStyles{};
    std::set<const model::MultilineStyle*> multilineStyles{};
    std::set<const geometry::TableStyle*> tableStyles{};

    void add(const model::Document& document, const std::vector<model::Entity>& entities) {
        for (const auto& entity : entities) {
            layers.insert(entity.layerId.value);
            linetypes.insert(entity.linetype.value);
            if (const auto* text = std::get_if<geometry::Text>(&entity.geometry)) {
                textStyles.insert(document.findTextStyle(text->style.name));
            } else if (const auto* dimension = std::get_if<geometry::Dimension>(&entity.geometry)) {
                dimensionStyles.insert(document.findDimensionStyle(dimension->style.name));
            } else if (const auto* leader = std::get_if<geometry::Leader>(&entity.geometry)) {
                leaderStyles.insert(document.findLeaderStyle(leader->style.name));
            } else if (const auto* line = std::get_if<model::Multiline>(&entity.geometry)) {
                multilineStyles.insert(document.findMultilineStyle(line->style.name));
            } else if (const auto* table = std::get_if<geometry::Table>(&entity.geometry)) {
                tableStyles.insert(document.findTableStyle(table->style.name));
            } else if (const auto* view = std::get_if<model::SheetView>(&entity.geometry)) {
                for (const auto& look : view->looks) {
                    linetypes.insert(look.linetype.value_or(model::LinetypeId{}).value);
                }
            }
        }
    }
};

bool isInEveryDrawing(const model::Linetype& linetype) {
    static const model::Document kNew;
    return kNew.findLinetypeByName(linetype.name) != nullptr; // it would be back once the file is opened
}

/// The names of `chosen` that may go; the style `fixed` stays.
template <typename Table, typename Style>
std::vector<std::string> removableStyles(
    const Table& table, const std::vector<std::string>& chosen, const std::set<const Style*>& needed, std::string_view fixed
) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < table.styles.size(); ++i) {
        const auto& style = table.styles[i];
        if (i != table.current && style.name != fixed && !needed.contains(&style) && has(chosen, style.name)) {
            out.push_back(style.name);
        }
    }
    return out;
}

template <typename Table>
Table without(const Table& table, const std::vector<std::string>& names) {
    Table out{{}, 0};
    for (std::size_t i = 0; i < table.styles.size(); ++i) {
        if (i == table.current) {
            out.current = out.styles.size();
        }
        if (!has(names, table.styles[i].name)) {
            out.styles.push_back(table.styles[i]);
        }
    }
    return out;
}

/// Everything the tables hold.
TableItems allItems(const model::Document& document) {
    TableItems out;
    const auto names = [](const auto& styles) {
        std::vector<std::string> found;
        std::ranges::transform(styles, std::back_inserter(found), [](const auto& style) { return style.name; });
        return found;
    };
    std::ranges::transform(document.blocks(), std::back_inserter(out.blocks), [](const auto& block) { return block->name; });
    std::ranges::transform(document.layers(), std::back_inserter(out.layers), &model::Layer::id);
    std::ranges::transform(document.linetypes(), std::back_inserter(out.linetypes), &model::Linetype::id);
    out.textStyles = names(document.textStyles().styles);
    out.dimensionStyles = names(document.dimensionStyles().styles);
    out.leaderStyles = names(document.leaderStyles().styles);
    out.multilineStyles = names(document.multilineStyles().styles);
    out.tableStyles = names(document.tableStyles().styles);
    return out;
}

} // namespace

std::size_t TableItems::count() const noexcept {
    return blocks.size() + layers.size() + linetypes.size() + textStyles.size() + dimensionStyles.size() + leaderStyles.size()
        + multilineStyles.size() + tableStyles.size();
}

TableItems unusedItems(const model::Document& document) {
    return removableItems(document, allItems(document));
}

TableItems removableItems(const model::Document& document, const TableItems& chosen) {
    TableItems out;
    out.blocks = removableBlocks(document, chosen.blocks);

    Needed needed;
    needed.add(document, document.entities());
    for (const auto& block : document.blocks()) {
        if (!has(out.blocks, block->name)) {
            needed.add(document, block->entities);
        }
    }

    out.dimensionStyles = removableStyles(document.dimensionStyles(), chosen.dimensionStyles, needed.dimensionStyles, {});
    out.leaderStyles = removableStyles(document.leaderStyles(), chosen.leaderStyles, needed.leaderStyles, {});
    out.multilineStyles = removableStyles(document.multilineStyles(), chosen.multilineStyles, needed.multilineStyles, "Standard");
    out.tableStyles = removableStyles(document.tableStyles(), chosen.tableStyles, needed.tableStyles, "Standard");
    const auto needTextOf = [&](const auto& styles, const std::vector<std::string>& going) {
        for (const auto& style : styles) {
            if (!has(going, style.name)) {
                needed.textStyles.insert(document.findTextStyle(style.textStyle.name));
            }
        }
    };
    needTextOf(document.dimensionStyles().styles, out.dimensionStyles);
    needTextOf(document.leaderStyles().styles, out.leaderStyles);
    needTextOf(document.tableStyles().styles, out.tableStyles);
    out.textStyles = removableStyles(document.textStyles(), chosen.textStyles, needed.textStyles, "Standard");

    for (const auto& layer : document.layers()) {
        if (has(chosen.layers, layer.id) && layer.id != model::LayerId{1} && layer.id != document.activeLayerId()
            && !needed.layers.contains(layer.id.value) && !model::isReferenceLayer(document, layer.id)) {
            out.layers.push_back(layer.id);
        } else {
            needed.linetypes.insert(layer.linetype.value);
        }
    }
    for (const auto& state : document.layerStates()) {
        for (const auto& layer : state.layers) {
            needed.linetypes.insert(layer.linetype.value);
        }
    }
    for (const auto& style : document.multilineStyles().styles) {
        if (!has(out.multilineStyles, style.name)) {
            std::ranges::for_each(style.elements, [&](const auto& element) { needed.linetypes.insert(element.linetype.value); });
        }
    }
    needed.linetypes.insert(document.lineSettings().linetype.value);
    for (const auto& linetype : document.linetypes()) {
        if (has(chosen.linetypes, linetype.id) && !needed.linetypes.contains(linetype.id.value) && !isInEveryDrawing(linetype)) {
            out.linetypes.push_back(linetype.id);
        }
    }
    return out;
}

std::unique_ptr<Command> removeItems(const model::Document& document, const TableItems& chosen) {
    const auto going = removableItems(document, chosen);
    if (going.count() == 0) {
        return nullptr;
    }
    // Users go before what they use, or the document would put it back.
    auto all = std::make_unique<CompositeCommand>("PURGE");
    if (!going.blocks.empty()) {
        all->add(removeBlocks(document, going.blocks));
    }
    if (!going.dimensionStyles.empty()) {
        all->add(std::make_unique<SetDimensionStylesCommand>(without(document.dimensionStyles(), going.dimensionStyles), "PURGE"));
    }
    if (!going.leaderStyles.empty()) {
        all->add(std::make_unique<SetLeaderStylesCommand>(without(document.leaderStyles(), going.leaderStyles), "PURGE"));
    }
    if (!going.multilineStyles.empty()) {
        all->add(std::make_unique<SetMultilineStylesCommand>(without(document.multilineStyles(), going.multilineStyles), "PURGE"));
    }
    if (!going.tableStyles.empty()) {
        all->add(std::make_unique<SetTableStylesCommand>(without(document.tableStyles(), going.tableStyles), "PURGE"));
    }
    if (!going.textStyles.empty()) {
        all->add(std::make_unique<SetTextStylesCommand>(without(document.textStyles(), going.textStyles), "PURGE"));
    }
    if (!going.layers.empty()) {
        auto layers = document.layers();
        std::erase_if(layers, [&](const auto& layer) { return has(going.layers, layer.id); });
        all->add(std::make_unique<SetLayersCommand>(
            document.layers(), document.activeLayerId(), std::move(layers), document.activeLayerId(), "PURGE"
        ));
    }
    if (!going.linetypes.empty()) {
        auto linetypes = document.linetypes();
        std::erase_if(linetypes, [&](const auto& linetype) { return has(going.linetypes, linetype.id); });
        all->add(std::make_unique<SetLinetypesCommand>(std::move(linetypes)));
    }
    return all;
}

} // namespace pongocad::core::commands
