#include <pongocad/core/commands/Compare.hpp>

#include <pongocad/core/commands/Tables.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/core/model/Units.hpp>

#include "TableMatcher.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>

namespace pongocad::core::commands {

namespace {

namespace geo = geometry;

/// Less than anyone draws, more than files round off.
constexpr double kSame = 1e-6;

/// What a shape is made of. The first two numbers are a point of it.
class Facts {
public:
    explicit Facts(model::EntityGeometry geometry) {
        if (const auto* annotation = model::annotationOf(geometry); annotation != nullptr && annotation->isOn()) {
            model::showAtScale(geometry, std::vector{annotation->scales}.front()); // the scale shown now is no difference
        }
        kind_ = geometry.index();
        std::visit([this](const auto& its) { tell(its); }, geometry);
    }

    [[nodiscard]] geo::Vec2 place() const { return numbers_.size() < 2 ? geo::Vec2{} : geo::Vec2{numbers_[0], numbers_[1]}; }

    [[nodiscard]] bool isSame(const Facts& other) const {
        return kind_ == other.kind_ && words_ == other.words_
            && std::ranges::equal(numbers_, other.numbers_, [](double a, double b) { return a == b || std::abs(a - b) <= kSame; });
    }

private:
    void put(double number) { numbers_.push_back(number); }
    void put(const geo::Vec2& point) {
        put(point.x);
        put(point.y);
    }
    void put(geo::Angle angle) { put(geo::Vec2{std::cos(angle.radians()), std::sin(angle.radians())}); }
    void put(std::string_view word) {
        words_ += word;
        words_ += '\0'; // or "ab" and "c" would be "a" and "bc"
    }
    template <typename Whole>
        requires(std::is_integral_v<Whole>)
    void put(Whole whole) {
        put(static_cast<double>(whole));
    }
    template <typename Choice>
        requires(std::is_enum_v<Choice>)
    void put(Choice choice) {
        put(std::to_underlying(choice));
    }
    template <typename Item>
    void put(const std::vector<Item>& items) {
        put(items.size());
        for (const auto& item : items) {
            put(item);
        }
    }
    void put(const geo::Polyline& line) { tell(line); }
    void put(const geo::HatchLine& line) {
        put(line.angle);
        put(line.offset);
        put(line.dashes);
    }
    void put(const model::AttributeValue& attribute) {
        put(attribute.tag);
        put(attribute.value);
    }
    void put(const geo::TextRun& run) {
        put(run.from);
        put(run.to);
        const auto& format = run.format;
        for (const bool on : {format.bold, format.italic, format.underline, format.overline, format.strikethrough}) {
            put(on);
        }
        put(format.script);
        put(format.font.value_or(std::string{}));
        put(format.heightFactor);
        put(format.widthFactor.value_or(0.0));
        put(format.oblique.value_or(geo::Angle{}));
        put(format.tracking);
        if (format.color) {
            put(*format.color);
        }
    }
    void put(const geo::Rgb& color) {
        put(color.r);
        put(color.g);
        put(color.b);
    }
    void put(const model::InsertClip& clip) {
        if (clip.isSet()) {
            put(clip.on);
            put(clip.outline);
        }
    }

    void tell(const geo::LineSegment& line) {
        const bool turned = std::pair{line.end.x, line.end.y} < std::pair{line.start.x, line.start.y};
        put(turned ? line.end : line.start); // drawn the other way it looks the same
        put(turned ? line.start : line.end);
    }
    void tell(const geo::Circle& circle) {
        put(circle.center);
        put(circle.radius);
    }
    void tell(const geo::Arc& arc) {
        put(arc.center);
        put(arc.radius);
        put(arc.startPoint());
        put(arc.endPoint());
    }
    void tell(const geo::Polyline& line) {
        for (const auto& vertex : line.vertices) {
            put(vertex.position);
            put(vertex.bulge);
            put(vertex.startWidth);
            put(vertex.endWidth);
        }
        put(line.closed);
    }
    void tell(const geo::Point& point) { put(point.position); }
    void tell(const geo::Ellipse& ellipse) {
        put(ellipse.center);
        put(ellipse.majorAxis);
        put(ellipse.ratio);
        put(ellipse.isFull());
        if (!ellipse.isFull()) {
            put(ellipse.startPoint());
            put(ellipse.endPoint());
        }
    }
    void tell(const geo::Text& text) {
        put(text.position);
        put(text.height);
        put(text.rotation);
        put(ownLetters(text));
        put(text.alignH);
        put(text.alignV);
        put(text.style.name);
        put(text.shownWidthFactor());
        put(text.shownOblique());
        put(text.columnWidth);
        put(text.spacingFactor);
        if (!hasOwnFields(text)) { // their places depend on the letters of the fields
            put(text.runs);
        }
        if (text.attribute) { // its tag is the content
            put(text.attribute->prompt);
            put(text.attribute->defaultValue);
            put(text.attribute->hidden);
        }
    }
    static bool hasOwnFields(const geo::Text& text) {
        return std::ranges::any_of(text.runs, [](const auto& run) { return run.format.field.has_value(); });
    }
    /// Without those of fields: the name of the file, for one, is another in every version.
    static std::string ownLetters(const geo::Text& text) {
        std::string out;
        std::size_t from = 0;
        for (const auto& run : text.runs) {
            if (run.format.field && run.from >= from && run.to <= text.content.size()) {
                out += text.content.substr(from, run.from - from) + '\x01';
                from = run.to;
            }
        }
        return out + text.content.substr(from);
    }
    void tell(const geo::Dimension& dimension) {
        put(dimension.first);
        put(dimension.second);
        put(dimension.vertex);
        put(dimension.kind);
        for (const auto& end : dimension.lineEnds()) {
            put(end);
        }
        put(dimension.parts().text.position);
        put(dimension.text);
        put(dimension.style.name);
    }
    void tell(const geo::Leader& leader) {
        put(leader.points);
        std::rotate(numbers_.begin(), numbers_.begin() + 1, numbers_.end()); // how many there are goes last
        put(leader.branches);
        put(leader.text);
        put(leader.rotation);
        put(leader.style.name);
    }
    void tell(const geo::Table& table) {
        put(table.position);
        put(table.rotation);
        put(table.columns);
        put(table.rows);
        for (const auto& cell : table.cells) {
            put(cell);
        }
        for (const auto& block : table.merged) {
            put(block.row);
            put(block.column);
            put(block.rows);
            put(block.columns);
        }
        put(table.title);
        put(table.header);
        put(table.scale);
        put(table.style.name);
    }
    void tell(const geo::Hatch& hatch) {
        if (!hatch.loops.empty() && !hatch.loops.front().vertices.empty()) {
            put(hatch.loops.front().vertices.front().position);
        }
        put(hatch.loops);
        put(hatch.pattern.name);
        put(hatch.pattern.lines);
        put(hatch.scale);
        put(hatch.rotation);
        put(hatch.cover);
        if (hatch.gradient) {
            put(hatch.gradient->shape);
            put(hatch.gradient->centered);
            put(hatch.gradient->first);
            put(hatch.gradient->second);
        }
    }
    void tell(const geo::Spline& spline) {
        for (const auto& control : spline.controls) {
            put(control);
        }
        put(spline.degree);
        put(spline.closed);
        put(spline.weights);
    }
    void tell(const geo::Region& region) {
        if (!region.loops.empty() && !region.loops.front().vertices.empty()) {
            put(region.loops.front().vertices.front().position);
        }
        put(region.loops);
    }
    void tell(const geo::ConstructionLine& line) {
        put(line.base);
        put(line.direction);
        put(line.ray);
    }
    void tell(const model::Insert& insert) {
        put(insert.position);
        put(insert.blockName());
        put(insert.scaleX);
        put(insert.scaleY);
        put(insert.rotation);
        put(insert.attributes);
        put(insert.clip);
        if (insert.block && model::definitionOf(insert.block) != insert.block) { // with sizes of its own
            const auto box = insert.boundingBox();
            put(box.min);
            put(box.max);
        }
    }
    void tell(const model::SheetView& view) {
        put(view.center);
        put(view.width);
        put(view.height);
        put(view.viewCenter);
        put(view.scale);
    }
    void tell(const model::RasterImage& image) {
        put(image.position);
        put(image.u);
        put(image.v);
        put(std::string_view{image.file}.substr(image.file.find_last_of('/') + 1)); // the folder may be another one
        put(image.page);
        put(image.brightness);
        put(image.contrast);
        put(image.fade);
        put(image.clip);
    }
    void tell(const model::Multiline& line) {
        for (const auto& point : line.points) {
            put(point);
        }
        put(line.closed);
        put(line.scale);
        put(line.align);
        put(line.style.name);
        put(line.cuts.size());
    }

    std::size_t kind_{0};
    std::vector<double> numbers_{};
    std::string words_{};
};

std::string opens(const model::Entity& entity) {
    return entity.hyperlink ? entity.hyperlink->address + '#' + entity.hyperlink->place : std::string{};
}

/// Besides the layer, both in the linetypes of one drawing.
bool looksSame(const model::Entity& a, const model::Entity& b) {
    return a.color == b.color && a.linetype == b.linetype && a.lineweight == b.lineweight
        && std::abs(a.linetypeScale - b.linetypeScale) <= kSame && opens(a) == opens(b);
}

bool sameColor(const model::ColorRgb& a, const model::ColorRgb& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

std::string_view layerName(const model::Document& document, model::LayerId id) {
    const auto* layer = document.findLayer(id);
    return layer != nullptr ? std::string_view{layer->name} : std::string_view{};
}

// ---- the other drawing in the terms of this one ----

struct Prepared {
    model::Document document;
    std::vector<std::string> sheets; ///< only in one of the drawings
    std::vector<model::SpaceId> missing; ///< sheets of this drawing that the other one lacks
};

Prepared inTermsOf(const model::Document& here, const model::Document& there) {
    Prepared out{here, {}, {}};
    out.document.clearEntities();
    std::map<std::uint64_t, model::SpaceId> spaces{{model::SpaceId::model().value, model::SpaceId::model()}};
    for (const auto& layout : there.layouts()) {
        if (const auto* same = here.findLayoutByName(layout.name)) {
            spaces.emplace(layout.id.value, same->id);
        } else {
            out.sheets.push_back(layout.name);
        }
    }
    for (const auto& layout : here.layouts()) {
        if (there.findLayoutByName(layout.name) == nullptr) {
            out.sheets.push_back(layout.name);
            out.missing.push_back(layout.id);
        }
    }

    const double unit = model::insertScale(there.units(), here.units());
    const double scale = here.annotation().scale;
    TableMatcher tables{there, out.document};
    std::vector<model::Entity> entities;
    entities.reserve(there.entityCount());
    for (auto entity : there.entities()) {
        const auto space = spaces.find(entity.space.value);
        if (space == spaces.end()) {
            continue;
        }
        entity.space = space->second;
        tables.match(entity);
        if (auto* view = std::get_if<model::SheetView>(&entity.geometry)) {
            view->viewCenter = view->viewCenter * unit;
            view->scale /= unit;
            tables.matchLayersOf(*view);
        } else if (entity.space.isModel()) {
            if (unit != 1.0) {
                entity.geometry = model::scaleGeometry(entity.geometry, {}, unit);
            }
            if (const auto* annotation = model::annotationOf(entity.geometry); annotation != nullptr && annotation->has(scale)) {
                model::showAtScale(entity.geometry, scale);
            }
        }
        entities.push_back(std::move(entity));
    }
    out.document.restoreEntities(entities);
    return out;
}

// ---- which objects are the same ones ----

/// Cells of a fine grid, by which points in the same place are found.
class PointMap {
public:
    void add(const geo::Vec2& point, model::SpaceId space, std::size_t item) {
        if (const auto cell = cellOf(point)) {
            cells_[keyOf(cell->first, cell->second, space)].push_back(item);
        }
    }

    /// Calls visit(item) for those there, maybe for some twice as far as `kCell` too.
    template <typename Visit>
    void visitAt(const geo::Vec2& point, model::SpaceId space, Visit visit) const {
        const auto cell = cellOf(point);
        if (!cell) {
            return;
        }
        for (const std::int64_t x : {-1, 0, 1}) {
            for (const std::int64_t y : {-1, 0, 1}) {
                if (const auto found = cells_.find(keyOf(cell->first + x, cell->second + y, space)); found != cells_.end()) {
                    std::ranges::for_each(found->second, visit);
                }
            }
        }
    }

private:
    static constexpr double kCell = 1e-3;

    struct Key {
        std::int64_t x;
        std::int64_t y;
        std::uint64_t space;
        bool operator==(const Key&) const = default;
    };
    struct Hash {
        std::size_t operator()(const Key& key) const noexcept {
            constexpr std::uint64_t kMix = 0x9E3779B97F4A7C15ULL;
            std::uint64_t out = static_cast<std::uint64_t>(key.x) * kMix;
            out = (out ^ (out >> 32U) ^ static_cast<std::uint64_t>(key.y)) * kMix;
            out = (out ^ (out >> 29U) ^ key.space) * kMix;
            return static_cast<std::size_t>(out ^ (out >> 32U));
        }
    };

    [[nodiscard]] static std::optional<std::pair<std::int64_t, std::int64_t>> cellOf(const geo::Vec2& point) {
        constexpr double kFarthest = 1e14; // damaged files may have any numbers
        if (!(std::abs(point.x) < kFarthest && std::abs(point.y) < kFarthest)) {
            return std::nullopt;
        }
        return std::pair{std::llround(point.x / kCell), std::llround(point.y / kCell)};
    }
    [[nodiscard]] static Key keyOf(std::int64_t x, std::int64_t y, model::SpaceId space) { return {x, y, space.value}; }

    std::unordered_map<Key, std::vector<std::size_t>, Hash> cells_{};
};

class Pairing {
public:
    Pairing(const model::Document& here, const Prepared& there) : here_{sideOf(here, there.missing)}, there_{sideOf(there.document, {})} {
        byNumber([](const One& a, const One& b) { return a.facts.isSame(b.facts); });
        byShape();
        byNumber(isAlike);
        byPoints();
    }

    struct One {
        const model::Entity* entity;
        Facts facts;
        std::optional<std::size_t> other{};
    };
    using Side = std::vector<One>;

    [[nodiscard]] const Side& here() const { return here_; }
    [[nodiscard]] const Side& there() const { return there_; }

private:
    static Side sideOf(const model::Document& document, std::span<const model::SpaceId> without) {
        Side out;
        out.reserve(document.entityCount());
        for (const auto& entity : document.entities()) {
            if (!std::ranges::contains(without, entity.space)) {
                out.push_back({&entity, Facts{entity.geometry}});
            }
        }
        return out;
    }

    void pair(std::size_t here, std::size_t there) {
        here_[here].other = there;
        there_[there].other = here;
    }

    template <typename Test>
    void byNumber(Test test) {
        const auto idOf = [](const One& one) { return one.entity->id; };
        for (std::size_t i = 0; i < there_.size(); ++i) {
            const auto found = std::ranges::lower_bound(here_, there_[i].entity->id, {}, idOf);
            if (found == here_.end() || idOf(*found) != there_[i].entity->id || found->other || there_[i].other) {
                continue;
            }
            if (found->entity->space == there_[i].entity->space && test(*found, there_[i])) {
                pair(static_cast<std::size_t>(found - here_.begin()), i);
            }
        }
    }

    void byShape() {
        PointMap places;
        for (std::size_t i = 0; i < here_.size(); ++i) {
            if (!here_[i].other) {
                places.add(here_[i].facts.place(), here_[i].entity->space, i);
            }
        }
        for (std::size_t i = 0; i < there_.size(); ++i) {
            const auto& one = there_[i];
            if (one.other) {
                continue;
            }
            std::optional<std::size_t> best;
            bool looks = false; // of two on each other the one that looks the same too
            places.visitAt(one.facts.place(), one.entity->space, [&](std::size_t at) {
                const auto& its = here_[at];
                if (looks || its.other || !its.facts.isSame(one.facts)) {
                    return;
                }
                looks = its.entity->layerId == one.entity->layerId && looksSame(*its.entity, *one.entity)
                    && model::isSameData(its.entity->data, one.entity->data);
                if (looks || !best) {
                    best = at;
                }
            });
            if (best) {
                pair(*best, i);
            }
        }
    }

    /// Two copies of one drawing give the same number to different new objects.
    static bool isAlike(const One& a, const One& b) {
        const auto& one = a.entity->geometry;
        const auto& other = b.entity->geometry;
        if (one.index() != other.index()) {
            return false;
        }
        if (const auto* text = std::get_if<geo::Text>(&one); text != nullptr && text->content == std::get<geo::Text>(other).content) {
            return true;
        }
        if (const auto* insert = std::get_if<model::Insert>(&one); insert != nullptr && insert->blockName() == std::get<model::Insert>(other).blockName()) {
            return true;
        }
        const auto boxA = a.entity->boundingBox();
        const auto boxB = b.entity->boundingBox();
        if (std::abs(boxA.width() - boxB.width()) <= kSame && std::abs(boxA.height() - boxB.height()) <= kSame) {
            return true;
        }
        const auto grips = model::computeGripPoints(other);
        return std::ranges::any_of(model::computeGripPoints(one), [&](const geo::Vec2& p) {
            return std::ranges::any_of(grips, [&](const geo::Vec2& q) { return geo::areClose(p, q, kSame); });
        });
    }

    void byPoints() {
        PointMap grips;
        std::vector<std::size_t> gripCount(here_.size(), 0);
        for (std::size_t i = 0; i < here_.size(); ++i) {
            if (here_[i].other) {
                continue;
            }
            const auto points = model::computeGripPoints(here_[i].entity->geometry);
            gripCount[i] = points.size();
            for (const auto& point : points) {
                grips.add(point, here_[i].entity->space, i);
            }
        }
        for (std::size_t i = 0; i < there_.size(); ++i) {
            if (there_[i].other) {
                continue;
            }
            const auto& entity = *there_[i].entity;
            const auto points = model::computeGripPoints(entity.geometry);
            std::map<std::size_t, std::size_t> common;
            for (const auto& point : points) {
                grips.visitAt(point, entity.space, [&](std::size_t at) {
                    if (!here_[at].other && here_[at].entity->geometry.index() == entity.geometry.index()) {
                        ++common[at];
                    }
                });
            }
            const auto best = std::ranges::max_element(common, {}, [](const auto& item) { return item.second; });
            if (best == common.end()) {
                continue;
            }
            // Neighbours have a corner or two in common, but no more.
            const bool enough = best->second * 3 >= std::max(points.size(), gripCount[best->first])
                || geo::areClose(there_[i].facts.place(), here_[best->first].facts.place(), kSame);
            if (enough) {
                pair(best->first, i);
            }
        }
    }

    Side here_;
    Side there_;
};

/// How far the object has only been moved; nullopt when it has another shape.
std::optional<double> movedBy(const Pairing::One& here, const Pairing::One& there) {
    const auto way = here.facts.place() - there.facts.place();
    if (Facts{model::translateGeometry(there.entity->geometry, way)}.isSame(here.facts)) {
        return way.length();
    }
    return std::nullopt;
}

bool isLocked(const model::Document& document, model::LayerId id) {
    const auto* layer = document.findLayer(id);
    return layer != nullptr && layer->locked;
}

// ---- layers and blocks ----

std::vector<std::string> otherLayers(const model::Document& here, const model::Document& there) {
    std::vector<std::string> out;
    const auto linetype = [](const model::Document& document, const model::Layer& layer) {
        const auto* its = document.findLinetype(layer.linetype);
        return its != nullptr ? its->name : std::string{};
    };
    for (const auto& layer : here.layers()) {
        const auto* other = there.findLayerByName(layer.name);
        if (other != nullptr
            && (!sameColor(layer.color, other->color) || layer.lineweight != other->lineweight || layer.printed != other->printed
                || linetype(here, layer) != linetype(there, *other))) {
            out.push_back(layer.name);
        }
    }
    return out;
}

bool sameContents(const model::Document& here, const model::BlockDefinition& a, const model::Document& there, const model::BlockDefinition& b) {
    const auto drawn = [](std::vector<model::Entity> parts) { // DXF keeps the order of drawing, not the numbers
        std::ranges::sort(parts, model::isDrawnBefore);
        return parts;
    };
    return geo::areClose(a.base, b.base, kSame) && std::ranges::equal(drawn(a.entities), drawn(b.entities), [&](const model::Entity& p, const model::Entity& q) {
               return p.color == q.color && layerName(here, p.layerId) == layerName(there, q.layerId)
                   && Facts{p.geometry}.isSame(Facts{q.geometry});
           });
}

std::vector<std::string> otherBlocks(const model::Document& here, const model::Document& there) {
    std::vector<std::string> out;
    for (const auto& block : here.blocks()) {
        const auto other = there.findBlock(block->name);
        if (other && !model::isReference(*block) && !sameContents(here, *block, there, *other)) {
            out.push_back(block->name);
        }
    }
    return out;
}

// ---- making the changes ----

class TakeOverCommand final : public Command {
public:
    std::vector<model::Layer> layers{};       ///< new ones
    std::vector<model::Linetype> linetypes{}; ///< new ones
    std::vector<model::DataSet> dataSets{};   ///< all of them
    std::vector<model::Entity> added{};
    std::vector<model::Entity> changed{};
    std::vector<model::EntityId> removed{};
    std::map<model::EntityId, model::EntityId> same{}; ///< there and here

    [[nodiscard]] std::string_view description() const noexcept override { return "COMPARE"; }

    void execute(model::Document& document) override {
        tables_ = TablesBefore{document};
        linetypesBefore_ = document.linetypes();
        if (!linetypes.empty()) {
            auto all = linetypesBefore_;
            all.insert(all.end(), linetypes.begin(), linetypes.end());
            document.setLinetypes(std::move(all));
        }
        if (!layers.empty()) {
            auto all = document.layers();
            all.insert(all.end(), layers.begin(), layers.end());
            document.setLayers(std::move(all), document.activeLayerId());
        }
        document.setDataSets(dataSets);
        gone_ = document.removeEntities(removed);
        before_.clear();
        for (const auto& entity : changed) {
            before_.push_back(*document.findEntity(entity.id));
            document.updateEntity(entity);
        }
        if (std::exchange(settled_, true)) {
            document.restoreEntities(added); // redo: the same ids as before
        } else {
            settle(document);
        }
    }

    void undo(model::Document& document) override {
        std::vector<model::EntityId> ids;
        std::ranges::transform(added, std::back_inserter(ids), &model::Entity::id);
        document.removeEntities(ids);
        for (const auto& entity : before_) {
            document.updateEntity(entity);
        }
        document.restoreEntities(gone_);
        tables_.restore(document);
        if (!linetypes.empty()) {
            document.setLinetypes(linetypesBefore_);
        }
    }

private:
    /// The first time: numbers for the new objects, and what each of them follows and tells about here.
    void settle(model::Document& document) {
        for (auto& entity : added) {
            const auto there = entity.id;
            entity.id = document.addEntity(entity.geometry, entity.layerId);
            document.updateEntity(entity);
            same.insert_or_assign(there, entity.id);
        }
        const auto finish = [&](model::Entity& entity) {
            if (model::hasFields(entity.geometry)) {
                model::redirectFields(entity.geometry, [&](model::EntityId id) {
                    const auto known = same.find(id);
                    return known != same.end() ? std::optional{known->second} : std::nullopt;
                });
            }
            if (model::isLinkedWhenDrawn(entity.geometry)) {
                entity.links = entity.links ? model::linksOf(document, entity) : nullptr;
            }
            document.updateEntity(entity);
            entity = *document.findEntity(entity.id);
        };
        std::ranges::for_each(added, finish);
        std::ranges::for_each(changed, finish);
    }

    TablesBefore tables_{};
    std::vector<model::Linetype> linetypesBefore_{};
    std::vector<model::Entity> before_{};
    std::vector<model::Entity> gone_{};
    bool settled_{false};
};

/// Those of the other drawing that this one lacks and the objects need.
void addTables(TakeOverCommand& command, const model::Document& here, const model::Document& other) {
    command.dataSets = here.dataSets();
    std::vector<model::LinetypeId> linetypes;
    const auto use = [&](const model::Entity& entity) {
        linetypes.push_back(entity.linetype);
        if (entity.data) {
            model::addDataSets(command.dataSets, other.dataSets(), *entity.data);
        }
        const auto* layer = other.findLayer(entity.layerId);
        if (layer != nullptr && here.findLayer(layer->id) == nullptr && !std::ranges::contains(command.layers, layer->id, &model::Layer::id)) {
            command.layers.push_back(*layer);
            linetypes.push_back(layer->linetype);
        }
        if (const auto* line = std::get_if<model::Multiline>(&entity.geometry)) {
            std::ranges::transform(line->style.elements, std::back_inserter(linetypes), &model::MultilineElement::linetype);
        }
    };
    const auto useWithContents = [&](const auto& self, const model::Entity& entity) -> void {
        use(entity);
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        if (insert != nullptr && insert->block && !here.findBlock(insert->block->name)) {
            std::ranges::for_each(insert->block->entities, [&](const auto& part) { self(self, part); });
        }
    };
    std::ranges::for_each(command.added, [&](const auto& entity) { useWithContents(useWithContents, entity); });
    std::ranges::for_each(command.changed, [&](const auto& entity) { useWithContents(useWithContents, entity); });
    for (const auto& linetype : other.linetypes()) {
        if (here.findLinetype(linetype.id) == nullptr && std::ranges::contains(linetypes, linetype.id)) {
            command.linetypes.push_back(linetype);
        }
    }
}

} // namespace

Comparison compareDrawings(const model::Document& here, const model::Document& there) {
    auto prepared = inTermsOf(here, there);
    const Pairing pairs{here, prepared};
    Comparison out;
    out.sheets = std::move(prepared.sheets);
    out.layers = otherLayers(here, there);
    out.blocks = otherBlocks(here, there);
    for (const auto& one : pairs.there()) {
        const auto& entity = *one.entity;
        if (!one.other) {
            Change change{.kind = Difference::Added, .space = entity.space, .there = entity.id, .area = entity.boundingBox()};
            change.locked = isLocked(here, entity.layerId);
            out.changes.push_back(change);
            continue;
        }
        const auto& its = pairs.here()[*one.other];
        const auto& mine = *its.entity;
        out.same.emplace(entity.id, mine.id);
        const bool sameShape = one.facts.isSame(its.facts);
        Change change{.kind = Difference::Changed, .space = mine.space, .here = mine.id, .there = entity.id};
        change.layer = entity.layerId != mine.layerId;
        change.look = !looksSame(entity, mine);
        change.data = !model::isSameData(entity.data, mine.data);
        if (sameShape && !change.layer && !change.look && !change.data) {
            continue;
        }
        if (!sameShape) {
            change.moved = movedBy(its, one);
            change.shape = !change.moved;
        }
        change.area = mine.boundingBox();
        change.area.expandToInclude(entity.boundingBox());
        change.locked = isLocked(here, mine.layerId) || isLocked(here, entity.layerId);
        out.changes.push_back(change);
    }
    for (const auto& one : pairs.here()) {
        if (!one.other) {
            const auto& entity = *one.entity;
            Change change{.kind = Difference::Removed, .space = entity.space, .here = entity.id, .area = entity.boundingBox()};
            change.locked = isLocked(here, entity.layerId);
            out.changes.push_back(change);
        }
    }
    std::ranges::stable_sort(out.changes, {}, &Change::kind);
    out.other = std::make_shared<const model::Document>(std::move(prepared.document));
    return out;
}

std::unique_ptr<Command> takeOver(const model::Document& here, const Comparison& comparison, std::span<const Change> chosen) {
    auto command = std::make_unique<TakeOverCommand>();
    for (const auto& change : chosen) {
        const auto* mine = here.findEntity(change.here);
        const auto* theirs = comparison.other->findEntity(change.there);
        if (change.locked) {
            continue;
        }
        if (change.kind == Difference::Removed) {
            command->removed.push_back(change.here);
            continue;
        }
        if (theirs == nullptr || (change.kind == Difference::Changed && mine == nullptr)) {
            continue;
        }
        auto entity = *theirs;
        entity.drawKey = mine != nullptr ? mine->drawKey : 0;
        entity.group = mine != nullptr ? mine->group : nullptr;
        entity.hiddenIn = mine != nullptr ? mine->hiddenIn : 0;
        if (mine == nullptr) {
            command->added.push_back(std::move(entity));
            continue;
        }
        entity.id = mine->id;
        entity.ordered = mine->ordered;
        if (!model::isLinkedWhenDrawn(entity.geometry)) {
            entity.links = mine->links;
        }
        command->changed.push_back(std::move(entity));
    }
    if (command->added.empty() && command->changed.empty() && command->removed.empty()) {
        return nullptr;
    }
    addTables(*command, here, *comparison.other);
    command->same = comparison.same;
    return command;
}

} // namespace pongocad::core::commands
