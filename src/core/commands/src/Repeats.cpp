#include <pongocad/core/commands/Repeats.hpp>

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/core/text/Language.hpp>

#include "Facts.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
#include <unordered_set>
#include <utility>

namespace pongocad::core::commands {

namespace {

using Ids = std::set<model::EntityId>;

/// What tells how an object is turned. `way` is zero for one that looks the same from every side.
struct Stance {
    geo::Vec2 at{};
    geo::Vec2 way{};
    bool twoWays{false}; ///< turned around it is still the same
    double measure{0.0}; ///< the same in all copies
};

double lengthOf(const std::vector<geo::PolylineVertex>& vertices) {
    double out = static_cast<double>(vertices.size());
    for (std::size_t i = 1; i < vertices.size(); ++i) {
        out += (vertices[i].position - vertices[i - 1].position).length();
    }
    return out;
}

Stance alongFirst(const std::vector<geo::PolylineVertex>& vertices) {
    const auto& from = vertices.front().position;
    const auto other = std::ranges::find_if(vertices, [&](const auto& v) { return (v.position - from).length() > 1e-9; });
    return {from, other != vertices.end() ? other->position - from : geo::Vec2{}, false, lengthOf(vertices)};
}

std::optional<Stance> stanceOf(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        const auto way = line->end - line->start;
        return Stance{(line->start + line->end) * 0.5, way, true, way.length()};
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return Stance{circle->center, {}, false, circle->radius};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return Stance{arc->center, arc->startPoint() - arc->center, false, arc->radius};
    }
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        return Stance{point->position};
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return Stance{ellipse->center, ellipse->majorAxis, ellipse->isFull(), ellipse->majorAxis.length()};
    }
    if (const auto* line = std::get_if<geo::Polyline>(&geometry); line != nullptr && !line->vertices.empty()) {
        return alongFirst(line->vertices);
    }
    if (const auto* hatch = std::get_if<geo::Hatch>(&geometry); hatch != nullptr && !hatch->loops.empty() && !hatch->loops.front().vertices.empty()) {
        return alongFirst(hatch->loops.front().vertices);
    }
    if (const auto* region = std::get_if<geo::Region>(&geometry); region != nullptr && !region->loops.empty() && !region->loops.front().vertices.empty()) {
        return alongFirst(region->loops.front().vertices);
    }
    if (const auto* spline = std::get_if<geo::Spline>(&geometry); spline != nullptr && spline->controls.size() > 1) {
        return Stance{spline->controls.front(), spline->controls[1] - spline->controls.front(), false, static_cast<double>(spline->controls.size())};
    }
    const auto turned = [](geo::Angle angle) { return geo::Vec2{std::cos(angle.radians()), std::sin(angle.radians())}; };
    if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        return Stance{text->position, turned(text->rotation), false, text->height};
    }
    if (const auto* insert = std::get_if<model::Insert>(&geometry)) {
        return Stance{insert->position, turned(insert->rotation), false, std::abs(insert->scaleX)};
    }
    return std::nullopt;
}

/// Mirrored letters and pictures would not be what stands there.
bool canBeMirrored(const model::EntityGeometry& geometry) {
    return !std::holds_alternative<geo::Text>(geometry) && !std::holds_alternative<model::Insert>(geometry);
}

bool looksSame(const model::Entity& a, const model::Entity& b) {
    return a.layerId == b.layerId && a.color == b.color && a.linetype == b.linetype && a.lineweight == b.lineweight
        && std::abs(a.linetypeScale - b.linetypeScale) <= kSame && a.hiddenIn == b.hiddenIn && a.hyperlink == b.hyperlink
        && model::isSameData(a.data, b.data);
}

bool isFree(const model::Document& document, const model::Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return entity.space == document.currentSpace() && layer != nullptr && !layer->locked && !document.isOutOfReach(entity);
}

geo::Vec2 turnedBy(const geo::Vec2& v, geo::Angle angle) {
    const double c = std::cos(angle.radians());
    const double s = std::sin(angle.radians());
    return {c * v.x - s * v.y, s * v.x + c * v.y};
}

/// Looks for one shape.
class Search {
public:
    Search(const model::Document& document, std::vector<const model::Entity*> sample) : document_{document}, sample_{std::move(sample)} {
        for (const auto* entity : sample_) {
            box_.expandToInclude(entity->boundingBox());
            taken_.insert(entity->id);
        }
        base_ = (box_.min + box_.max) * 0.5;
        tolerance_ = std::clamp(1e-5 * std::hypot(box_.width(), box_.height()), kSame, 1e-3);
    }

    [[nodiscard]] geo::Vec2 base() const { return base_; }

    [[nodiscard]] std::vector<ShapeCopy> run() {
        chooseAnchor();
        std::vector<ShapeCopy> out;
        for (const bool mirrored : {false, true}) {
            if (mirrored && !std::ranges::all_of(sample_, [](const auto* entity) { return canBeMirrored(entity->geometry); })) {
                break;
            }
            shape_.clear();
            for (const auto* entity : sample_) {
                shape_.push_back(mirrored ? model::mirrorGeometry(entity->geometry, base_, base_ + geo::Vec2{0.0, 1.0}) : entity->geometry);
            }
            for (const auto* entity : candidates_) {
                if (!taken_.contains(entity->id)) {
                    look(*entity, mirrored, out);
                }
            }
        }
        return out;
    }

private:
    [[nodiscard]] bool isLike(const model::Entity& entity, const model::Entity& wanted, const Stance& stance) const {
        if (entity.geometry.index() != wanted.geometry.index() || !looksSame(entity, wanted)) {
            return false;
        }
        const auto its = stanceOf(entity.geometry);
        return its && std::abs(its->measure - stance.measure) <= tolerance_ * std::max(1.0, stance.measure);
    }

    /// The object there are fewest of that tells how the shape is turned.
    void chooseAnchor() {
        bool tells = false;
        for (std::size_t i = 0; i < sample_.size(); ++i) {
            const auto stance = *stanceOf(sample_[i]->geometry);
            const bool turns = stance.way.length() > kSame;
            if (i > 0 && tells && !turns) {
                continue;
            }
            std::vector<const model::Entity*> like;
            for (const auto& entity : document_.entities()) {
                if (isFree(document_, entity) && !taken_.contains(entity.id) && isLike(entity, *sample_[i], stance)) {
                    like.push_back(&entity);
                }
            }
            if (i == 0 || (turns && !tells) || like.size() < candidates_.size()) {
                anchor_ = i;
                tells = turns;
                candidates_ = std::move(like);
            }
        }
        if (!tells) { // circles only: another one of them tells
            const auto at = stanceOf(sample_[anchor_]->geometry)->at;
            for (std::size_t i = 0; i < sample_.size() && !second_; ++i) {
                if ((stanceOf(sample_[i]->geometry)->at - at).length() > tolerance_) {
                    second_ = i;
                }
            }
        }
    }

    void look(const model::Entity& candidate, bool mirrored, std::vector<ShapeCopy>& out) {
        const auto from = *stanceOf(shape_[anchor_]);
        const auto to = *stanceOf(candidate.geometry);
        std::vector<geo::Angle> turns;
        if (from.way.length() > kSame) {
            const double angle = std::atan2(to.way.y, to.way.x) - std::atan2(from.way.y, from.way.x);
            turns.push_back(geo::Angle::fromRadians(angle).normalizedTwoPi());
            if (from.twoWays) {
                turns.push_back(geo::Angle::fromRadians(angle + geo::kPi).normalizedTwoPi());
            }
        } else if (second_) {
            turns = turnsBySecond(from.at, to.at);
        } else {
            turns.emplace_back();
        }
        // Shapes that look the same turned around stand upright where they can.
        std::ranges::stable_sort(turns, {}, [](geo::Angle angle) { return angle.radians(); });
        for (const auto turn : turns) {
            const auto position = to.at + turnedBy(base_ - from.at, turn);
            if (auto objects = objectsAt(position, turn)) {
                taken_.insert(objects->begin(), objects->end());
                out.push_back({std::move(*objects), position, turn, mirrored});
                return;
            }
        }
    }

    [[nodiscard]] std::vector<geo::Angle> turnsBySecond(const geo::Vec2& from, const geo::Vec2& to) const {
        std::vector<geo::Angle> out;
        const auto stance = *stanceOf(shape_[*second_]);
        const auto way = stance.at - from;
        const double reach = way.length() + tolerance_;
        for (const auto* entity : document_.queryEntities({{to.x - reach, to.y - reach}, {to.x + reach, to.y + reach}})) {
            if (!isLike(*entity, *sample_[*second_], stance)) {
                continue;
            }
            const auto its = stanceOf(entity->geometry)->at - to;
            if (std::abs(its.length() - way.length()) <= tolerance_) {
                out.push_back(geo::Angle::fromRadians(std::atan2(its.y, its.x) - std::atan2(way.y, way.x)).normalizedTwoPi());
            }
        }
        return out;
    }

    /// All of the shape there, or nothing.
    [[nodiscard]] std::optional<std::vector<model::EntityId>> objectsAt(const geo::Vec2& position, geo::Angle turn) const {
        std::vector<model::EntityId> out;
        for (std::size_t i = 0; i < shape_.size(); ++i) {
            const auto wanted = model::translateGeometry(model::rotateGeometry(shape_[i], base_, turn), position - base_);
            const Facts facts{wanted};
            auto place = model::searchBounds(wanted);
            place.min = place.min - geo::Vec2{tolerance_, tolerance_};
            place.max = place.max + geo::Vec2{tolerance_, tolerance_};
            const auto near = document_.queryEntities(place);
            const auto found = std::ranges::find_if(near, [&](const auto* entity) {
                return isFree(document_, *entity) && !taken_.contains(entity->id) && std::ranges::find(out, entity->id) == out.end()
                    && looksSame(*entity, *sample_[i]) && Facts{entity->geometry}.isSame(facts, tolerance_);
            });
            if (found == near.end()) {
                return std::nullopt;
            }
            out.push_back((*found)->id);
        }
        return out;
    }

    const model::Document& document_;
    std::vector<const model::Entity*> sample_;
    std::vector<model::EntityGeometry> shape_{}; ///< the sample, mirrored or not
    std::vector<const model::Entity*> candidates_{};
    std::size_t anchor_{0};
    std::optional<std::size_t> second_{};
    Ids taken_{};
    geo::BoundingBox box_{};
    geo::Vec2 base_{};
    double tolerance_{kSame};
};

bool canBeSought(const model::Entity& entity) {
    const auto* annotation = model::annotationOf(entity.geometry);
    return stanceOf(entity.geometry).has_value() && (annotation == nullptr || !annotation->isOn());
}

/// Shapes that touch, each of a few small objects.
std::vector<std::vector<const model::Entity*>> smallShapes(const model::Document& document) {
    constexpr double kLargest = 0.2; ///< of the whole drawing
    constexpr std::size_t kMostObjects = 200;
    const auto whole = document.computeExtents(document.currentSpace());
    if (!whole.isValid()) {
        return {};
    }
    const double largest = kLargest * std::hypot(whole.width(), whole.height());
    const auto isPart = [&](const model::Entity& entity) {
        const auto box = entity.boundingBox();
        return isFree(document, entity) && canBeSought(entity) && !std::holds_alternative<geo::Text>(entity.geometry)
            && !std::holds_alternative<model::Insert>(entity.geometry) && std::hypot(box.width(), box.height()) <= largest;
    };
    std::vector<std::vector<const model::Entity*>> out;
    std::unordered_set<std::uint64_t> seen;
    for (const auto& first : document.entities()) {
        if (seen.contains(first.id.value) || !isPart(first)) {
            continue;
        }
        seen.insert(first.id.value);
        std::vector shape{&first};
        for (std::size_t i = 0; i < shape.size(); ++i) {
            for (const auto* other : document.queryEntities(shape[i]->boundingBox())) {
                if (!seen.contains(other->id.value) && isPart(*other)) {
                    seen.insert(other->id.value);
                    shape.push_back(other);
                }
            }
        }
        if (shape.size() <= kMostObjects) {
            out.push_back(std::move(shape));
        }
    }
    return out;
}

/// A lone line or circle is no symbol.
bool isWorthIt(const std::vector<const model::Entity*>& shape) {
    const auto* line = std::get_if<geo::Polyline>(&shape.front()->geometry);
    return shape.size() > 1 || (line != nullptr && line->vertices.size() > 3);
}

} // namespace

std::optional<Repeat> findCopies(const model::Document& document, std::span<const model::EntityId> sample) {
    std::vector<const model::Entity*> objects;
    std::vector<model::EntityId> ids;
    for (const auto id : model::inDrawOrder(document, sample)) {
        const auto* entity = document.findEntity(id);
        if (entity == nullptr || !isFree(document, *entity) || !canBeSought(*entity)) {
            return std::nullopt;
        }
        objects.push_back(entity);
        ids.push_back(id);
    }
    if (objects.empty()) {
        return std::nullopt;
    }
    Search search{document, std::move(objects)};
    auto copies = search.run();
    return Repeat{std::move(ids), search.base(), std::move(copies)};
}

std::vector<Repeat> findRepeats(const model::Document& document) {
    constexpr std::size_t kLeastCopies = 2; // besides the sample
    using Sign = std::vector<std::tuple<std::size_t, std::uint64_t, long long>>;
    std::map<Sign, std::vector<std::vector<const model::Entity*>>> alike;
    for (auto& shape : smallShapes(document)) {
        if (!isWorthIt(shape)) {
            continue;
        }
        Sign sign;
        for (const auto* entity : shape) {
            sign.emplace_back(entity->geometry.index(), entity->layerId.value, std::llround(stanceOf(entity->geometry)->measure * 100.0));
        }
        std::ranges::sort(sign);
        alike[std::move(sign)].push_back(std::move(shape));
    }
    std::vector<Repeat> out;
    Ids taken;
    const auto isTaken = [&](const auto& ids) { return std::ranges::any_of(ids, [&](auto id) { return taken.contains(id); }); };
    for (const auto& [sign, shapes] : alike) {
        if (shapes.size() <= kLeastCopies) {
            continue;
        }
        std::size_t left = shapes.size();
        for (const auto& shape : shapes) { // they may still be of a few kinds
            std::vector<model::EntityId> ids;
            std::ranges::transform(shape, std::back_inserter(ids), &model::Entity::id);
            if (left <= kLeastCopies) {
                break;
            }
            if (isTaken(ids)) {
                continue;
            }
            auto found = findCopies(document, ids);
            std::erase_if(found->copies, [&](const ShapeCopy& copy) { return isTaken(copy.objects); });
            left -= std::min(left, found->copies.size() + 1);
            taken.insert(ids.begin(), ids.end());
            for (const auto& copy : found->copies) {
                taken.insert(copy.objects.begin(), copy.objects.end());
            }
            if (found->copies.size() >= kLeastCopies) {
                out.push_back(std::move(*found));
            }
        }
    }
    std::ranges::stable_sort(out, std::ranges::greater{}, [](const Repeat& one) { return one.sample.size() * one.copies.size(); });
    return out;
}

std::expected<std::unique_ptr<Command>, std::string> repeatsToBlocks(const model::Document& document, std::span<const NamedRepeat> repeats) {
    auto change = std::make_unique<CompositeCommand>("REPEATS");
    std::vector<model::EntityId> removed;
    std::vector<AddEntitiesCommand::NewEntitySpec> inserts;
    for (std::size_t i = 0; i < repeats.size(); ++i) {
        const auto& [repeat, name] = repeats[i];
        if (!model::isValidBlockName(name)) {
            return std::unexpected{"The name cannot be empty or contain the characters < > / \\ \" : ; ? * | , = `"};
        }
        const bool isTwice = std::ranges::any_of(repeats.first(i), [&](const auto& other) { return other.name == name; });
        if (isTwice || document.findBlock(name) != nullptr) {
            return std::unexpected{text::shown("Block “%1” already exists", name)};
        }
        std::vector<model::Entity> entities;
        for (const auto id : repeat.sample) {
            entities.push_back(*document.findEntity(id));
        }
        const auto layer = entities.front().layerId;
        const bool isOnOneLayer = std::ranges::all_of(entities, [&](const auto& entity) { return entity.layerId == layer; });
        auto block = model::makeBlock(name, repeat.base, std::move(entities));
        change->add(std::make_unique<DefineBlockCommand>(block));

        const auto put = [&](const std::vector<model::EntityId>& objects, const geo::Vec2& position, geo::Angle rotation, bool mirrored) {
            removed.insert(removed.end(), objects.begin(), objects.end());
            AddEntitiesCommand::NewEntitySpec insert;
            insert.geometry = model::Insert{block, position, mirrored ? -1.0 : 1.0, 1.0, rotation};
            if (isOnOneLayer) {
                insert.layerId = layer;
            }
            inserts.push_back(std::move(insert));
        };
        put(repeat.sample, repeat.base, {}, false);
        for (const auto& copy : repeat.copies) {
            put(copy.objects, copy.position, copy.rotation, copy.mirrored);
        }
    }
    if (inserts.empty()) {
        return nullptr;
    }
    change->add(std::make_unique<ReplaceEntitiesCommand>(std::move(removed), std::move(inserts), "REPEATS"));
    return change;
}

} // namespace pongocad::core::commands
