#include <microcad/core/model/References.hpp>

#include <microcad/core/model/DrawOrder.hpp>

#include <microcad/core/text/Language.hpp>

#include <microcad/core/model/Names.hpp>

#include <algorithm>
#include <map>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::core::model {

namespace {

constexpr LayerId kLayerZero{1};
constexpr std::string_view kOwn = "$0$"; ///< in names that no longer depend on a file

/// Gives objects of one drawing the layers and line types of another.
class Importer {
public:
    Importer(const Document& from, Document& to, std::string name) : from_{from}, to_{to}, name_{std::move(name)} {}

    void match(Entity& entity) {
        entity.layerId = layer(entity.layerId);
        entity.linetype = linetype(entity.linetype);
        if (auto* line = std::get_if<Multiline>(&entity.geometry)) {
            for (auto& element : line->style.elements) {
                element.linetype = linetype(element.linetype);
            }
        }
        if (auto* insert = std::get_if<Insert>(&entity.geometry); insert != nullptr && insert->block) {
            insert->block = withValuesOf(block(definitionOf(insert->block)), *insert->block);
        }
    }

private:
    LayerId layer(LayerId id) {
        const auto* own = from_.findLayer(id);
        if (own == nullptr || id == kLayerZero) {
            return kLayerZero;
        }
        if (const auto known = layers_.find(id.value); known != layers_.end()) {
            return known->second;
        }
        const auto name = name_ + '|' + own->name;
        LayerId result;
        if (const auto* same = to_.findLayerByName(name)) {
            result = same->id; // as the user left it
        } else {
            result = to_.addLayer(name, own->color);
            auto added = *own;
            added.id = result;
            added.name = to_.findLayer(result)->name;
            added.linetype = linetype(own->linetype);
            to_.updateLayer(added);
        }
        layers_.emplace(id.value, result);
        return result;
    }

    LinetypeId linetype(LinetypeId id) {
        const auto* own = from_.findLinetype(id);
        if (own == nullptr) {
            return id; // "ByLayer" and "ByBlock"
        }
        if (const auto known = linetypes_.find(id.value); known != linetypes_.end()) {
            return known->second;
        }
        const auto* same = to_.findLinetypeByName(own->name);
        const bool plain = same != nullptr && same->pattern.dashes == own->pattern.dashes
            && same->pattern.marks.empty() && own->pattern.marks.empty();
        const auto result = plain
            ? same->id
            : to_.defineLinetype(name_ + std::string{kOwn} + own->name, own->description, own->pattern);
        linetypes_.emplace(id.value, result);
        return result;
    }

    BlockPtr block(const BlockPtr& own) {
        if (const auto known = blocks_.find(own.get()); known != blocks_.end()) {
            return known->second;
        }
        auto entities = own->entities;
        std::ranges::for_each(entities, [&](Entity& entity) { match(entity); });
        auto result = makeBlock(own->name, own->base, std::move(entities), own->traits);
        blocks_.emplace(own.get(), result);
        return result;
    }

    const Document& from_;
    Document& to_;
    std::string name_;
    std::map<std::uint64_t, LayerId> layers_{};
    std::map<decltype(LinetypeId::value), LinetypeId> linetypes_{};
    std::map<const BlockDefinition*, BlockPtr> blocks_{};
};

BlockTraits traitsOf(const Document& host, const std::string& name, const std::string& file) {
    const auto before = host.findBlock(name);
    auto traits = before ? before->traits : BlockTraits{};
    traits.file = file;
    traits.fileMissing = false;
    traits.explodable = false;
    return traits;
}

/// Makes one reference, with what it has inside, a block like any other.
class Binder {
public:
    Binder(const Document& document, std::string prefix) : document_{document}, prefix_{std::move(prefix)} {}

    BlockPtr bound(const BlockDefinition& block, std::string name) {
        auto entities = block.entities;
        for (auto& entity : entities) {
            if (auto* insert = std::get_if<Insert>(&entity.geometry); insert != nullptr && insert->block) {
                const auto own = definitionOf(insert->block);
                auto& known = blocks_[own.get()];
                if (!known) {
                    known = bound(*own, prefix_ + own->name);
                }
                insert->block = withValuesOf(known, *insert->block);
            } else if (auto* text = std::get_if<geometry::Text>(&entity.geometry)) {
                textStyle(text->style);
            } else if (auto* dimension = std::get_if<geometry::Dimension>(&entity.geometry)) {
                dimensionStyle(dimension->style);
            } else if (auto* leader = std::get_if<geometry::Leader>(&entity.geometry)) {
                textStyle(leader->style.textStyle);
                rename(leader->style, document_.findLeaderStyle(leader->style.name));
            } else if (auto* table = std::get_if<geometry::Table>(&entity.geometry)) {
                textStyle(table->style.textStyle);
                rename(table->style, document_.findTableStyle(table->style.name));
            } else if (auto* line = std::get_if<Multiline>(&entity.geometry)) {
                rename(line->style, document_.findMultilineStyle(line->style.name));
            }
        }
        auto traits = block.traits;
        if (isReference(block)) {
            traits = {};
        }
        return makeBlock(std::move(name), block.base, std::move(entities), std::move(traits));
    }

private:
    /// A style of the drawing with that name would win otherwise.
    template <typename Style>
    void rename(Style& style, const Style* known) const {
        if (known != nullptr && *known != style) {
            style.name = prefix_ + style.name;
        }
    }
    void textStyle(geometry::TextStyle& style) const { rename(style, document_.findTextStyle(style.name)); }
    void dimensionStyle(geometry::DimensionStyle& style) const {
        textStyle(style.textStyle);
        rename(style, document_.findDimensionStyle(style.name));
    }

    const Document& document_;
    std::string prefix_;
    std::map<const BlockDefinition*, BlockPtr> blocks_{};
};

/// AutoCAD opens only its own files.
bool isOpenedElsewhere(const BlockDefinition& reference) {
    const auto& file = reference.traits.file;
    return file.size() > 4 && sameName(std::string_view{file}.substr(file.size() - 4), ".dwg");
}

/// "mapa|DROGI" with `own` in place of "|".
std::string ownName(std::string layer, std::string_view own) {
    for (auto at = layer.find('|'); at != std::string::npos; at = layer.find('|')) {
        layer.replace(at, 1, own);
    }
    return layer;
}

/// "$0$", or with the next number when names of the drawing already begin so.
std::string freeOwn(const Document& document, const std::string& name) {
    const auto taken = [](const std::string& prefix) {
        return [&prefix](const std::string& other) {
            return other.size() >= prefix.size() && sameName(std::string_view{other}.substr(0, prefix.size()), prefix);
        };
    };
    for (int i = 0;; ++i) {
        auto own = '$' + std::to_string(i) + '$';
        const auto prefix = name + own;
        if (std::ranges::none_of(document.layers(), taken(prefix), &Layer::name)
            && std::ranges::none_of(document.blocks(), taken(prefix), [](const BlockPtr& block) { return block->name; })) {
            return own;
        }
    }
}

} // namespace

bool isReferenceLayer(const Document& document, std::string_view layerName) noexcept {
    const auto bar = layerName.find('|');
    if (bar == std::string_view::npos) {
        return false;
    }
    const auto block = document.findBlock(layerName.substr(0, bar));
    return block && isReference(*block);
}

bool isReferenceLayer(const Document& document, LayerId id) noexcept {
    const auto* layer = document.findLayer(id);
    return layer != nullptr && isReferenceLayer(document, layer->name);
}

bool putReference(Document& host, const Document& source, const std::string& name, const std::string& file) {
    std::vector<Entity> contents;
    std::size_t parts = 0;
    for (const auto* entity : entitiesInDrawOrder(source)) {
        const auto* text = std::get_if<geometry::Text>(&entity->geometry);
        if (entity->space.isModel() && !std::holds_alternative<SheetView>(entity->geometry)
            && (text == nullptr || !text->attribute)) {
            const auto* insert = std::get_if<Insert>(&entity->geometry);
            parts += insert != nullptr && insert->block ? insert->block->partCount : 1;
            contents.push_back(*entity);
        }
    }
    BlockDefinition size;
    size.partCount = parts;
    if (size.isTooLarge()) {
        return false; // before the layers are there
    }
    Importer importer{source, host, name};
    std::ranges::for_each(contents, [&](Entity& entity) { importer.match(entity); });
    auto traits = traitsOf(host, name, file);
    traits.insertUnit = source.units().insertUnit;
    return host.defineBlock(makeBlock(name, {}, std::move(contents), std::move(traits)));
}

void putMissingReference(Document& host, const std::string& name, const std::string& file) {
    Entity entity;
    geometry::Text text;
    text.height = 2.5;
    text.setContent(std::string{core::text::shown("Missing underlay file: ")} + file);
    entity.geometry = std::move(text);
    entity.layerId = kLayerZero;
    auto traits = traitsOf(host, name, file);
    traits.fileMissing = true;
    host.defineBlock(makeBlock(name, {}, {entity}, std::move(traits)));
}

std::optional<OwnReference> withOwnReference(const Document& document, std::string_view name) {
    const auto reference = document.findBlock(name);
    if (!reference || !isReference(*reference) || reference->traits.fileMissing) {
        return std::nullopt;
    }
    const auto own = freeOwn(document, reference->name);
    OwnReference out{document.layers(), document.blocks()};
    for (auto& layer : out.layers) {
        if (document.findBlock(layer.name.substr(0, layer.name.find('|'))) == reference && layer.name.contains('|')) {
            layer.name = ownName(std::move(layer.name), own);
        }
    }
    std::ranges::replace(out.blocks, reference, Binder{document, reference->name + own}.bound(*reference, reference->name));
    return out;
}

std::optional<Document> withOwnReferences(const Document& document) {
    auto blocks = document.blocks();
    if (std::ranges::none_of(blocks, [](const BlockPtr& block) { return isReference(*block); })) {
        return std::nullopt;
    }
    auto out = document;
    auto layers = document.layers();
    for (auto& layer : layers) {
        if (const auto of = document.findBlock(layer.name.substr(0, layer.name.find('|')));
            isReferenceLayer(document, layer.name) && !isOpenedElsewhere(*of)) {
            layer.name = ownName(std::move(layer.name), kOwn);
        }
    }
    out.setLayers(std::move(layers), document.activeLayerId());
    for (auto& block : blocks) {
        if (isReference(*block) && isOpenedElsewhere(*block)) {
            block = makeBlock(block->name, block->base, {}, block->traits);
        } else if (isReference(*block)) {
            const auto name = block->name;
            block = Binder{document, name + std::string{kOwn}}.bound(*block, name);
        }
    }
    out.setBlocks(std::move(blocks));
    return out;
}

} // namespace microcad::core::model
