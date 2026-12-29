#include <pongocad/core/commands/Renames.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/References.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace pongocad::core::commands {

namespace {

/// Of tables whose entries are the same when only ASCII case differs.
bool isSame(std::string_view a, std::string_view b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}

template <typename Items>
std::vector<std::string> namesOf(const Items& items) {
    std::vector<std::string> out;
    std::ranges::transform(items, std::back_inserter(out), [](const auto& item) { return item.name; });
    return out;
}

/// Every name of the kind, renamable or not.
std::vector<std::string> allNames(const model::Document& document, NamedKind kind) {
    switch (kind) {
        case NamedKind::Blocks: {
            std::vector<std::string> out;
            std::ranges::transform(document.blocks(), std::back_inserter(out), [](const auto& block) { return block->name; });
            return out;
        }
        case NamedKind::Layers: return namesOf(document.layers());
        case NamedKind::LayerStates: return namesOf(document.layerStates());
        case NamedKind::Layouts: return namesOf(document.layouts());
        case NamedKind::TextStyles: return namesOf(document.textStyles().styles);
        case NamedKind::DimensionStyles: return namesOf(document.dimensionStyles().styles);
        case NamedKind::LeaderStyles: return namesOf(document.leaderStyles().styles);
        case NamedKind::MultilineStyles: return namesOf(document.multilineStyles().styles);
        case NamedKind::TableStyles: return namesOf(document.tableStyles().styles);
        case NamedKind::Ucs: return namesOf(document.ucsState().named);
        case NamedKind::Views: return namesOf(document.namedViews());
        case NamedKind::ScreenParts: return namesOf(document.namedScreenParts());
    }
    return {};
}

template <typename Items>
Items withName(Items items, std::string_view from, const std::string& to) {
    std::ranges::find(items, from, [](const auto& item) { return std::string_view{item.name}; })->name = to;
    return items;
}

template <typename StylesCommand, typename Table>
std::unique_ptr<Command> renameStyle(Table table, std::string_view from, const std::string& to) {
    table.styles = withName(std::move(table.styles), from, to);
    return std::make_unique<StylesCommand>(std::move(table), "RENAME", model::StyleRenames{{std::string{from}, to}});
}

/// Links of this drawing that lead to the place; nullptr when there are none.
std::unique_ptr<Command> redirectLinks(const model::Document& document, std::string_view from, const std::string& to) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        if (entity.hyperlink && entity.hyperlink->address.empty() && entity.hyperlink->place == from) {
            auto link = *entity.hyperlink;
            link.place = to;
            before.push_back(entity);
            after.push_back(entity);
            after.back().hyperlink = std::make_shared<const model::Hyperlink>(std::move(link));
        }
    }
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "RENAME");
}

std::unique_ptr<Command> renamePlace(
    const model::Document& document, std::unique_ptr<Command> place, std::string_view from, const std::string& to
) {
    auto links = redirectLinks(document, from, to);
    if (!links) {
        return place;
    }
    auto all = std::make_unique<CompositeCommand>("RENAME");
    all->add(std::move(place));
    all->add(std::move(links));
    return all;
}

} // namespace

std::vector<std::string> renamableNames(const model::Document& document, NamedKind kind) {
    auto out = allNames(document, kind);
    std::erase_if(out, [&](const std::string& name) {
        switch (kind) {
            case NamedKind::Blocks: return model::isReference(*document.findBlock(name));
            case NamedKind::Layers: return document.findLayerByName(name)->id == model::LayerId{1} || model::isReferenceLayer(document, name);
            case NamedKind::TextStyles:
            case NamedKind::MultilineStyles:
            case NamedKind::TableStyles: return isSame(name, "Standard");
            default: return false;
        }
    });
    return out;
}

std::expected<std::unique_ptr<Command>, NameProblem> rename(
    const model::Document& document, NamedKind kind, std::string_view from, std::string to
) {
    if (!std::ranges::contains(renamableNames(document, kind), from)) {
        return std::unexpected{NameProblem::Unknown};
    }
    if (from == to) {
        return nullptr;
    }
    if (!model::isValidBlockName(to)) {
        return std::unexpected{NameProblem::Invalid};
    }
    if (std::ranges::any_of(allNames(document, kind), [&](const std::string& name) { return name != from && isSame(name, to); })) {
        return std::unexpected{NameProblem::Taken};
    }
    switch (kind) {
        case NamedKind::Blocks: return std::make_unique<RenameBlockCommand>(std::string{from}, std::move(to));
        case NamedKind::Layers: {
            const auto active = document.activeLayerId();
            return std::make_unique<SetLayersCommand>(document.layers(), active, withName(document.layers(), from, to), active, "RENAME");
        }
        case NamedKind::LayerStates: return std::make_unique<SetLayerStatesCommand>(withName(document.layerStates(), from, to));
        case NamedKind::Layouts:
            return renamePlace(document, std::make_unique<SetLayoutsCommand>(withName(document.layouts(), from, to), "RENAME"), from, to);
        case NamedKind::TextStyles: return renameStyle<SetTextStylesCommand>(document.textStyles(), from, to);
        case NamedKind::DimensionStyles: return renameStyle<SetDimensionStylesCommand>(document.dimensionStyles(), from, to);
        case NamedKind::LeaderStyles: return renameStyle<SetLeaderStylesCommand>(document.leaderStyles(), from, to);
        case NamedKind::MultilineStyles: return renameStyle<SetMultilineStylesCommand>(document.multilineStyles(), from, to);
        case NamedKind::TableStyles: return renameStyle<SetTableStylesCommand>(document.tableStyles(), from, to);
        case NamedKind::Ucs: {
            auto state = document.ucsState();
            state.named = withName(std::move(state.named), from, to);
            return std::make_unique<SetUcsCommand>(std::move(state));
        }
        case NamedKind::Views:
            return renamePlace(document, std::make_unique<SetViewsCommand>(withName(document.namedViews(), from, to)), from, to);
        case NamedKind::ScreenParts:
            return std::make_unique<SetNamedScreenPartsCommand>(withName(document.namedScreenParts(), from, to));
    }
    return std::unexpected{NameProblem::Unknown};
}

} // namespace pongocad::core::commands
