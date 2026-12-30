#include <pongocad/core/commands/DataCommands.hpp>

#include "ChangeEverywhere.hpp"

#include <pongocad/core/model/Fields.hpp>

#include <algorithm>
#include <utility>

namespace pongocad::core::commands {

namespace {

/// Null when nothing is told, so that such objects are the same as those that never had any data.
model::ObjectDataPtr shared(model::ObjectData data) {
    return data.sets.empty() ? nullptr : std::make_shared<const model::ObjectData>(std::move(data));
}

struct Followed {
    model::ObjectData data{};
    bool loses{false};
};

Followed follow(const model::ObjectData& data, std::span<const EditedDataSet> sets) {
    Followed out;
    for (const auto& [name, values] : data.sets) {
        const auto set = std::ranges::find(sets, std::optional{name}, &EditedDataSet::was);
        if (set == sets.end()) {
            out.loses = out.loses || !values.empty();
            continue;
        }
        auto& now = out.data.sets[set->now.name];
        for (const auto& [field, value] : values) {
            const auto were = std::ranges::find(set->fieldsWere, std::optional{field});
            const auto* its = were != set->fieldsWere.end()
                ? &set->now.fields[static_cast<std::size_t>(were - set->fieldsWere.begin())]
                : nullptr;
            if (auto kept = its != nullptr ? model::dataValueFrom(*its, value) : std::nullopt) {
                now.emplace(its->name, *std::move(kept));
            } else {
                out.loses = true;
            }
        }
    }
    return out;
}

/// Fields of texts go with the new names. Those of what is gone stay and show that it is lost.
/// True when the field changes.
bool rename(geometry::TextField& field, std::span<const EditedDataSet> sets) {
    const auto set = std::ranges::find(sets, std::optional{field.dataSet}, &EditedDataSet::was);
    if (field.value != geometry::TextObjectValue::Data || set == sets.end()) {
        return false;
    }
    const auto before = field;
    field.dataSet = set->now.name;
    if (const auto were = std::ranges::find(set->fieldsWere, std::optional{field.dataField}); were != set->fieldsWere.end()) {
        field.dataField = set->now.fields[static_cast<std::size_t>(were - set->fieldsWere.begin())].name;
    }
    return field != before;
}

} // namespace

SetDataSetsCommand::SetDataSetsCommand(std::vector<model::DataSet> sets) noexcept : newSets_{std::move(sets)} {}

std::string_view SetDataSetsCommand::description() const noexcept {
    return "DATASETS";
}

void SetDataSetsCommand::execute(model::Document& document) {
    previousSets_ = document.dataSets();
    document.setDataSets(newSets_);
}

void SetDataSetsCommand::undo(model::Document& document) {
    document.setDataSets(previousSets_);
}

DataSetsChange changeDataSets(const model::Document& document, std::span<const EditedDataSet> sets) {
    DataSetsChange out;
    auto all = std::make_unique<CompositeCommand>("DATASETS");
    std::vector<model::DataSet> table;
    std::ranges::transform(sets, std::back_inserter(table), &EditedDataSet::now);
    if (table != document.dataSets()) {
        all->add(std::make_unique<SetDataSetsCommand>(std::move(table)));
    }
    auto values = changeEverywhere(document, "DATASETS", [&](const model::Entity& entity) -> std::optional<model::Entity> {
        auto after = entity;
        if (entity.data) {
            auto followed = follow(*entity.data, sets);
            out.losing += followed.loses ? 1 : 0;
            if (followed.data != *entity.data) {
                after.data = shared(std::move(followed.data));
            }
        }
        bool changed = after.data != entity.data;
        if (model::hasDataFields(entity.geometry)) {
            model::changeEachField(after.geometry, [&](geometry::TextField& field) { changed = rename(field, sets) || changed; });
        }
        return changed ? std::optional{std::move(after)} : std::nullopt;
    });
    if (values) {
        all->add(std::move(values));
    }
    if (!all->empty()) {
        out.command = std::move(all);
    }
    return out;
}

std::unique_ptr<Command> changeObjectData(
    const model::Document& document, std::span<const model::EntityId> ids, const std::function<void(model::ObjectData&)>& change
) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        const auto* layer = entity != nullptr ? document.findLayer(entity->layerId) : nullptr;
        if (entity == nullptr || (layer != nullptr && layer->locked)) {
            continue;
        }
        const auto was = entity->data ? *entity->data : model::ObjectData{};
        auto now = was;
        change(now);
        if (now == was) {
            continue;
        }
        before.push_back(*entity);
        after.push_back(*entity);
        after.back().data = shared(std::move(now));
    }
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "PROPERTIES");
}

} // namespace pongocad::core::commands
