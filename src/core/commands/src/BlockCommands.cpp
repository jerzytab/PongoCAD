#include <pongocad/core/commands/BlockCommands.hpp>

#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/References.hpp>

#include <pongocad/core/text/Language.hpp>

#include <algorithm>
#include <functional>
#include <iterator>
#include <utility>

namespace pongocad::core::commands {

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

model::BlockBehavior movedBehavior(model::BlockBehavior behavior, const geometry::Vec2& by) {
    for (auto& parameter : behavior.parameters) {
        parameter.start += by;
        parameter.end += by;
        for (auto& action : parameter.actions) {
            action.frame = {action.frame.min + by, action.frame.max + by};
            for (auto& box : action.spared) {
                box = {box.min + by, box.max + by};
            }
            if (action.base) {
                *action.base += by;
            }
        }
    }
    for (auto& choice : behavior.choices) {
        choice.position += by;
    }
    if (!behavior.looks.empty()) {
        behavior.looks.position += by;
    }
    if (behavior.alignment) {
        behavior.alignment->point += by;
    }
    for (auto& constraint : behavior.constraints) {
        constraint.at += by;
    }
    return behavior;
}

} // namespace

RenameBlockCommand::RenameBlockCommand(std::string name, std::string newName)
    : name_{std::move(name)}, newName_{std::move(newName)} {}

std::string_view RenameBlockCommand::description() const noexcept {
    return "Block renaming";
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
    inserts_ = stretchedInserts(document);
    document.setBlocks(newBlocks_);
}

void SetBlocksCommand::undo(model::Document& document) {
    document.setBlocks(previousBlocks_);
    for (const auto& entity : inserts_) {
        document.updateEntity(entity);
    }
}

std::unique_ptr<Command> describeBlock(const model::Document& document, std::string_view name, std::string words) {
    const auto known = document.findBlock(name);
    if (!known) {
        return nullptr;
    }
    auto traits = known->traits;
    traits.description = std::move(words);
    auto blocks = document.blocks();
    std::ranges::replace(blocks, known, model::makeBlock(known->name, known->base, known->entities, std::move(traits)));
    return std::make_unique<SetBlocksCommand>(std::move(blocks), "BLOCKDESC");
}

SetBlockBehaviorCommand::SetBlockBehaviorCommand(model::BlockBehavior behavior, std::string cmdDescription)
    : other_{std::move(behavior)}, description_{std::move(cmdDescription)} {}

std::string_view SetBlockBehaviorCommand::description() const noexcept {
    return description_;
}

void SetBlockBehaviorCommand::execute(model::Document& document) {
    auto before = document.ties();
    document.setTies(std::exchange(other_, std::move(before)));
}

void SetBlockBehaviorCommand::undo(model::Document& document) {
    execute(document);
}

std::unique_ptr<Command> changeBlock(
    const model::Document& contents, std::vector<model::Entity> objects, model::BlockBehavior behavior, std::string description
) {
    auto change = std::make_unique<CompositeCommand>(description);
    std::vector<model::Entity> before;
    for (const auto& entity : objects) {
        before.push_back(*contents.findEntity(entity.id));
    }
    if (!objects.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(objects), description));
    }
    change->add(std::make_unique<SetBlockBehaviorCommand>(std::move(behavior), std::move(description)));
    return change;
}

std::expected<std::unique_ptr<Command>, std::string> tieBlock(
    const model::Document& contents, model::BlockBehavior behavior, std::vector<model::BlockValue> values,
    std::vector<model::EntityId> steady, std::string description
) {
    const auto find = model::lookupIn(contents);
    model::measureAll(behavior, find);
    auto counted = model::withFormulas(behavior, std::move(values));
    if (!counted) {
        return std::unexpected{model::failureText(counted.error())};
    }
    model::ConstraintRequest request;
    request.values = std::move(counted->values);
    request.nearSteady = contents.blockBehavior() == nullptr;
    request.steady = std::move(steady);
    request.still = model::lockedOf(contents, behavior);
    auto moved = model::solveConstraints(behavior, find, request);
    if (!moved) {
        return std::unexpected{"The objects cannot meet all the constraints and dimensions at once. Nothing has been changed."};
    }
    model::measureAll(behavior, [&](model::EntityId id) -> const model::Entity* {
        const auto it = std::ranges::find(*moved, id, &model::Entity::id);
        return it != moved->end() ? &*it : find(id);
    });
    return changeBlock(contents, std::move(*moved), std::move(behavior), std::move(description));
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
        return !model::isReference(*other) && std::ranges::any_of(other->entities, isIt);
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
                if (!model::isReference(*block)) {
                    visit(block->entities);
                }
            }
        }
    };
    visit(document.entities());
    std::vector<std::string> names;
    for (const auto& block : document.blocks()) {
        if (std::ranges::find(used, block) == used.end() && !model::isReference(*block)) { // EXTERNALREFERENCES removes those
            names.push_back(block->name);
        }
    }
    return names;
}

std::vector<std::string> removableBlocks(const model::Document& document, std::vector<std::string> names) {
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
    return names;
}

std::unique_ptr<Command> removeBlocks(const model::Document& document, std::vector<std::string> names) {
    names = removableBlocks(document, std::move(names));
    if (names.empty()) {
        return nullptr;
    }
    auto blocks = document.blocks();
    std::erase_if(blocks, [&](const model::BlockPtr& b) { return std::ranges::find(names, b->name) != names.end(); });
    return std::make_unique<SetBlocksCommand>(std::move(blocks), "Block deletion");
}

std::vector<model::EntityId> blockableObjects(const model::Document& document, std::span<const model::EntityId> ids) {
    std::vector<model::EntityId> out;
    std::ranges::copy_if(ids, std::back_inserter(out), [&](model::EntityId id) {
        const auto* entity = document.findEntity(id);
        return entity != nullptr && !std::holds_alternative<model::SheetView>(entity->geometry);
    });
    return model::inDrawOrder(document, out);
}

std::expected<std::unique_ptr<Command>, std::string> makeBlockCommand(const model::Document& document, const BlockRequest& request) {
    if (!model::isValidBlockName(request.name)) {
        return std::unexpected{"The name cannot be empty or contain the characters < > / \\ \" : ; ? * | , = `"};
    }
    if (const auto known = document.findBlock(request.name); known && model::isReference(*known)) {
        return std::unexpected{text::shown("“%1” is an underlay from a file. Choose another block name.", request.name)};
    }
    const auto ids = blockableObjects(document, request.objects);
    if (ids.empty()) {
        return std::unexpected{"Select the objects to make the block of."};
    }
    std::vector<model::Entity> entities;
    for (const auto id : ids) {
        entities.push_back(*document.findEntity(id));
    }
    // The objects are drawn for the scale in use, an annotative block holds them as on paper.
    const auto annotation = model::newAnnotation(document, request.traits.annotative);
    if (annotation.isOn()) {
        for (auto& entity : entities) {
            entity.geometry = model::scaleGeometry(entity.geometry, request.base, annotation.shown);
            if (auto* own = model::annotationOf(entity.geometry)) {
                own->shown /= annotation.shown;
            }
        }
    }
    // The block is upright in the UCS it was drawn in, so that inserting it there
    // gives back what is seen.
    const auto turn = document.ucs().angle;
    if (document.ucs().isTurned()) {
        for (auto& entity : entities) {
            entity.geometry = model::rotateGeometry(entity.geometry, request.base, -turn);
        }
    }
    auto traits = request.traits;
    model::CopyMap copyOf;
    for (const auto id : ids) {
        copyOf.emplace(id, id);
    }
    model::tieCopies(traits.behavior, document.ties(), model::lookupIn(document), {&copyOf, 1}, [&](model::EntityId id) -> const model::Entity* {
        const auto it = std::ranges::find(entities, id, &model::Entity::id);
        return it != entities.end() ? &*it : nullptr;
    }, false);
    auto block = model::makeBlock(request.name, request.base, std::move(entities), std::move(traits));
    if (!document.canDefineBlock(block)) {
        return std::unexpected{text::shown("Block “%1” cannot contain itself or have that many objects.", request.name)};
    }
    auto change = std::make_unique<CompositeCommand>("BLOCK");
    change->add(std::make_unique<DefineBlockCommand>(block));
    if (request.afterwards == BlockRequest::Objects::Convert) {
        std::vector<AddEntitiesCommand::NewEntitySpec> insert(1);
        const double scale = annotation.unitsPerMm();
        model::Insert made{std::move(block), request.base, scale, scale, turn};
        made.annotation = annotation;
        insert.front().geometry = std::move(made);
        change->add(std::make_unique<ReplaceEntitiesCommand>(ids, std::move(insert), "BLOCK"));
    } else if (request.afterwards == BlockRequest::Objects::Delete) {
        change->add(std::make_unique<RemoveEntitiesCommand>(ids, "BLOCK"));
    }
    return change;
}

std::unique_ptr<Command> changeBlockLooks(const model::Document& contents, model::BlockLooks looks, std::uint32_t like) {
    auto behavior = contents.blockBehavior() != nullptr ? *contents.blockBehavior() : model::BlockBehavior{};
    const auto known = behavior.looks.bits();
    const auto added = looks.bits() & ~known;
    const auto kept = looks.bits() & known;
    behavior.looks = std::move(looks);
    behavior.changeLooks(kept, added, like);
    auto change = std::make_unique<CompositeCommand>("BVSTATE");
    change->add(std::make_unique<SetBlockBehaviorCommand>(std::move(behavior), "BVSTATE"));
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : contents.entities()) {
        const auto hidden = (entity.hiddenIn & kept) | ((entity.hiddenIn & like) != 0 ? added : 0U);
        if (hidden != entity.hiddenIn) {
            before.push_back(entity);
            after.push_back(entity);
            after.back().hiddenIn = hidden;
        }
    }
    if (!after.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "BVSTATE"));
    }
    return change;
}

std::unique_ptr<Command> showInLooks(
    const model::Document& contents, std::span<const model::EntityId> ids, std::uint32_t looks, bool shown
) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        const auto* entity = contents.findEntity(id);
        if (entity == nullptr) {
            continue;
        }
        const auto hidden = shown ? entity->hiddenIn & ~looks : entity->hiddenIn | looks;
        if (hidden != entity->hiddenIn) {
            before.push_back(*entity);
            after.push_back(*entity);
            after.back().hiddenIn = hidden;
        }
    }
    if (after.empty()) {
        return nullptr;
    }
    return std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), shown ? "BVSHOW" : "BVHIDE");
}

model::Document blockContents(const model::Document& drawing, const model::BlockDefinition& block) {
    auto result = drawing;
    result.clearEntities();
    result.setLayouts({});
    result.setAnnotation({}); // a block is drawn as on paper, or in its own units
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
    result.setBlockBehavior(movedBehavior(block.traits.behavior, geometry::Vec2{} - block.base));
    if (const auto& looks = block.traits.behavior.looks; !looks.empty()) {
        result.setShownLook(looks.all.front().bit);
    }
    return result;
}

std::expected<std::unique_ptr<Command>, std::string> applyBlockContents(
    model::Document& drawing, const model::Document& contents, const std::string& name
) {
    const auto before = drawing.findBlock(name);
    auto traits = before ? before->traits : model::BlockTraits{};
    if (const auto* behavior = contents.blockBehavior()) {
        traits.behavior = *behavior;
    }
    auto edited = model::makeBlock(name, {}, model::copiesInDrawOrder(contents), std::move(traits));
    if (contents.findBlock(name) || !drawing.canDefineBlock(edited)) {
        return std::unexpected{text::shown("Block “%1” cannot contain itself or have that many objects.", name)};
    }
    for (const auto& linetype : contents.linetypes()) {
        if (drawing.findLinetypeByName(linetype.name) == nullptr) {
            drawing.defineLinetype(linetype.name, linetype.description, linetype.pattern);
        }
    }

    auto change = std::make_unique<CompositeCommand>("Block editing");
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
    if (auto styles = contents.leaderStyles(); styles.styles != drawing.leaderStyles().styles) {
        styles.current = std::min(drawing.leaderStyles().current, styles.styles.size() - 1);
        change->add(std::make_unique<SetLeaderStylesCommand>(std::move(styles)));
    }
    if (auto styles = contents.multilineStyles(); styles.styles != drawing.multilineStyles().styles) {
        styles.current = std::min(drawing.multilineStyles().current, styles.styles.size() - 1);
        change->add(std::make_unique<SetMultilineStylesCommand>(std::move(styles)));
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

} // namespace pongocad::core::commands
