#include <pongocad/core/commands/Images.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/model/Block.hpp>

#include "ChangeEverywhere.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace pongocad::core::commands {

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
            out.push_back({image->file, 0, 0, {}});
            known = out.end() - 1;
        }
        ++((*known).*where);
        known->pages.insert(image->page);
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

namespace {

/// `edit(image)` changes every picture of the file, or gives false to leave it.
template <typename Edit>
std::unique_ptr<Command> changeImages(const model::Document& document, std::string_view file, Edit edit) {
    const auto changed = [&](const model::Entity& entity) -> std::optional<model::Entity> {
        if (imageOf(entity, file) == nullptr) {
            return std::nullopt;
        }
        auto after = entity;
        return edit(std::get<model::RasterImage>(after.geometry)) ? std::optional{std::move(after)} : std::nullopt;
    };
    return changeEverywhere(document, "EXTERNALREFERENCES", changed);
}

} // namespace

std::unique_ptr<Command> setImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile, const std::map<int, PictureSize>& sizes
) {
    return changeImages(document, file, [&](model::RasterImage& image) {
        const auto known = sizes.find(image.page);
        const auto size = known != sizes.end() ? known->second : PictureSize{image.pixelsWide, image.pixelsHigh};
        if (newFile == file && image.pixelsWide == size.wide && image.pixelsHigh == size.high) {
            return false;
        }
        const double was = static_cast<double>(image.pixelsHigh) / image.pixelsWide;
        image.file = newFile;
        image.pixelsWide = size.wide;
        image.pixelsHigh = size.high;
        image.v = image.v * (static_cast<double>(size.high) / size.wide / was);
        return true;
    });
}

std::unique_ptr<Command> renameImageFile(const model::Document& document, std::string_view file, const std::string& newFile) {
    return changeImages(document, file, [&](model::RasterImage& image) {
        image.file = newFile;
        return newFile != file;
    });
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

} // namespace pongocad::core::commands
