#include <microcad/core/commands/BlockAttributes.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/model/Names.hpp>
#include <microcad/core/text/Language.hpp>

#include <algorithm>
#include <ranges>
#include <utility>

namespace microcad::core::commands {

namespace {

using Renames = std::vector<std::pair<std::string, std::string>>;

/// Puts the values under the new tags; true when there were any.
bool renameTags(model::Insert& insert, const Renames& renames) {
    bool changed = false;
    for (auto& value : insert.attributes) {
        const auto it = std::ranges::find_if(renames, [&](const auto& rename) { return model::sameName(rename.first, value.tag); });
        if (it != renames.end()) {
            value.tag = it->second;
            changed = true;
        }
    }
    return changed;
}

bool shows(const model::Entity& entity, const std::string& block) {
    const auto* insert = std::get_if<model::Insert>(&entity.geometry);
    return insert != nullptr && insert->block && model::sameName(insert->block->name, block);
}

/// Inserts in the drawing, with the values under the new tags.
std::unique_ptr<Command> renamedInserts(const model::Document& document, const std::string& block, const Renames& renames) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        if (!shows(entity, block)) {
            continue;
        }
        auto changed = entity;
        if (renameTags(std::get<model::Insert>(changed.geometry), renames)) {
            before.push_back(entity);
            after.push_back(std::move(changed));
        }
    }
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "BATTMAN");
}

/// The same for inserts within other blocks.
std::unique_ptr<Command> renamedInBlocks(const model::Document& document, const std::string& block, const Renames& renames) {
    auto blocks = document.blocks();
    bool any = false;
    for (auto& other : blocks) {
        auto entities = other->entities;
        bool changed = false;
        for (auto& entity : entities) {
            if (shows(entity, block)) {
                changed = renameTags(std::get<model::Insert>(entity.geometry), renames) || changed;
            }
        }
        if (changed) {
            other = model::makeBlock(other->name, other->base, std::move(entities), other->traits);
            any = true;
        }
    }
    return any ? std::make_unique<SetBlocksCommand>(std::move(blocks), "BATTMAN") : nullptr;
}

std::optional<std::string> problemWith(const std::vector<AttributeRow>& rows) {
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (!model::isValidAttributeTag(rows[i].tag)) {
            return text::shown("“%1” cannot be a tag: it has to be one word.", rows[i].tag);
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (model::sameName(rows[i].tag, rows[j].tag)) {
                return text::shown("Two attributes have the tag “%1”.", rows[i].tag);
            }
        }
    }
    return std::nullopt;
}

std::uint64_t placeOf(const model::Entity& entity) {
    return entity.drawKey != 0 ? entity.drawKey : entity.id.value;
}

/// The contents of the block with these attributes.
void putAttributes(model::Document& contents, const std::vector<AttributeRow>& old, const std::vector<AttributeRow>& rows) {
    std::vector<std::uint64_t> places;
    std::vector<model::EntityId> gone;
    for (const auto& row : old) {
        places.push_back(placeOf(*contents.findEntity(row.text)));
        if (std::ranges::find(rows, row.text, &AttributeRow::text) == rows.end()) {
            gone.push_back(row.text);
        }
    }
    std::ranges::sort(places);
    contents.removeEntities(gone);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        auto entity = *contents.findEntity(rows[i].text);
        auto& text = std::get<geometry::Text>(entity.geometry);
        text.setContent(rows[i].tag);
        text.attribute = rows[i].definition;
        entity.drawKey = places[i];
        contents.updateEntity(entity);
    }
}

/// `value` with every `what` replaced; the whole of it when `what` is empty.
std::string replaced(const std::string& value, const std::string& what, const std::string& with) {
    if (what.empty()) {
        return with;
    }
    auto out = value;
    for (auto at = out.find(what); at != std::string::npos; at = out.find(what, at + with.size())) {
        out.replace(at, what.size(), with);
    }
    return out;
}

} // namespace

std::vector<AttributeRow> attributeRows(const model::BlockDefinition& block) {
    std::vector<AttributeRow> out;
    for (const auto& entity : block.entities) {
        const auto* text = std::get_if<geometry::Text>(&entity.geometry);
        if (text != nullptr && text->attribute) {
            out.push_back({entity.id, text->content, *text->attribute});
        }
    }
    return out;
}

std::expected<std::unique_ptr<Command>, std::string> changeAttributes(
    model::Document& document, const std::string& block, const std::vector<AttributeRow>& rows
) {
    if (auto problem = problemWith(rows)) {
        return std::unexpected{std::move(*problem)};
    }
    const auto known = document.findBlock(block);
    if (!known) {
        return std::unexpected{text::shown("There is no block “%1”.", block)};
    }
    const auto old = attributeRows(*known);
    Renames renames;
    for (const auto& row : rows) {
        const auto was = std::ranges::find(old, row.text, &AttributeRow::text);
        if (was == old.end()) {
            return std::unexpected{text::shown("Block “%1” has changed in the meantime.", block)};
        }
        if (was->tag != row.tag) {
            renames.emplace_back(was->tag, row.tag);
        }
    }
    auto contents = blockContents(document, *known);
    putAttributes(contents, old, rows);

    auto change = std::make_unique<CompositeCommand>("BATTMAN");
    auto after = document;
    // Values go first: a block without the old tags would show the defaults.
    if (auto inserts = renamedInserts(document, known->name, renames)) {
        inserts->execute(after);
        change->add(std::move(inserts));
    }
    auto redefined = applyBlockContents(document, contents, known->name);
    if (!redefined) {
        return std::unexpected{std::move(redefined.error())};
    }
    (*redefined)->execute(after);
    change->add(std::move(*redefined));
    if (auto nested = renamedInBlocks(after, known->name, renames)) {
        change->add(std::move(nested));
    }
    return change;
}

ReplacedAttributes replaceAttributes(const model::Document& document, const AttributeReplacement& what) {
    ReplacedAttributes out;
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        const auto* layer = document.findLayer(entity.layerId);
        if (insert == nullptr || !insert->block || (layer != nullptr && layer->locked)
            || (!what.block.empty() && !shows(entity, what.block))
            || (what.among && !std::ranges::contains(*what.among, entity.id))) {
            continue;
        }
        auto changed = entity;
        std::size_t values = 0;
        for (const auto* definition : model::attributesOf(*insert->block)) {
            if (!what.tag.empty() && !model::sameName(definition->content, what.tag)) {
                continue;
            }
            const auto& value = model::attributeValue(*insert, *definition);
            if (auto next = replaced(value, what.find, what.with); next != value) {
                model::setAttributeValue(std::get<model::Insert>(changed.geometry), definition->content, std::move(next));
                ++values;
            }
        }
        if (values > 0) {
            out.values += values;
            before.push_back(entity);
            after.push_back(std::move(changed));
        }
    }
    if (out.values > 0) {
        out.change = std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "ATTEDIT");
    }
    return out;
}

} // namespace microcad::core::commands
