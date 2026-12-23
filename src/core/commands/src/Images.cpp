#include <microcad/core/commands/Images.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/commands/References.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace microcad::core::commands {

namespace {

const model::RasterImage* imageOf(const model::Entity& entity, std::string_view file) {
    const auto* image = std::get_if<model::RasterImage>(&entity.geometry);
    return image != nullptr && image->file == file ? image : nullptr;
}

} // namespace

std::unique_ptr<Command> attachImage(const model::Document& document, model::RasterImage image, bool locked) {
    auto change = std::make_unique<CompositeCommand>("IMAGEATTACH");
    auto layer = document.activeLayerId();
    if (locked) {
        if (const auto* known = document.findLayerByName(kUnderlayLayer)) {
            layer = known->id;
        } else {
            auto [layers, id] = layersWithUnderlay(document);
            layer = id;
            change->add(std::make_unique<SetLayersCommand>(
                document.layers(), document.activeLayerId(), std::move(layers), document.activeLayerId()
            ));
        }
    }
    std::vector<AddEntitiesCommand::NewEntitySpec> added(1);
    added.front().geometry = std::move(image);
    added.front().layerId = layer;
    added.front().color = model::ColorRgb::fromByLayer();
    change->add(std::make_unique<AddEntitiesCommand>(std::move(added)));
    return change;
}

std::vector<ImageUse> imageFiles(const model::Document& document) {
    std::vector<ImageUse> out;
    const auto count = [&](const model::Entity& entity, std::size_t ImageUse::*where) {
        const auto* image = std::get_if<model::RasterImage>(&entity.geometry);
        if (image == nullptr) {
            return;
        }
        auto known = std::ranges::find(out, image->file, &ImageUse::file);
        if (known == out.end()) {
            out.push_back({image->file, 0, 0});
            known = out.end() - 1;
        }
        ++((*known).*where);
    };
    for (const auto& entity : document.entities()) {
        count(entity, &ImageUse::images);
    }
    for (const auto& block : document.blocks()) {
        if (!model::isReference(*block)) {
            std::ranges::for_each(block->entities, [&](const auto& entity) { count(entity, &ImageUse::inBlocks); });
        }
    }
    return out;
}

std::unique_ptr<Command> setImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile, int pixelsWide, int pixelsHigh
) {
    const auto changed = [&](const model::Entity& entity) -> std::optional<model::Entity> {
        const auto* image = imageOf(entity, file);
        if (image == nullptr || (newFile == file && image->pixelsWide == pixelsWide && image->pixelsHigh == pixelsHigh)) {
            return std::nullopt;
        }
        auto after = entity;
        auto& its = std::get<model::RasterImage>(after.geometry);
        const double was = static_cast<double>(its.pixelsHigh) / its.pixelsWide;
        its.file = newFile;
        its.pixelsWide = pixelsWide;
        its.pixelsHigh = pixelsHigh;
        its.v = its.v * (static_cast<double>(pixelsHigh) / pixelsWide / was);
        return after;
    };
    auto change = std::make_unique<CompositeCommand>("EXTERNALREFERENCES");
    bool any = false;
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        if (auto its = changed(entity)) {
            before.push_back(entity);
            after.push_back(std::move(*its));
        }
    }
    if (!after.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "EXTERNALREFERENCES"));
        any = true;
    }
    auto blocks = document.blocks();
    bool inBlocks = false;
    for (auto& block : blocks) {
        if (model::isReference(*block)) {
            continue;
        }
        auto entities = block->entities;
        bool its = false;
        for (auto& entity : entities) {
            if (auto other = changed(entity)) {
                entity = std::move(*other);
                its = true;
            }
        }
        if (its) {
            block = model::makeBlock(block->name, block->base, std::move(entities), block->traits);
            inBlocks = true;
        }
    }
    if (inBlocks) {
        change->add(std::make_unique<SetBlocksCommand>(std::move(blocks)));
        any = true;
    }
    return any ? std::move(change) : nullptr;
}

std::unique_ptr<Command> detachImage(const model::Document& document, std::string_view file) {
    std::vector<model::EntityId> ids;
    for (const auto& entity : document.entities()) {
        if (imageOf(entity, file) != nullptr) {
            ids.push_back(entity.id);
        }
    }
    return ids.empty() ? nullptr : std::make_unique<RemoveEntitiesCommand>(std::move(ids));
}

} // namespace microcad::core::commands
