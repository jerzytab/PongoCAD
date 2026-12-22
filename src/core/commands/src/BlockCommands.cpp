#include <microcad/core/commands/BlockCommands.hpp>

#include <algorithm>
#include <functional>
#include <utility>

namespace microcad::core::commands {

namespace {

const model::Insert* asInsert(const model::Entity& entity) {
    const auto* insert = std::get_if<model::Insert>(&entity.geometry);
    return insert != nullptr && insert->block ? insert : nullptr;
}

/// The table knows names without ASCII case, so names are compared through it.
model::BlockPtr inTable(const model::Document& document, const model::Insert& insert) {
    return document.findBlock(insert.block->name);
}

std::vector<model::Layer> mergedLayers(const model::Document& drawing, const model::Document& contents) {
    auto layers = contents.layers();
    const auto isTaken = [&](const std::string& name) {
        return std::ranges::any_of(layers, [&](const model::Layer& l) { return l.name == name; });
    };
    for (auto layer : drawing.layers()) {
        if (contents.findLayer(layer.id) != nullptr) {
            continue;
        }
        const auto name = layer.name;
        for (int i = 1; isTaken(layer.name); ++i) {
            layer.name = name + "_" + std::to_string(i);
        }
        layers.push_back(std::move(layer));
    }
    return layers;
}

} // namespace

RenameBlockCommand::RenameBlockCommand(std::string name, std::string newName)
    : name_{std::move(name)}, newName_{std::move(newName)} {}

std::string_view RenameBlockCommand::description() const noexcept {
    return "Zmiana nazwy bloku";
}

void RenameBlockCommand::execute(model::Document& document) {
    done_ = document.renameBlock(name_, newName_);
}

void RenameBlockCommand::undo(model::Document& document) {
    if (done_) {
        document.renameBlock(newName_, name_);
    }
}

SetBlocksCommand::SetBlocksCommand(std::vector<model::BlockPtr> blocks, std::string cmdDescription)
    : newBlocks_{std::move(blocks)}, description_{std::move(cmdDescription)} {}

std::string_view SetBlocksCommand::description() const noexcept {
    return description_;
}

void SetBlocksCommand::execute(model::Document& document) {
    previousBlocks_ = document.blocks();
    document.setBlocks(newBlocks_);
}

void SetBlocksCommand::undo(model::Document& document) {
    document.setBlocks(previousBlocks_);
}

BlockUse blockUse(const model::Document& document, std::string_view name) {
    BlockUse use;
    const auto block = document.findBlock(name);
    if (!block) {
        return use;
    }
    const auto isIt = [&](const model::Entity& entity) {
        const auto* insert = asInsert(entity);
        return insert != nullptr && inTable(document, *insert) == block;
    };
    use.inserts = static_cast<std::size_t>(std::ranges::count_if(document.entities(), isIt));
    use.inBlocks = static_cast<std::size_t>(std::ranges::count_if(document.blocks(), [&](const model::BlockPtr& other) {
        return std::ranges::any_of(other->entities, isIt);
    }));
    return use;
}

std::vector<std::string> unusedBlocks(const model::Document& document) {
    std::vector<model::BlockPtr> used;
    const std::function<void(const std::vector<model::Entity>&)> visit = [&](const auto& entities) {
        for (const auto& entity : entities) {
            const auto* insert = asInsert(entity);
            if (insert == nullptr) {
                continue;
            }
            const auto block = inTable(document, *insert);
            if (block && std::ranges::find(used, block) == used.end()) {
                used.push_back(block);
                visit(block->entities);
            }
        }
    };
    visit(document.entities());
    std::vector<std::string> names;
    for (const auto& block : document.blocks()) {
        if (std::ranges::find(used, block) == used.end()) {
            names.push_back(block->name);
        }
    }
    return names;
}

std::unique_ptr<Command> removeBlocks(const model::Document& document, std::vector<std::string> names) {
    const auto unused = unusedBlocks(document);
    std::erase_if(names, [&](const std::string& name) { return std::ranges::find(unused, name) == unused.end(); });
    // Those inside a block that stays must stay too.
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto& block : document.blocks()) {
            if (std::ranges::find(names, block->name) != names.end()) {
                continue;
            }
            changed = std::erase_if(names, [&](const auto& name) { return model::usesBlock(*block, name); }) > 0 || changed;
        }
    }
    if (names.empty()) {
        return nullptr;
    }
    auto blocks = document.blocks();
    std::erase_if(blocks, [&](const model::BlockPtr& b) { return std::ranges::find(names, b->name) != names.end(); });
    return std::make_unique<SetBlocksCommand>(std::move(blocks), "Usuwanie bloków");
}

model::Document blockContents(const model::Document& drawing, const model::BlockDefinition& block) {
    auto result = drawing;
    result.clearEntities();
    result.setLayouts({});
    auto blocks = result.blocks();
    const auto self = drawing.findBlock(block.name);
    std::erase_if(blocks, [&](const model::BlockPtr& b) { return b == self || model::usesBlock(*b, block.name); });
    result.setBlocks(std::move(blocks));
    auto entities = block.entities;
    for (auto& entity : entities) {
        entity.geometry = model::translateGeometry(entity.geometry, geometry::Vec2{} - block.base);
        entity.space = model::SpaceId::model();
    }
    result.restoreEntities(entities);
    return result;
}

std::expected<std::unique_ptr<Command>, std::string> applyBlockContents(
    model::Document& drawing, const model::Document& contents, const std::string& name
) {
    auto edited = model::makeBlock(name, {}, model::copiesInDrawOrder(contents));
    if (contents.findBlock(name) || !drawing.canDefineBlock(edited)) {
        return std::unexpected{"Blok \"" + name + "\" nie może zawierać samego siebie ani mieć tylu obiektów."};
    }
    for (const auto& linetype : contents.linetypes()) {
        if (drawing.findLinetypeByName(linetype.name) == nullptr) {
            drawing.defineLinetype(linetype.name, linetype.description, linetype.pattern);
        }
    }

    auto change = std::make_unique<CompositeCommand>("Edycja bloku");
    change->add(std::make_unique<SetLayersCommand>(
        drawing.layers(), drawing.activeLayerId(), mergedLayers(drawing, contents), drawing.activeLayerId()
    ));
    if (auto styles = contents.textStyles(); styles.styles != drawing.textStyles().styles) {
        styles.current = std::min(drawing.textStyles().current, styles.styles.size() - 1);
        change->add(std::make_unique<SetTextStylesCommand>(std::move(styles)));
    }
    if (auto styles = contents.dimensionStyles(); styles.styles != drawing.dimensionStyles().styles) {
        styles.current = std::min(drawing.dimensionStyles().current, styles.styles.size() - 1);
        change->add(std::make_unique<SetDimensionStylesCommand>(std::move(styles)));
    }
    if (auto styles = contents.tableStyles(); styles.styles != drawing.tableStyles().styles) {
        styles.current = std::min(drawing.tableStyles().current, styles.styles.size() - 1);
        change->add(std::make_unique<SetTableStylesCommand>(std::move(styles)));
    }
    auto blocks = drawing.blocks();
    const auto put = [&](const model::BlockPtr& block) {
        const auto known = drawing.findBlock(block->name);
        const auto at = std::ranges::find(blocks, known);
        if (known && at != blocks.end()) {
            *at = block;
        } else {
            blocks.push_back(block);
        }
    };
    for (const auto& block : contents.blocks()) {
        put(block);
    }
    put(edited);
    change->add(std::make_unique<SetBlocksCommand>(std::move(blocks)));
    return change;
}

} // namespace microcad::core::commands
