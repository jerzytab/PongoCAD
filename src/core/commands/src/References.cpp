#include <microcad/core/commands/References.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/model/DrawOrder.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <ranges>
#include <utility>

namespace microcad::core::commands {

std::pair<std::vector<model::Layer>, model::LayerId> layersWithUnderlay(const model::Document& document) {
    auto with = document;
    const auto id = with.addLayer(std::string{kUnderlayLayer}, model::ColorRgb{255, 255, 255, false});
    auto added = *with.findLayer(id);
    added.locked = true;
    with.updateLayer(added);
    return {with.layers(), id};
}

SetReferenceCommand::SetReferenceCommand(
    std::string name, std::string file, std::shared_ptr<const model::Document> source, std::string cmdDescription
)
    : name_{std::move(name)}, file_{std::move(file)}, source_{std::move(source)}, description_{std::move(cmdDescription)} {}

std::string_view SetReferenceCommand::description() const noexcept {
    return description_;
}

void SetReferenceCommand::apply(model::Document& document, const Tables& tables) const {
    document.setLayers(tables.layers, document.activeLayerId());
    document.setBlocks(tables.blocks);
}

void SetReferenceCommand::execute(model::Document& document) {
    if (!source_) {
        apply(document, after_);
        return;
    }
    before_ = {document.layers(), document.blocks()};
    model::putReference(document, *source_, name_, file_);
    after_ = {document.layers(), document.blocks()};
    source_.reset();
}

void SetReferenceCommand::undo(model::Document& document) {
    apply(document, before_);
}

AttachReferenceCommand::AttachReferenceCommand(
    std::string name, std::string file, std::shared_ptr<const model::Document> source, const ReferencePlace& place
)
    : place_{place}, name_{name} {
    steps_.push_back(std::make_unique<SetReferenceCommand>(std::move(name), std::move(file), std::move(source)));
}

std::string_view AttachReferenceCommand::description() const noexcept {
    return "XATTACH";
}

void AttachReferenceCommand::execute(model::Document& document) {
    if (complete_) {
        std::ranges::for_each(steps_, [&](const auto& step) { step->execute(document); });
        return;
    }
    complete_ = true;
    const auto run = [&](std::unique_ptr<Command> step) {
        step->execute(document);
        steps_.push_back(std::move(step));
    };
    steps_.front()->execute(document);
    const auto block = document.findBlock(name_);
    if (!block) {
        return;
    }
    auto layer = document.activeLayerId();
    if (place_.locked) {
        if (const auto* known = document.findLayerByName(kUnderlayLayer)) {
            layer = known->id;
        } else {
            auto [layers, id] = layersWithUnderlay(document);
            layer = id;
            run(std::make_unique<SetLayersCommand>(document.layers(), document.activeLayerId(), std::move(layers), document.activeLayerId()));
        }
    }
    std::vector<AddEntitiesCommand::NewEntitySpec> insert(1);
    insert.front().geometry = model::Insert{block, place_.position, place_.scale, place_.scale, place_.rotation};
    insert.front().layerId = layer;
    insert.front().color = model::ColorRgb::fromByLayer();
    run(std::make_unique<AddEntitiesCommand>(std::move(insert)));
    const std::array ids{document.entities().back().id};
    run(std::make_unique<SetDrawOrderCommand>(model::placesAfterMove(document, ids, model::DrawMove::Back)));
}

void AttachReferenceCommand::undo(model::Document& document) {
    for (const auto& step : std::views::reverse(steps_)) {
        step->undo(document);
    }
}

std::unique_ptr<Command> detachReference(const model::Document& document, std::string_view name) {
    const auto block = document.findBlock(name);
    if (!block || !model::isReference(*block) || blockUse(document, name).inBlocks > 0) {
        return nullptr;
    }
    auto change = std::make_unique<CompositeCommand>("EXTERNALREFERENCES");
    std::vector<model::EntityId> inserts;
    for (const auto& entity : document.entities()) {
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        if (insert != nullptr && insert->block == block) {
            inserts.push_back(entity.id);
        }
    }
    auto after = document;
    after.removeEntities(inserts);
    auto blocks = document.blocks();
    std::erase(blocks, block);
    after.setBlocks(blocks);
    auto layers = document.layers();
    const auto prefix = block->name + '|';
    std::erase_if(layers, [&](const model::Layer& layer) {
        return layer.name.starts_with(prefix) && after.canRemoveLayer(layer.id);
    });
    if (!inserts.empty()) {
        change->add(std::make_unique<RemoveEntitiesCommand>(std::move(inserts)));
    }
    change->add(std::make_unique<SetBlocksCommand>(std::move(blocks)));
    change->add(std::make_unique<SetLayersCommand>(document.layers(), document.activeLayerId(), std::move(layers), document.activeLayerId()));
    return change;
}

std::unique_ptr<Command> bindReference(const model::Document& document, std::string_view name) {
    auto own = model::withOwnReference(document, name);
    if (!own) {
        return nullptr;
    }
    auto change = std::make_unique<CompositeCommand>("XBIND");
    change->add(std::make_unique<SetLayersCommand>(document.layers(), document.activeLayerId(), std::move(own->layers), document.activeLayerId()));
    change->add(std::make_unique<SetBlocksCommand>(std::move(own->blocks)));
    return change;
}

std::string freeReferenceName(const model::Document& document, std::string_view wanted) {
    std::string base{wanted};
    std::ranges::replace_if(base, [](char c) { return std::string_view{"<>/\\\":;?*|,=`"}.contains(c); }, '_');
    if (base.empty()) {
        base = "Podkład";
    }
    auto name = base;
    for (int i = 2; document.findBlock(name); ++i) {
        name = std::format("{} {}", base, i);
    }
    return name;
}

} // namespace microcad::core::commands
