#include "LispDrawing.hpp"

#include "LispRecords.hpp"
#include "SpokenCommands.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/CurveParameters.hpp>
#include <pongocad/core/model/Lasso.hpp>
#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/Names.hpp>
#include <pongocad/io/dxf/AciColors.hpp>
#include <pongocad/io/dxf/DxfText.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
namespace commands = core::commands;
using lisp::ObjectName;
using lisp::Record;
using Made = lisp::Drawing::Made;

namespace {

std::string kindOf(const Record& record) {
    const auto* group = lisp::groupOf(record, 0);
    const auto* kind = group != nullptr ? std::get_if<std::string>(&group->value) : nullptr;
    return kind != nullptr ? QString::fromStdString(*kind).toUpper().toStdString() : std::string{};
}
std::string textIn(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    const auto* text = group != nullptr ? std::get_if<std::string>(&group->value) : nullptr;
    return text != nullptr ? *text : std::string{};
}
int flagsIn(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    const auto* whole = group != nullptr ? std::get_if<std::int32_t>(&group->value) : nullptr;
    return whole != nullptr ? *whole : 0;
}
double realIn(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    const auto* real = group != nullptr ? std::get_if<double>(&group->value) : nullptr;
    return real != nullptr ? *real : static_cast<double>(flagsIn(record, code));
}
geo::Vec2 placeIn(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    const auto* at = group != nullptr ? std::get_if<lisp::Point>(&group->value) : nullptr;
    return at != nullptr ? geo::Vec2{(*at)[0], (*at)[1]} : geo::Vec2{};
}

std::size_t attributeCount(const model::Entity& entity) {
    const auto* insert = std::get_if<model::Insert>(&entity.geometry);
    return insert != nullptr && insert->block != nullptr ? model::attributesOf(*insert->block).size() : 0;
}

/// The names that programs know the object by, at their usual places.
Record withNames(Record record, const ObjectName& name, bool handle) {
    record.insert(record.begin(), {-1, name});
    if (handle && record.size() > 1) {
        record.insert(record.begin() + 2, {5, QString::number(name.id, 16).toUpper().toStdString()});
    }
    return record;
}

} // namespace

void LispDrawing::execute(std::unique_ptr<commands::Command> command) { undo_.executeAndPush(std::move(command), document_); }

void LispDrawing::forget() {
    erased_.clear();
    blocks_.clear();
    dropUnfinished();
}
void LispDrawing::dropUnfinished() {
    open_.reset();
    openBlock_.reset();
}

bool LispDrawing::isLocked(const model::Entity& entity) const {
    const auto* layer = document_.findLayer(entity.layerId);
    return layer != nullptr && layer->locked;
}

model::BlockPtr LispDrawing::blockOf(const ObjectName& object) const {
    const std::size_t place = object.where >= ObjectName::kBlocks ? object.where - ObjectName::kBlocks : blocks_.size();
    return place < blocks_.size() ? document_.findBlock(blocks_[place]) : nullptr;
}
std::uint32_t LispDrawing::placeOf(const std::string& block) {
    auto at = std::ranges::find(blocks_, block);
    if (at == blocks_.end()) {
        at = blocks_.insert(blocks_.end(), block);
    }
    return ObjectName::kBlocks + static_cast<std::uint32_t>(at - blocks_.begin());
}

// Reading

std::optional<Record> LispDrawing::record(const ObjectName& object) {
    if (object.where == ObjectName::kLayers) {
        const auto* layer = document_.findLayer(model::LayerId{object.id});
        return layer != nullptr ? std::optional{withNames(recordOf(document_, *layer), object, false)} : std::nullopt;
    }
    if (object.where >= ObjectName::kBlocks) {
        const auto block = blockOf(object);
        if (block == nullptr) {
            return std::nullopt;
        }
        if (object.id == 0) {
            const auto out = entry(lisp::Table::Blocks, block->name);
            return out ? std::optional{withNames(*out, object, false)} : std::nullopt;
        }
        const auto at = std::ranges::find(block->entities, model::EntityId{object.id}, &model::Entity::id);
        return at != block->entities.end() ? std::optional{withNames(recordOf(document_, *at), object, false)} : std::nullopt;
    }
    const auto* entity = document_.findEntity(model::EntityId{object.id});
    if (entity == nullptr) {
        return std::nullopt;
    }
    if (object.part == 0) {
        return withNames(recordOf(document_, *entity), object, true);
    }
    const auto texts = model::attributeTextsOf(*entity);
    if (object.part <= texts.size()) {
        const auto tags = model::attributesOf(*std::get<model::Insert>(entity->geometry).block);
        const std::size_t index = object.part - 1;
        return withNames(attributeRecord(document_, texts[index], index < tags.size() ? tags[index]->content : std::string{}), object, false);
    }
    const auto* layer = document_.findLayer(entity->layerId);
    return Record{{-1, object}, {0, std::string{"SEQEND"}}, {8, layer != nullptr ? layer->name : std::string{"0"}}, {-2, ObjectName{.id = object.id}}};
}

std::optional<ObjectName> LispDrawing::next(const std::optional<ObjectName>& object) {
    if (object && object->where >= ObjectName::kBlocks) {
        const auto block = blockOf(*object);
        if (block == nullptr) {
            return std::nullopt;
        }
        const auto at = std::ranges::find_if(block->entities, [&](const auto& entity) { return entity.id.value > object->id; });
        return at != block->entities.end() ? std::optional{ObjectName{.id = at->id.value, .where = object->where}} : std::nullopt;
    }
    if (object && object->where != 0) {
        return std::nullopt;
    }
    const auto& entities = document_.entities();
    auto at = entities.begin();
    if (object) {
        const auto* entity = document_.findEntity(model::EntityId{object->id});
        if (entity == nullptr) {
            return std::nullopt;
        }
        if (const auto count = attributeCount(*entity); count > 0 && object->part <= count) {
            return ObjectName{.id = object->id, .part = object->part + 1};
        }
        at = std::ranges::upper_bound(entities, model::EntityId{object->id}, {}, &model::Entity::id);
    }
    return at != entities.end() ? std::optional{ObjectName{.id = at->id.value}} : std::nullopt;
}

std::optional<ObjectName> LispDrawing::withHandle(const std::string& handle) {
    bool good = false;
    const auto id = QString::fromStdString(handle).toULongLong(&good, 16);
    return good && document_.findEntity(model::EntityId{id}) != nullptr ? std::optional{ObjectName{.id = id}} : std::nullopt;
}

std::vector<std::string> LispDrawing::namesIn(lisp::Table table) { return tableNames(document_, table); }

std::optional<Record> LispDrawing::entry(lisp::Table table, const std::string& name) {
    auto out = tableEntry(document_, table, name);
    if (out && table == lisp::Table::Blocks) {
        for (auto& group : *out) {
            if (auto* first = std::get_if<ObjectName>(&group.value)) {
                first->where = placeOf(document_.findBlock(name)->name);
            }
        }
    }
    return out;
}

std::optional<ObjectName> LispDrawing::entryObject(lisp::Table table, const std::string& name) {
    if (table == lisp::Table::Layers) {
        const auto* layer = layerNamed(document_, name);
        return layer != nullptr ? std::optional{ObjectName{.id = layer->id.value, .where = ObjectName::kLayers}} : std::nullopt;
    }
    const auto block = table == lisp::Table::Blocks ? document_.findBlock(name) : nullptr;
    return block != nullptr ? std::optional{ObjectName{.where = placeOf(block->name)}} : std::nullopt;
}

std::optional<lisp::PointedPart> LispDrawing::partAt(const ObjectName& object, const lisp::Point& at) {
    const auto* entity = document_.findEntity(model::EntityId{object.id});
    const auto* insert = entity != nullptr ? std::get_if<model::Insert>(&entity->geometry) : nullptr;
    if (insert == nullptr || insert->block == nullptr) {
        return std::nullopt;
    }
    const auto point = document_.ucs().toWorld({at[0], at[1]});
    const auto texts = model::attributeTextsOf(*entity);
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const auto& text = std::get<geo::Text>(texts[i].geometry);
        if (!text.content.empty() && text.distanceToPoint(point) <= 0.0) {
            return lisp::PointedPart{.part = {.id = object.id, .part = static_cast<std::uint32_t>(i) + 1}, .attribute = true};
        }
    }
    const auto inside = insert->toBlock(point);
    const model::Entity* nearest = nullptr;
    double least = std::numeric_limits<double>::max();
    for (const auto& one : insert->block->entities) {
        const auto* text = std::get_if<geo::Text>(&one.geometry);
        const double distance = text != nullptr && text->attribute ? least : one.distanceToPoint(inside);
        if (distance < least) {
            least = distance;
            nearest = &one;
        }
    }
    if (nearest == nullptr) {
        return std::nullopt;
    }
    const auto origin = insert->toDrawing({});
    const auto x = insert->toDrawing({1.0, 0.0}) - origin;
    const auto y = insert->toDrawing({0.0, 1.0}) - origin;
    return lisp::PointedPart{
        .part = {.id = nearest->id.value, .where = placeOf(insert->blockName())},
        .matrix = {lisp::Point{x.x, x.y, 0.0}, lisp::Point{y.x, y.y, 0.0}, lisp::Point{0.0, 0.0, 1.0}, lisp::Point{origin.x, origin.y, 0.0}},
    };
}

lisp::CurveAnswer LispDrawing::curve(const lisp::CurveQuestion& question) {
    using What = lisp::CurveQuestion::What;
    const auto block = blockOf(question.object);
    const model::Entity* entity = nullptr;
    if (question.object.where == 0 && question.object.part == 0) {
        entity = document_.findEntity(model::EntityId{question.object.id});
    } else if (block != nullptr) {
        const auto at = std::ranges::find(block->entities, model::EntityId{question.object.id}, &model::Entity::id);
        entity = at != block->entities.end() ? &*at : nullptr;
    }
    const auto curve = entity != nullptr ? model::ParametricCurve::of(entity->geometry) : std::nullopt;
    if (!curve) {
        return {};
    }
    const auto pointAt = [&](std::optional<double> param) -> lisp::CurveAnswer {
        if (!param || !curve->has(*param)) {
            return {};
        }
        const auto point = curve->pointAt(std::clamp(*param, curve->first(), curve->last()));
        return lisp::Point{point.x, point.y, 0.0};
    };
    const geo::Vec2 point{question.point[0], question.point[1]};
    const auto paramOf = [&]() -> std::optional<double> {
        const double param = curve->paramNearest(point);
        const double reach = 1e-6 * std::max({1.0, std::abs(point.x), std::abs(point.y)});
        return geo::areClose(curve->pointAt(param), point, reach) ? std::optional{param} : std::nullopt;
    };
    switch (question.what) {
        case What::StartParam: return curve->first();
        case What::EndParam: return curve->last();
        case What::StartPoint: return pointAt(curve->first());
        case What::EndPoint: return pointAt(curve->last());
        case What::Area: {
            const auto area = model::measureArea(entity->geometry);
            return area ? area->area : 0.0;
        }
        case What::IsClosed: return curve->isClosed();
        case What::PointAtParam: return pointAt(question.number);
        case What::PointAtDistance: return pointAt(curve->paramAtLength(question.number));
        case What::ParamAtDistance: {
            const auto param = curve->paramAtLength(question.number);
            return param ? lisp::CurveAnswer{*param} : lisp::CurveAnswer{};
        }
        case What::DistanceAtParam: return curve->has(question.number) ? lisp::CurveAnswer{curve->lengthTo(question.number)} : lisp::CurveAnswer{};
        case What::FirstDerivative: {
            if (!curve->has(question.number)) {
                return {};
            }
            const auto along = curve->derivativeAt(std::clamp(question.number, curve->first(), curve->last()));
            return lisp::Point{along.x, along.y, 0.0};
        }
        case What::ParamAtPoint: {
            const auto param = paramOf();
            return param ? lisp::CurveAnswer{*param} : lisp::CurveAnswer{};
        }
        case What::DistanceAtPoint: {
            const auto param = paramOf();
            return param ? lisp::CurveAnswer{curve->lengthTo(*param)} : lisp::CurveAnswer{};
        }
        case What::ClosestPoint: return pointAt(curve->paramNearest(point));
    }
    return {};
}

std::optional<std::array<lisp::Point, 2>> LispDrawing::textBox(const Record& record) {
    Record upright;
    std::ranges::copy_if(record, std::back_inserter(upright), [](const auto& group) {
        return group.code == 0 || group.code == 1 || group.code == 7 || group.code == 40 || group.code == 41 || group.code == 51;
    });
    if (kindOf(upright).empty()) {
        upright.push_back({0, std::string{"TEXT"}});
    }
    upright.push_back({10, lisp::Point{}});
    if (lisp::groupOf(upright, 40) == nullptr) {
        upright.push_back({40, canvas_.toolSettings().textHeight});
    }
    const auto made = objectFrom(document_, upright);
    const auto* text = made && *made ? std::get_if<geo::Text>(&(*made)->geometry) : nullptr;
    if (text == nullptr) {
        return std::nullopt;
    }
    const auto box = text->boundingBox();
    return std::array{lisp::Point{box.min.x, box.min.y, 0.0}, lisp::Point{box.max.x, box.max.y, 0.0}};
}

// Changing

std::expected<bool, std::string> LispDrawing::change(const Record& record) {
    const auto* group = lisp::groupOf(record, -1);
    const auto* name = group != nullptr ? std::get_if<ObjectName>(&group->value) : nullptr;
    if (name == nullptr) {
        return false;
    }
    if (name->where == ObjectName::kLayers) {
        return changeLayer(*name, record);
    }
    if (name->where != 0) {
        return std::unexpected{tl("PongoCAD cannot change the objects inside of a block by (entmod).").toStdString()};
    }
    if (name->part != 0) {
        return changeAttribute(*name, record);
    }
    const auto* entity = document_.findEntity(model::EntityId{name->id});
    if (entity == nullptr || isLocked(*entity)) {
        return false;
    }
    auto after = *entity;
    const auto good = applyRecord(document_, record, after);
    if (good && *good) {
        execute(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*entity}, std::vector{std::move(after)}, "ENTMOD"));
    }
    return good;
}

std::expected<bool, std::string> LispDrawing::changeLayer(const ObjectName& name, const Record& record) {
    auto layers = document_.layers();
    const auto at = std::ranges::find(layers, model::LayerId{name.id}, &model::Layer::id);
    if (at == layers.end()) {
        return false;
    }
    const auto good = applyRecord(document_, record, *at);
    if (!good || !*good) {
        return good;
    }
    if (const auto wanted = textIn(record, 2); !wanted.empty() && wanted != at->name) {
        const auto* other = layerNamed(document_, wanted);
        if (at->name == "0" || (other != nullptr && other->id != at->id)) {
            return false;
        }
        at->name = wanted;
    }
    execute(std::make_unique<commands::SetLayersCommand>(document_.layers(), document_.activeLayerId(), std::move(layers), document_.activeLayerId()));
    return true;
}

std::expected<bool, std::string> LispDrawing::changeAttribute(const ObjectName& name, const Record& record) {
    const auto before = this->record(name);
    const auto* entity = document_.findEntity(model::EntityId{name.id});
    if (!before || entity == nullptr || isLocked(*entity) || kindOf(*before) != "ATTRIB") {
        return before && kindOf(*before) == "SEQEND";
    }
    constexpr double kSame = 1e-9;
    const auto same = [&](int code) {
        const auto a = placeIn(record, code);
        const auto b = placeIn(*before, code);
        return lisp::groupOf(record, code) == nullptr || (std::abs(a.x - b.x) <= kSame && std::abs(a.y - b.y) <= kSame && std::abs(realIn(record, code) - realIn(*before, code)) <= kSame);
    };
    if (!std::ranges::all_of(std::array{10, 11, 40, 50}, same)) {
        return std::unexpected{tl("Only the value of an attribute can be changed in PongoCAD: its place and height come from the block.").toStdString()};
    }
    if (lisp::groupOf(record, 1) == nullptr) {
        return true;
    }
    auto after = *entity;
    geo::Text value;
    io::dxf::readText(textIn(record, 1), value);
    model::setAttributeValue(std::get<model::Insert>(after.geometry), textIn(*before, 2), value.content);
    execute(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*entity}, std::vector{std::move(after)}, "ENTMOD"));
    return true;
}

bool LispDrawing::eraseOrRestore(const ObjectName& object) {
    if (object.where != 0 || object.part != 0) {
        return false;
    }
    const model::EntityId id{object.id};
    if (const auto* entity = document_.findEntity(id)) {
        if (isLocked(*entity)) {
            return false;
        }
        erased_.insert_or_assign(object.id, *entity);
        execute(std::make_unique<commands::RemoveEntitiesCommand>(std::vector{id}));
        return true;
    }
    auto gone = erased_.extract(object.id);
    if (gone.empty()) {
        return false;
    }
    if (document_.findLayer(gone.mapped().layerId) == nullptr) { // removed meanwhile
        gone.mapped().layerId = document_.activeLayerId();
    }
    execute(std::make_unique<commands::AddEntitiesCommand>(std::vector{gone.mapped()}));
    return true;
}

// Making

std::expected<Made, std::string> LispDrawing::make(const Record& record) {
    const auto kind = kindOf(record);
    if (kind == "LAYER") {
        return makeLayer(record);
    }
    if (kind == "BLOCK" || kind == "ENDBLK" || kind == "POLYLINE" || kind == "VERTEX" || kind == "ATTRIB" || kind == "SEQEND") {
        return makePart(kind, record);
    }
    open_.reset();
    auto made = objectFrom(document_, record);
    if (!made) {
        return std::unexpected{made.error()};
    }
    if (!*made) {
        return Made{};
    }
    if (kind == "INSERT" && flagsIn(record, 66) != 0) {
        open_ = std::move(**made);
        return Made{.good = true};
    }
    return place(std::move(**made));
}

Made LispDrawing::place(model::Entity entity) {
    if (openBlock_) {
        entity.id = model::EntityId{openBlock_->entities.size() + 1};
        entity.space = {};
        openBlock_->entities.push_back(std::move(entity));
        return {.good = true};
    }
    const auto space = entity.space;
    auto geometry = entity.geometry;
    entity.id = {};
    auto spec = commands::AddEntitiesCommand::NewEntitySpec::like(entity, std::move(geometry));
    spec.source.reset();
    spec.hiddenIn.reset();
    execute(std::make_unique<commands::AddEntitiesCommand>(std::vector{std::move(spec)}, "ENTMAKE"));
    const auto id = document_.entities().back().id;
    if (const auto* made = document_.findEntity(id); made->space != space) {
        auto moved = *made;
        moved.space = space;
        execute(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*made}, std::vector{std::move(moved)}, "ENTMAKE"));
    }
    return {.good = true, .made = ObjectName{.id = id.value}};
}

std::expected<Made, std::string> LispDrawing::makePart(const std::string& kind, const Record& record) {
    if (kind == "POLYLINE") {
        constexpr int kSolidBodies = 8 | 16 | 64;
        if ((flagsIn(record, 70) & kSolidBodies) != 0) {
            return std::unexpected{tl("PongoCAD does not have polylines in space or meshes.").toStdString()};
        }
        Record flat = record;
        std::erase_if(flat, [](const auto& group) { return group.code != 8 && group.code != 6 && group.code != 62 && group.code != 420 && group.code != 48 && group.code != 370 && group.code != 67 && group.code != 410; });
        flat.push_back({0, std::string{"POINT"}}); // for the layer and the looks
        auto made = objectFrom(document_, flat);
        if (!made) {
            return std::unexpected{made.error()};
        }
        open_ = std::move(*made);
        if (open_) {
            open_->geometry = geo::Polyline{.closed = (flagsIn(record, 70) & 1) != 0};
        }
        return Made{.good = open_.has_value()};
    }
    if (kind == "VERTEX" || kind == "ATTRIB") {
        auto* polyline = open_ ? std::get_if<geo::Polyline>(&open_->geometry) : nullptr;
        auto* insert = open_ ? std::get_if<model::Insert>(&open_->geometry) : nullptr;
        if (kind == "VERTEX" && polyline != nullptr) {
            polyline->vertices.emplace_back(placeIn(record, 10), realIn(record, 42), std::max(realIn(record, 40), 0.0), std::max(realIn(record, 41), 0.0));
            return Made{.good = true};
        }
        if (kind == "ATTRIB" && insert != nullptr) {
            geo::Text value;
            io::dxf::readText(textIn(record, 1), value);
            model::setAttributeValue(*insert, textIn(record, 2), value.content);
            return Made{.good = true};
        }
        return Made{};
    }
    if (kind == "SEQEND") {
        auto made = std::exchange(open_, std::nullopt);
        const auto* polyline = made ? std::get_if<geo::Polyline>(&made->geometry) : nullptr;
        return made && (polyline == nullptr || polyline->vertices.size() >= 2) ? place(std::move(*made)) : Made{};
    }
    if (kind == "BLOCK") {
        openBlock_ = OpenBlock{.name = textIn(record, 2), .base = placeIn(record, 10)};
        if (!model::isValidBlockName(openBlock_->name)) {
            openBlock_.reset();
        }
        return Made{.good = openBlock_.has_value()};
    }
    auto made = std::exchange(openBlock_, std::nullopt);
    if (!made) {
        return Made{};
    }
    const auto block = model::makeBlock(made->name, made->base, std::move(made->entities));
    if (block == nullptr || !document_.canDefineBlock(block)) {
        return Made{};
    }
    execute(std::make_unique<commands::DefineBlockCommand>(block));
    return Made{.good = true};
}

std::expected<Made, std::string> LispDrawing::makeLayer(const Record& record) {
    model::Layer layer;
    layer.name = textIn(record, 2);
    layer.color = io::dxf::aciToRgb(7);
    constexpr std::string_view kNotInNames = "<>/\\\":;?*|=`,";
    if (layer.name.empty() || layer.name.find_first_of(kNotInNames) != std::string::npos || layerNamed(document_, layer.name) != nullptr) {
        return Made{};
    }
    const auto good = applyRecord(document_, record, layer);
    if (!good) {
        return std::unexpected{good.error()};
    }
    if (!*good) {
        return Made{};
    }
    auto layers = document_.layers();
    layer.id = model::LayerId{std::ranges::max(layers, {}, [](const auto& one) { return one.id.value; }).id.value + 1};
    layers.push_back(layer);
    execute(std::make_unique<commands::SetLayersCommand>(document_.layers(), document_.activeLayerId(), std::move(layers), document_.activeLayerId()));
    return Made{.good = true, .made = ObjectName{.id = layer.id.value, .where = ObjectName::kLayers}};
}

// Selecting

std::vector<model::EntityId> LispDrawing::found(const lisp::Selecting& what) const {
    using How = lisp::Selecting::How;
    std::vector<geo::Vec2> points;
    const auto ucs = document_.ucs();
    std::ranges::transform(what.points, std::back_inserter(points), [&](const auto& point) { return ucs.toWorld({point[0], point[1]}); });
    const auto idsOf = [](const std::vector<std::uint64_t>& values) {
        std::vector<model::EntityId> out;
        std::ranges::transform(values, std::back_inserter(out), [](auto value) { return model::EntityId{value}; });
        return out;
    };
    const auto within = [&](std::vector<geo::Vec2> outline, bool inside) {
        geo::BoundingBox box;
        std::ranges::for_each(outline, [&](const auto& point) { box.expandToInclude(point); });
        auto out = canvas_.objectsIn(box, true);
        std::erase_if(out, [&](auto id) {
            const auto& geometry = document_.findEntity(id)->geometry;
            return !(inside ? model::isInsideLasso(geometry, outline) : model::touchesLasso(geometry, outline));
        });
        return out;
    };
    switch (what.how) {
        case How::All: {
            std::vector<model::EntityId> out;
            for (const auto& entity : document_.entities()) {
                const auto* layer = document_.findLayer(entity.layerId);
                if (!what.editable || (entity.space == document_.currentSpace() && (layer == nullptr || (!layer->frozen && !layer->locked)))) {
                    out.push_back(entity.id);
                }
            }
            return out;
        }
        case How::Window:
        case How::Crossing: {
            const bool inside = what.how == How::Window;
            if (!ucs.isTurned()) {
                return canvas_.objectsIn(geo::BoundingBox::fromTwoPoints(points[0], points[1]), !inside);
            }
            const auto& a = what.points[0];
            const auto& b = what.points[1];
            return within({points[0], ucs.toWorld({b[0], a[1]}), points[1], ucs.toWorld({a[0], b[1]})}, inside);
        }
        case How::InPolygon:
        case How::CrossingPolygon: return points.size() >= 3 ? within(points, what.how == How::InPolygon) : std::vector<model::EntityId>{};
        case How::Fence: {
            std::vector<model::EntityId> out;
            for (std::size_t i = 1; i < points.size(); ++i) {
                for (const auto id : within({points[i - 1], points[i]}, false)) {
                    if (!std::ranges::contains(out, id)) {
                        out.push_back(id);
                    }
                }
            }
            return out;
        }
        case How::Last: return idsOf(spoken_.selected("L").value_or(std::vector<std::uint64_t>{}));
        case How::Previous: return idsOf(spoken_.selected("P").value_or(std::vector<std::uint64_t>{}));
        case How::Implied: {
            const auto now = canvas_.selectedEntityIds();
            return {now.begin(), now.end()};
        }
        case How::At: {
            const auto at = canvas_.objectAt(points[0]);
            return at ? std::vector{*at} : std::vector<model::EntityId>{};
        }
    }
    return {};
}

std::vector<ObjectName> LispDrawing::select(const lisp::Selecting& what) {
    std::vector<ObjectName> out;
    std::vector<std::uint64_t> ids;
    auto all = found(what);
    if (what.how == lisp::Selecting::How::All) {
        std::ranges::reverse(all); // the newest first
    }
    for (const auto id : all) {
        const auto* entity = document_.findEntity(id);
        if (entity == nullptr) {
            continue;
        }
        const ObjectName name{.id = id.value};
        if (what.filter.empty() || lisp::passes(withNames(recordOf(document_, *entity), name, true), what.filter)) {
            out.push_back(name);
            ids.push_back(id.value);
        }
    }
    if (what.how != lisp::Selecting::How::Implied && !ids.empty()) {
        spoken_.remember(std::move(ids));
    }
    return out;
}

void LispDrawing::setSelected(const std::vector<ObjectName>& objects) {
    std::vector<model::EntityId> ids;
    for (const auto& one : objects) {
        const model::EntityId id{one.id};
        if (one.where == 0 && document_.findEntity(id) != nullptr) {
            ids.push_back(id);
        }
    }
    canvas_.setSelection(ids);
}

} // namespace pongocad::ui
