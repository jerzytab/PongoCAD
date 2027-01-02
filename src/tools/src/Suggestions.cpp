#include <pongocad/tools/Suggestions.hpp>

#include <pongocad/core/model/References.hpp>

#include <algorithm>
#include <variant>

namespace pongocad::tools {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Names = std::vector<std::string_view>;

constexpr std::size_t kMost = 7;

template <typename... Kinds>
bool isOneOf(const model::Entity& entity) {
    return (std::holds_alternative<Kinds>(entity.geometry) || ...);
}

template <typename... Kinds>
bool areAll(std::span<const model::Entity* const> objects) {
    return std::ranges::all_of(objects, [](const auto* entity) { return isOneOf<Kinds...>(*entity); });
}

Names forInsert(const model::Insert& insert) {
    if (insert.block == nullptr) {
        return {};
    }
    if (model::isReference(*insert.block)) {
        return {"XCLIP", "EXTERNALREFERENCES"};
    }
    Names out{"BEDIT"};
    if (!model::attributesOf(*insert.block).empty()) {
        out.push_back("EATTEDIT");
    }
    out.push_back("EXPLODE");
    return out;
}

Names forOne(const model::Entity& entity) {
    if (const auto* insert = std::get_if<model::Insert>(&entity.geometry)) {
        return forInsert(*insert);
    }
    if (const auto* line = std::get_if<geo::Polyline>(&entity.geometry)) {
        return line->closed ? Names{"PEDIT", "OFFSET", "HATCH", "EXPLODE"} : Names{"PEDIT", "OFFSET", "EXPLODE"};
    }
    if (isOneOf<geo::Text>(entity)) {
        return {"TEXTEDIT"};
    }
    if (isOneOf<geo::Hatch>(entity)) {
        return {"HATCHEDIT"};
    }
    if (isOneOf<geo::Table>(entity)) {
        return {"TABLEDIT"};
    }
    if (isOneOf<model::RasterImage>(entity)) {
        return {"IMAGECLIP", "IMAGEADJUST", "FITIMAGE"};
    }
    if (isOneOf<geo::Spline>(entity)) {
        return {"SPLINEDIT", "OFFSET"};
    }
    if (isOneOf<geo::Circle, geo::Ellipse>(entity)) {
        return {"OFFSET", "HATCH"};
    }
    if (isOneOf<geo::LineSegment, geo::Arc>(entity)) {
        return {"OFFSET"};
    }
    return {};
}

Names forMany(std::span<const model::Entity* const> objects) {
    Names out;
    if (areAll<geo::Text>(objects)) {
        out.push_back("TEXTALIGN");
    } else if (areAll<model::RasterImage>(objects)) {
        out.push_back("IMAGEADJUST");
    } else if (areAll<geo::LineSegment, geo::Arc, geo::Polyline>(objects)) {
        out.push_back("JOIN");
    }
    const bool grouped = objects.front()->group != nullptr
        && std::ranges::all_of(objects, [&](const auto* entity) { return entity->group == objects.front()->group; });
    out.push_back(grouped ? "UNGROUP" : "GROUP");
    out.push_back("BLOCK");
    return out;
}

} // namespace

std::vector<std::string_view> suggestedCommands(const model::Document& document, std::span<const model::EntityId> selected) {
    std::vector<const model::Entity*> objects;
    for (const auto id : selected) {
        const auto* entity = document.findEntity(id);
        const auto* layer = entity != nullptr ? document.findLayer(entity->layerId) : nullptr;
        if (layer != nullptr && !layer->locked) { // the others would only be refused
            objects.push_back(entity);
        }
    }
    if (objects.empty()) {
        return {};
    }
    auto out = objects.size() == 1 ? forOne(*objects.front()) : forMany(objects);
    for (const std::string_view usual : {"MOVE", "COPY", "ROTATE", "MIRROR", "ERASE"}) {
        if (out.size() < kMost) {
            out.push_back(usual);
        }
    }
    return out;
}

} // namespace pongocad::tools
