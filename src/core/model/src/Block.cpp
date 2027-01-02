#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Block.hpp>

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/ConstraintSolver.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <utility>

#include <pongocad/core/model/Names.hpp>

namespace pongocad::core::model {

namespace {

namespace geo = geometry;

constexpr LayerId kLayerZero{1};

/// The ellipse an ellipse becomes when x and y grow by different factors.
template <typename Stretch>
geo::Ellipse stretched(const geo::Ellipse& ellipse, Stretch stretch) {
    // Two conjugate radii; turning the parameter by `turn` makes them the axes.
    const geo::Vec2 u = stretch(ellipse.majorAxis);
    const geo::Vec2 v = stretch(ellipse.minorAxis());
    const double turn = 0.5 * std::atan2(2.0 * u.dot(v), u.lengthSquared() - v.lengthSquared());
    const geo::Vec2 major = u * std::cos(turn) + v * std::sin(turn);
    const geo::Vec2 minor = v * std::cos(turn) - u * std::sin(turn);
    geo::Ellipse out{stretch(ellipse.center), major, minor.length() / major.length(), {}, {}};
    if (!ellipse.isFull()) {
        const auto by = geo::Angle::fromRadians(turn);
        out.startParam = (ellipse.startParam - by).normalizedTwoPi();
        out.endParam = (ellipse.endParam - by).normalizedTwoPi();
    }
    return out.normalized();
}

/// A polyline cannot hold elliptical arcs: each becomes a chain of round ones.
template <typename Stretch>
geo::Polyline stretched(const geo::Polyline& polyline, Stretch stretch) {
    geo::Polyline out;
    out.closed = polyline.closed;
    const std::size_t n = polyline.vertices.size();
    // The width grows the same everywhere, as if both ways by the same factor.
    const double grown = std::sqrt(std::abs(stretch(geo::Vec2{1.0, 0.0}).cross(stretch(geo::Vec2{0.0, 1.0}))));
    for (std::size_t i = 0; i < n; ++i) {
        const auto& v = polyline.vertices[i];
        const auto& next = polyline.vertices[(i + 1) % n];
        const auto arc = i < polyline.segmentCount() ? geo::bulgeToArc(v.position, next.position, v.bulge) : std::nullopt;
        if (!arc) {
            out.vertices.emplace_back(stretch(v.position), 0.0, v.startWidth * grown, v.endWidth * grown);
            continue;
        }
        const double start = (v.position - arc->center).angle().radians();
        const double sweep = 4.0 * std::atan(v.bulge); // negative when clockwise
        const int pieces = std::max(2, static_cast<int>(std::ceil(32.0 * std::abs(sweep) / geo::kTwoPi)));
        std::vector<double> params;
        for (int k = 0; k <= pieces; ++k) {
            params.push_back(static_cast<double>(k) / pieces);
        }
        const auto chain = geo::arcChain(std::move(params), {}, false, [&](double t) {
            return stretch(arc->center + geo::Vec2::fromPolar(arc->radius, geo::Angle::fromRadians(start + sweep * t)));
        });
        const auto widthAt = [&](std::size_t k) {
            return grown * std::lerp(v.startWidth, v.endWidth, static_cast<double>(k) / static_cast<double>(chain.vertices.size() - 1));
        };
        for (std::size_t k = 0; k + 1 < chain.vertices.size(); ++k) {
            out.vertices.emplace_back(chain.vertices[k].position, chain.vertices[k].bulge, widthAt(k), widthAt(k + 1));
        }
    }
    return out;
}

/// `geom` with x multiplied by sx and y by sy, both positive. Nothing for a
/// turned insert, which would have to be slanted.
std::optional<EntityGeometry> stretchGeometry(const EntityGeometry& geom, double sx, double sy) {
    const auto stretch = [=](const geo::Vec2& p) { return geo::Vec2{p.x * sx, p.y * sy}; };
    return std::visit(
        [&](const auto& item) -> std::optional<EntityGeometry> {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                return geo::LineSegment{stretch(item.start), stretch(item.end)};
            } else if constexpr (std::is_same_v<T, geo::Circle>) {
                return stretched(geo::Ellipse{item.center, {item.radius, 0.0}, 1.0, {}, {}}, stretch);
            } else if constexpr (std::is_same_v<T, geo::Arc>) {
                return stretched(
                    geo::Ellipse{item.center, {item.radius, 0.0}, 1.0, item.startAngle, item.endAngle}, stretch
                );
            } else if constexpr (std::is_same_v<T, geo::Ellipse> || std::is_same_v<T, geo::Polyline>) {
                return stretched(item, stretch);
            } else if constexpr (std::is_same_v<T, geo::ConstructionLine>) {
                return geo::ConstructionLine{stretch(item.base), stretch(item.direction).normalized(), item.ray};
            } else if constexpr (std::is_same_v<T, geo::Point>) {
                return geo::Point{stretch(item.position)};
            } else if constexpr (std::is_same_v<T, geo::Spline>) {
                return item.transformed(stretch);
            } else if constexpr (std::is_same_v<T, geo::Hatch>) {
                auto out = item;
                for (auto& loop : out.loops) {
                    loop = stretched(loop, stretch);
                }
                out.origin = stretch(item.origin);
                out.scale *= std::sqrt(sx * sy); // the pattern itself is not slanted
                return out;
            } else if constexpr (std::is_same_v<T, geo::Region>) {
                auto out = item;
                for (auto& loop : out.loops) {
                    loop = stretched(loop, stretch);
                }
                return out;
            } else if constexpr (std::is_same_v<T, geo::Leader>) {
                auto out = item.withPointsMoved(stretch);
                out.rotation = stretch(geo::Vec2::fromPolar(1.0, item.rotation)).angle().normalizedTwoPi();
                return out;
            } else if constexpr (std::is_same_v<T, geo::Dimension>) {
                auto out = item;
                for (auto* p : {&out.first, &out.second, &out.vertex, &out.linePoint}) {
                    *p = stretch(*p);
                }
                for (auto& gap : out.breaks) {
                    gap = {stretch(gap.start), stretch(gap.end)};
                }
                out.rotation = stretch(geo::Vec2::fromPolar(1.0, item.rotation)).angle().normalizedTwoPi();
                return out;
            } else if constexpr (std::is_same_v<T, geo::Text>) {
                auto out = item;
                const auto along = stretch(geo::Vec2::fromPolar(1.0, item.rotation));
                const double up = sx * sy / along.length();
                out.position = stretch(item.position);
                out.rotation = along.angle().normalizedTwoPi();
                out.height *= up;
                out.columnWidth *= along.length();
                for (auto& run : out.runs) {
                    if (run.format.widthFactor) {
                        *run.format.widthFactor *= along.length() / up;
                    }
                }
                out.setWidthFactor(item.shownWidthFactor() * along.length() / up);
                return out;
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withPointsMoved(stretch);
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return item; // never inside a block
            } else if constexpr (std::is_same_v<T, geo::Table> || std::is_same_v<T, Multiline>) {
                return std::nullopt; // partsOf() gives its picture instead
            } else {
                static_assert(std::is_same_v<T, Insert>);
                const auto along = geo::Vec2::fromPolar(1.0, item.rotation);
                auto out = item;
                out.position = stretch(item.position);
                if (geo::isZero(along.y)) {
                    out.scaleX *= sx;
                    out.scaleY *= sy;
                } else if (geo::isZero(along.x)) {
                    out.scaleX *= sy;
                    out.scaleY *= sx;
                } else {
                    return std::nullopt;
                }
                return out;
            }
        },
        geom
    );
}

/// An object of the block where `insert` puts it.
std::optional<EntityGeometry> placed(const EntityGeometry& geom, const Insert& insert) {
    const geo::Vec2 origin{};
    const double sx = std::abs(insert.scaleX);
    const double sy = std::abs(insert.scaleY);
    auto out = translateGeometry(geom, insert.block->base * -1.0);
    if (insert.scaleX < 0.0 && insert.scaleY < 0.0) {
        out = rotateGeometry(out, origin, geo::Angle::fromRadians(geo::kPi));
    } else if (insert.scaleX < 0.0) {
        out = mirrorGeometry(out, origin, {0.0, 1.0});
    } else if (insert.scaleY < 0.0) {
        out = mirrorGeometry(out, origin, {1.0, 0.0});
    }
    if (!geo::isClose(sx, sy)) {
        auto stretched = stretchGeometry(out, sx, sy);
        if (!stretched) {
            return std::nullopt;
        }
        out = std::move(*stretched);
    } else if (!geo::isClose(sx, 1.0)) {
        out = scaleGeometry(out, origin, sx);
    }
    if (!geo::isZero(insert.rotation.radians())) {
        out = rotateGeometry(out, origin, insert.rotation);
    }
    return translateGeometry(out, insert.position);
}

/// A dimension or leader as it looks: scaled with its block it still shows the size it
/// was drawn with, as in AutoCAD.
std::vector<EntityGeometry> pictureOf(geo::DimensionParts drawn) {
    std::vector<EntityGeometry> out;
    out.insert(out.end(), drawn.lines.begin(), drawn.lines.end());
    out.insert(out.end(), drawn.arcs.begin(), drawn.arcs.end());
    for (const auto& [tip, left, right] : drawn.arrows) {
        geo::Polyline outline;
        outline.vertices = {tip, left, right};
        outline.closed = true;
        geo::Hatch arrow;
        arrow.pattern = *geo::findHatchPattern("SOLID");
        arrow.loops = {std::move(outline)};
        out.emplace_back(std::move(arrow));
    }
    if (!drawn.text.content.empty()) {
        out.emplace_back(std::move(drawn.text));
    }
    return out;
}

/// What the part takes from the insert that draws it.
void takeLook(Entity& part, const Entity& insert) {
    part.id = insert.id;
    if (part.layerId == kLayerZero) {
        part.layerId = insert.layerId;
    }
    if (part.color.byBlock) {
        part.color = insert.color;
    }
}

/// What stands in an insert for the text that defines an attribute; nullopt
/// when nothing is to be seen.
std::optional<geo::Text> shownAttribute(const Insert& insert, const geo::Text& definition) {
    const auto& value = attributeValue(insert, definition);
    if (definition.attribute->hidden || value.find_first_not_of(' ') == std::string::npos) {
        return std::nullopt;
    }
    auto out = definition;
    out.attribute.reset();
    out.setContent(value);
    return out;
}

} // namespace

bool isValidBlockName(std::string_view name) noexcept {
    return !name.empty() && name.find_first_of("<>/\\\":;?*|,=`") == std::string_view::npos;
}

bool isValidAttributeTag(std::string_view tag) noexcept {
    return !tag.empty() && std::ranges::none_of(tag, [](char c) { return static_cast<unsigned char>(c) <= ' '; });
}

std::vector<const geometry::Text*> attributesOf(const BlockDefinition& block) {
    std::vector<const geo::Text*> out;
    for (const auto& entity : block.entities) {
        if (const auto* text = std::get_if<geo::Text>(&entity.geometry); text != nullptr && text->attribute && !block.hides(entity)) {
            out.push_back(text);
        }
    }
    return out;
}

const std::string& attributeValue(const Insert& insert, const geometry::Text& definition) noexcept {
    const auto it = std::ranges::find_if(insert.attributes, [&](const auto& a) { return sameName(a.tag, definition.content); });
    return it != insert.attributes.end() ? it->value : definition.attribute->defaultValue;
}

void setAttributeValue(Insert& insert, std::string_view tag, std::string value) {
    const auto it = std::ranges::find_if(insert.attributes, [&](const auto& a) { return sameName(a.tag, tag); });
    if (it != insert.attributes.end()) {
        it->value = std::move(value);
    } else {
        insert.attributes.push_back(AttributeValue{std::string{tag}, std::move(value)});
    }
}

double insertScale(const BlockDefinition& block, const DrawingUnits& drawing) noexcept {
    return insertScale(DrawingUnits{.insertUnit = block.traits.insertUnit}, drawing);
}

namespace {

/// Smaller blocks are looked through as quickly without it.
constexpr std::size_t kIndexed = 500;

void addIndex(BlockDefinition& block) {
    if (block.entities.size() < kIndexed) {
        return;
    }
    constexpr double kFar = std::numeric_limits<double>::infinity();
    std::vector<geo::BoundingBox> bounds;
    bounds.reserve(block.entities.size());
    bool plain = !block.endless;
    geo::BoundingBox all;
    for (const auto& entity : block.entities) {
        const auto* text = std::get_if<geo::Text>(&entity.geometry);
        if (text != nullptr && text->attribute) { // each insert shows another one
            bounds.push_back({{-kFar, -kFar}, {kFar, kFar}});
            plain = false;
            continue;
        }
        bounds.push_back(searchBounds(entity.geometry));
        if (block.hides(entity)) {
            continue;
        }
        all.expandToInclude(entity.boundingBox());
    }
    const double side = std::max(all.width(), all.height()) / std::sqrt(static_cast<double>(bounds.size()));
    auto index = std::make_shared<index::SpatialIndex>(std::isfinite(side) && side > 0.0 ? side : index::SpatialIndex::kDefaultCellSize);
    for (std::size_t i = 0; i < bounds.size(); ++i) {
        index->insert(i, bounds[i]);
    }
    block.index = std::move(index);
    if (plain) {
        block.box = all;
    }
}

} // namespace

BlockPtr makeBlock(std::string name, const geometry::Vec2& base, std::vector<Entity> entities, BlockTraits traits) {
    auto block = std::make_shared<BlockDefinition>();
    block->name = std::move(name);
    block->base = base;
    block->traits = std::move(traits);
    block->entities = std::move(entities);
    // All inserts show the same letters, and the objects are another drawing's.
    std::ranges::for_each(block->entities, dropFields, &Entity::geometry);
    const auto looks = block->traits.behavior.looks.bits();
    block->traits.behavior.changeLooks(looks, 0, 0);
    if (auto& behavior = block->traits.behavior; behavior.ties()) {
        std::map<EntityId, EntityId> renumbered;
        for (const auto& entity : block->entities) {
            renumbered.try_emplace(entity.id, EntityId{renumbered.size() + 1});
        }
        const auto rename = [&](std::vector<ConstraintPlace>& places) {
            for (auto& place : places) {
                const auto it = renumbered.find(place.object);
                place.object = it != renumbered.end() ? it->second : EntityId{};
            }
        };
        std::ranges::for_each(behavior.constraints, rename, &BlockConstraint::places);
        for (auto& p : behavior.parameters) {
            if (p.measure) {
                rename(p.measure->places);
            }
        }
    }
    std::uint64_t id = 1;
    for (auto& entity : block->entities) {
        entity.hiddenIn &= looks;
        entity.id = EntityId{id++};
        entity.space = {};
        entity.links.reset(); // the ids have changed
        entity.group.reset();
        entity.drawKey = 0;
        block->endless = block->endless || std::holds_alternative<geo::ConstructionLine>(entity.geometry);
        std::size_t parts = 1;
        if (const auto* insert = std::get_if<Insert>(&entity.geometry); insert != nullptr && insert->block) {
            parts = insert->block->partCount;
            block->depth = std::max(block->depth, insert->block->depth + 1);
            block->endless = block->endless || insert->block->endless;
        }
        constexpr auto kMost = std::numeric_limits<std::size_t>::max();
        block->partCount = parts > kMost - block->partCount ? kMost : block->partCount + parts;
    }
    if (auto& behavior = block->traits.behavior; behavior.ties()) {
        const EntityLookup find = [&](EntityId wanted) -> const Entity* {
            return wanted.value >= 1 && wanted.value < id ? &block->entities[wanted.value - 1] : nullptr;
        };
        dropBroken(behavior, find);
        measureAll(behavior, find);
    }
    addIndex(*block);
    return block;
}

bool usesBlock(const BlockDefinition& block, std::string_view name) noexcept {
    return std::ranges::any_of(block.entities, [&](const Entity& e) {
        const auto* insert = std::get_if<Insert>(&e.geometry);
        return insert != nullptr && insert->block
            && (sameName(insert->block->name, name) || (insert->block->traits.file.empty() && usesBlock(*insert->block, name)));
    });
}

namespace {

/// `area` as seen from inside the block.
geo::BoundingBox areaInBlock(const Insert& insert, const geo::BoundingBox& area) {
    geo::BoundingBox out;
    for (const auto& corner : {area.min, geo::Vec2{area.max.x, area.min.y}, area.max, geo::Vec2{area.min.x, area.max.y}}) {
        out.expandToInclude(insert.toBlock(corner));
    }
    return out;
}

geo::BoundingBox common(const geo::BoundingBox& a, const geo::BoundingBox& b) {
    return {{std::max(a.min.x, b.min.x), std::max(a.min.y, b.min.y)}, {std::min(a.max.x, b.max.x), std::min(a.max.y, b.max.y)}};
}

using Place = std::tuple<std::int64_t, std::int64_t, std::uint64_t>;

struct PlaceHash {
    [[nodiscard]] std::size_t operator()(const Place& place) const noexcept {
        constexpr std::uint64_t kMix = 0x9E3779B97F4A7C15U;
        const auto& [x, y, look] = place;
        auto out = static_cast<std::uint64_t>(x) * kMix;
        out = (out ^ (out >> 32U) ^ static_cast<std::uint64_t>(y)) * kMix;
        return static_cast<std::size_t>((out ^ (out >> 32U) ^ look) * kMix >> 16U);
    }
};

/// Where a part smaller than `pixel` lies and what it looks like; nullopt for those that always count.
std::optional<Place> speckOf(const Entity& part, double pixel) {
    const auto& geometry = part.geometry;
    if (std::holds_alternative<geo::Point>(geometry) || std::holds_alternative<geo::ConstructionLine>(geometry)
        || std::holds_alternative<RasterImage>(geometry) || std::holds_alternative<Insert>(geometry)) {
        return std::nullopt;
    }
    if (const auto* text = std::get_if<geo::Text>(&geometry); text != nullptr && text->attribute) {
        return std::nullopt; // each insert shows another one
    }
    const auto box = searchBounds(geometry);
    if (!(std::max(box.width(), box.height()) < pixel)) {
        return std::nullopt;
    }
    const auto at = box.center() / pixel;
    constexpr double kCountable = 1e15; // beyond it squares have no numbers of their own
    if (!(std::abs(at.x) < kCountable && std::abs(at.y) < kCountable)) {
        return std::nullopt;
    }
    const auto& color = part.color;
    const std::uint64_t look = (part.layerId.value << 32U) ^ (std::uint64_t{color.r} << 24U) ^ (std::uint64_t{color.g} << 16U)
        ^ (std::uint64_t{color.b} << 8U) ^ (color.byLayer ? 2U : 0U) ^ (color.byBlock ? 1U : 0U);
    return Place{static_cast<std::int64_t>(std::floor(at.x)), static_cast<std::int64_t>(std::floor(at.y)), look};
}

ClippedParts collectParts(const Entity& entity, const geo::BoundingBox* area, double pixel = 0.0, CoarseBlocks* coarse = nullptr) {
    ClippedParts out;
    const auto* insert = std::get_if<Insert>(&entity.geometry);
    if (insert == nullptr || !insert->block) {
        return out;
    }
    const bool scaled = !geo::isClose(std::abs(insert->scaleX), 1.0) || !geo::isClose(std::abs(insert->scaleY), 1.0);
    const bool clipped = insert->isClipped();
    if (clipped) {
        out.clips.push_back({insert->clipOutline()});
    }
    std::size_t clip = out.clips.size(); // of the part being added
    const auto add = [&](const Entity& part, const EntityGeometry& geometry) {
        if (clipped && !geo::outlineTouchesBox(insert->clip.outline, searchBounds(geometry))) {
            return;
        }
        Entity copy{part.id, part.layerId, part.color, *placed(geometry, *insert),
                    part.linetype, part.lineweight, part.linetypeScale, {}};
        copy.ordered = part.ordered;
        takeLook(copy, entity);
        out.entities.push_back(std::move(copy));
        out.clipOf.push_back(clip);
    };
    const auto addPart = [&](const Entity& part) {
        const auto* text = std::get_if<geo::Text>(&part.geometry);
        if (text != nullptr && text->attribute) {
            if (const auto shown = shownAttribute(*insert, *text)) {
                add(part, *shown);
            }
            return;
        }
        const auto* table = std::get_if<geo::Table>(&part.geometry);
        if (table != nullptr && !geo::isClose(std::abs(insert->scaleX), std::abs(insert->scaleY))) {
            const auto drawn = table->parts();
            std::ranges::for_each(drawn.lines, [&](const auto& line) { add(part, line); });
            std::ranges::for_each(drawn.texts, [&](const auto& cell) { add(part, cell); });
            return;
        }
        if (std::holds_alternative<Multiline>(part.geometry) && !geo::isClose(std::abs(insert->scaleX), std::abs(insert->scaleY))) {
            std::ranges::for_each(multilinePieces(part, true), [&](const auto& piece) { add(piece, piece.geometry); });
            return;
        }
        const auto* dimension = std::get_if<geo::Dimension>(&part.geometry);
        const auto* leader = std::get_if<geo::Leader>(&part.geometry);
        if (scaled && (dimension != nullptr || leader != nullptr)) {
            for (const auto& piece : pictureOf(dimension != nullptr ? dimension->parts() : leader->parts())) {
                add(part, piece);
            }
        } else {
            add(part, part.geometry);
        }
    };
    const auto& contents = insert->block->entities;
    pixel /= std::max(std::abs(insert->scaleX), std::abs(insert->scaleY)); // as seen from inside the block
    auto inside = area != nullptr ? areaInBlock(*insert, *area) : geo::BoundingBox{};
    if (clipped) {
        const auto seen = geo::BoundingBox::fromPoints(insert->clip.outline);
        inside = area != nullptr ? common(inside, seen) : seen;
        if (!inside.isValid()) {
            return out;
        }
        area = &inside;
    }
    const auto addAny = [&](const Entity& part) {
        if (insert->block->hides(part)) {
            return;
        }
        if (std::holds_alternative<Insert>(part.geometry)) {
            const auto nested = collectParts(part, area != nullptr ? &inside : nullptr, pixel, coarse);
            const auto own = clip;
            const auto known = out.clips.size();
            for (const auto& inner : nested.clips) {
                auto outline = inner.outline;
                std::ranges::transform(outline, outline.begin(), [&](const geo::Vec2& p) { return insert->toDrawing(p); });
                out.clips.push_back({std::move(outline), inner.outer == 0 ? own : known + inner.outer});
            }
            for (std::size_t i = 0; i < nested.entities.size(); ++i) {
                clip = nested.clipOf[i] == 0 ? own : known + nested.clipOf[i];
                addPart(nested.entities[i]);
            }
            clip = own;
        } else {
            addPart(part);
        }
    };
    const auto* look = coarse != nullptr ? coarse->lookOf(insert->block, pixel) : nullptr;
    const auto addAt = [&](std::size_t at) {
        const auto detail = look != nullptr ? look->parts[at] : CoarseBlocks::Detail::Whole;
        if (detail == CoarseBlocks::Detail::Whole) {
            addAny(contents[at]);
        } else if (detail == CoarseBlocks::Detail::Speck) {
            const auto middle = searchBounds(contents[at].geometry).center();
            const geo::Vec2 half{look->speck / 2.0, 0.0};
            add(contents[at], geo::LineSegment{middle - half, middle + half});
        }
    };
    if (area != nullptr && insert->block->index) {
        std::ranges::for_each(insert->block->index->query(inside), addAt);
    } else {
        if (look == nullptr) {
            out.entities.reserve(contents.size());
            out.clipOf.reserve(contents.size());
        }
        for (std::size_t at = 0; at < contents.size(); ++at) {
            addAt(at);
        }
    }
    return out;
}

/// Calls visit(part, shows) with a function that tells whether a point of the
/// part can be seen.
template <typename Visit>
void eachPart(const ClippedParts& parts, Visit visit) {
    for (std::size_t i = 0; i < parts.entities.size(); ++i) {
        visit(parts.entities[i], [&](const geo::Vec2& point) { return parts.shows(parts.clipOf[i], point); });
    }
}

template <typename Visit>
void eachPart(const Insert& insert, Visit visit) {
    Entity whole;
    whole.geometry = insert;
    eachPart(collectParts(whole, nullptr), visit);
}

/// The nearest part of a block with an index, looked for in growing squares.
template <typename Visit>
bool visitNearest(const Insert& insert, const geo::Vec2& point, Visit distanceOf) {
    if (!insert.block || !insert.block->index || insert.block->endless || !insert.block->box.isValid()) {
        return false;
    }
    Entity whole;
    whole.geometry = insert;
    const auto box = insert.boundingBox();
    const double far = point.distanceTo(box.center()) + box.width() + box.height();
    for (double reach = far / 1024.0; reach < far; reach *= 4.0) {
        double nearest = std::numeric_limits<double>::infinity();
        const geo::BoundingBox near{point - geo::Vec2{reach, reach}, point + geo::Vec2{reach, reach}};
        eachPart(collectParts(whole, &near), [&](const Entity& part, const auto& shows) {
            nearest = std::min(nearest, distanceOf(part, shows));
        });
        if (nearest <= reach) {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<Entity> partsOf(const Entity& entity) {
    return collectParts(entity, nullptr).entities;
}

std::vector<Entity> partsNear(const Entity& entity, const geometry::BoundingBox& area) {
    return collectParts(entity, &area).entities;
}

ClippedParts clippedPartsNear(const Entity& entity, const geometry::BoundingBox& area) {
    return collectParts(entity, &area);
}

ClippedParts clippedPartsNear(const Entity& entity, const geometry::BoundingBox& area, double pixel, CoarseBlocks& coarse) {
    return collectParts(entity, &area, pixel, pixel > 0.0 ? &coarse : nullptr);
}

const CoarseBlocks::Look* CoarseBlocks::lookOf(const BlockPtr& block, double pixel) {
    constexpr std::size_t kFew = 8; // not worth looking through
    if (block->entities.size() < kFew || !(pixel > 0.0) || !std::isfinite(pixel)) {
        return nullptr;
    }
    // In steps, so that inserts of many scales share a list. Rounded down, so nothing larger than a pixel is lost.
    const int step = static_cast<int>(std::floor(2.0 * std::log2(pixel)));
    const auto [found, isNew] = known_.try_emplace({block, step});
    if (isNew) {
        const double size = std::exp2(step / 2.0);
        std::unordered_map<Place, std::size_t, PlaceHash> first;
        auto& look = found->second;
        look.speck = size;
        look.parts.resize(block->entities.size(), Detail::Whole);
        for (std::size_t i = 0; i < block->entities.size(); ++i) {
            const auto place = block->hides(block->entities[i]) ? std::nullopt : speckOf(block->entities[i], size);
            if (!place) {
                continue;
            }
            if (const auto [before, isFirst] = first.try_emplace(*place, i); !isFirst) {
                look.parts[before->second] = Detail::Speck;
                look.parts[i] = Detail::LeftOut;
            }
        }
    }
    return &found->second;
}

bool ClippedParts::shows(std::size_t clip, const geometry::Vec2& point) const noexcept {
    for (; clip != 0; clip = clips[clip - 1].outer) {
        if (!geo::isInsideOutline(clips[clip - 1].outline, point)) {
            return false;
        }
    }
    return true;
}

std::vector<Entity> attributeTextsOf(const Entity& entity) {
    std::vector<Entity> out;
    const auto* insert = std::get_if<Insert>(&entity.geometry);
    if (insert == nullptr || !insert->block) {
        return out;
    }
    for (const auto& part : insert->block->entities) {
        const auto* definition = std::get_if<geo::Text>(&part.geometry);
        if (definition == nullptr || !definition->attribute || insert->block->hides(part)) {
            continue;
        }
        auto text = *definition;
        text.setContent(attributeValue(*insert, *definition));
        auto copy = part;
        copy.geometry = *placed(text, *insert); // texts take any scale
        copy.space = entity.space;
        copy.ordered = part.ordered;
        copy.hiddenIn = 0;
        takeLook(copy, entity);
        out.push_back(std::move(copy));
    }
    return out;
}

std::vector<Entity> multilinePieces(const Entity& entity, bool withFill) {
    std::vector<Entity> out;
    const auto* line = std::get_if<Multiline>(&entity.geometry);
    if (line == nullptr) {
        return out;
    }
    const auto drawn = line->pieces();
    if (withFill && line->style.fill && !drawn.fill.empty()) {
        for (const auto& outline : drawn.fill) {
            out.push_back(entity);
            out.back().color = *line->style.fill;
            out.back().geometry = geo::Hatch{.loops = {outline}, .pattern = {.name = "SOLID"}};
        }
    }
    for (const auto& piece : drawn.lines) {
        out.push_back(entity);
        auto& part = out.back();
        const auto& look = line->style.elements[piece.element];
        part.color = look.color.byLayer ? entity.color : look.color;
        part.linetype = look.linetype.isByLayer() ? entity.linetype : look.linetype;
        std::visit([&](const auto& shape) { part.geometry = shape; }, piece.shape);
    }
    return out;
}

std::vector<Entity> explodeEntity(const Entity& entity) {
    if (std::holds_alternative<Multiline>(entity.geometry)) {
        return multilinePieces(entity, false);
    }
    std::vector<Entity> out;
    const auto* insert = std::get_if<Insert>(&entity.geometry);
    if (insert == nullptr) {
        for (auto& geometry : explodeGeometry(entity.geometry)) {
            out.push_back(entity);
            out.back().geometry = std::move(geometry);
        }
        return out;
    }
    if (!insert->block || !insert->block->traits.explodable) {
        return out;
    }
    const auto add = [&](const Entity& part) {
        if (auto geometry = placed(part.geometry, *insert)) {
            out.push_back(part);
            out.back().geometry = std::move(*geometry);
            out.back().hiddenIn = 0;
            return true;
        }
        return false;
    };
    for (const auto& part : insert->block->entities) {
        if (insert->block->hides(part)) {
            continue;
        }
        if (const auto* text = std::get_if<geo::Text>(&part.geometry); text != nullptr && text->attribute) {
            if (const auto shown = shownAttribute(*insert, *text)) {
                auto plain = part;
                plain.geometry = *shown;
                add(plain);
            }
            continue;
        }
        if (!add(part)) {
            const bool several = std::holds_alternative<Multiline>(part.geometry);
            for (const auto& piece : several ? multilinePieces(part, false) : partsOf(part)) {
                add(piece);
            }
        }
    }
    return out;
}

const std::string& Insert::blockName() const noexcept {
    static const std::string kNone;
    return block ? block->name : kNone;
}

geometry::Vec2 Insert::toDrawing(const geometry::Vec2& inBlock) const noexcept {
    const auto p = inBlock - block->base;
    return position + geo::Vec2{p.x * scaleX, p.y * scaleY}.rotated(rotation);
}

geometry::Vec2 Insert::toBlock(const geometry::Vec2& inDrawing) const noexcept {
    const auto p = (inDrawing - position).rotated(geo::Angle::fromRadians(-rotation.radians()));
    return geo::Vec2{p.x / scaleX, p.y / scaleY} + block->base;
}

std::vector<geometry::Vec2> Insert::clipOutline() const {
    auto out = clip.outline;
    std::ranges::transform(out, out.begin(), [this](const geo::Vec2& p) { return toDrawing(p); });
    return out;
}

geometry::BoundingBox Insert::boundingBox() const noexcept {
    geo::BoundingBox box;
    if (isClipped()) {
        auto whole = *this;
        whole.clip = {};
        const auto seen = geo::BoundingBox::fromPoints(clipOutline());
        const auto both = common(whole.boundingBox(), seen);
        return both.isValid() ? both : seen;
    }
    // A turned box would be larger than its contents; that is good enough for
    // a reference, whose contents may be a whole map.
    const auto along = geo::Vec2::fromPolar(1.0, rotation);
    if (block && block->box.isValid() && (geo::isZero(along.x) || geo::isZero(along.y) || !block->traits.file.empty())) {
        const auto& own = block->box;
        for (const auto& corner : {own.min, geo::Vec2{own.max.x, own.min.y}, own.max, geo::Vec2{own.min.x, own.max.y}}) {
            box.expandToInclude(toDrawing(corner));
        }
        return box;
    }
    eachPart(*this, [&](const Entity& part, const auto& /*shows*/) { box.expandToInclude(part.boundingBox()); });
    if (!box.isValid()) {
        box.expandToInclude(position);
    }
    return box;
}

geometry::Vec2 Insert::closestPoint(const geometry::Vec2& point) const noexcept {
    geo::Vec2 best = position;
    double distance = std::numeric_limits<double>::infinity();
    const auto look = [&](const Entity& part, const auto& shows) {
        const auto candidate = part.closestPoint(point);
        const double d = candidate.distanceTo(point);
        if (d < distance && shows(candidate)) {
            best = candidate;
            distance = d;
        }
        return distance;
    };
    if (!visitNearest(*this, point, look)) {
        eachPart(*this, look);
    }
    return best;
}

double Insert::distanceToPoint(const geometry::Vec2& point) const noexcept {
    double distance = std::numeric_limits<double>::infinity();
    const auto look = [&](const Entity& part, const auto& shows) {
        const auto* line = std::get_if<geometry::Polyline>(&part.geometry);
        const double d = line != nullptr && geometry::isWide(*line) ? geometry::distanceToWide(*line, point) : part.distanceToPoint(point);
        if (d < distance && shows(part.closestPoint(point))) {
            distance = d;
        }
        return distance;
    };
    if (!visitNearest(*this, point, look)) {
        eachPart(*this, look);
    }
    return std::isfinite(distance) ? distance : position.distanceTo(point);
}

} // namespace pongocad::core::model
