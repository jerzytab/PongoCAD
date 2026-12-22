#include <microcad/core/model/Block.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include "Names.hpp"

namespace microcad::core::model {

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
    for (std::size_t i = 0; i < n; ++i) {
        const auto& v = polyline.vertices[i];
        const auto& next = polyline.vertices[(i + 1) % n];
        const auto arc = i < polyline.segmentCount() ? geo::bulgeToArc(v.position, next.position, v.bulge) : std::nullopt;
        if (!arc) {
            out.vertices.emplace_back(stretch(v.position), 0.0);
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
        out.vertices.insert(out.vertices.end(), chain.vertices.begin(), chain.vertices.end() - 1);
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
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return item; // never inside a block
            } else if constexpr (std::is_same_v<T, geo::Table>) {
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

template <typename Visit>
void eachPart(const Insert& insert, Visit visit) {
    Entity whole;
    whole.geometry = insert;
    for (const auto& part : partsOf(whole)) {
        visit(part);
    }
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
        if (const auto* text = std::get_if<geo::Text>(&entity.geometry); text != nullptr && text->attribute) {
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

BlockPtr makeBlock(std::string name, const geometry::Vec2& base, std::vector<Entity> entities, BlockTraits traits) {
    auto block = std::make_shared<BlockDefinition>();
    block->name = std::move(name);
    block->base = base;
    block->traits = std::move(traits);
    block->entities = std::move(entities);
    std::uint64_t id = 1;
    for (auto& entity : block->entities) {
        entity.id = EntityId{id++};
        entity.space = {};
        entity.links.reset(); // the ids have changed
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
    return block;
}

bool usesBlock(const BlockDefinition& block, std::string_view name) noexcept {
    return std::ranges::any_of(block.entities, [&](const Entity& e) {
        const auto* insert = std::get_if<Insert>(&e.geometry);
        return insert != nullptr && insert->block
            && (sameName(insert->block->name, name) || usesBlock(*insert->block, name));
    });
}

std::vector<Entity> partsOf(const Entity& entity) {
    std::vector<Entity> out;
    const auto* insert = std::get_if<Insert>(&entity.geometry);
    if (insert == nullptr || !insert->block) {
        return out;
    }
    const bool scaled = !geo::isClose(std::abs(insert->scaleX), 1.0) || !geo::isClose(std::abs(insert->scaleY), 1.0);
    const auto add = [&](const Entity& part, const EntityGeometry& geometry) {
        Entity copy{part.id, part.layerId, part.color, *placed(geometry, *insert),
                    part.linetype, part.lineweight, part.linetypeScale, {}};
        copy.ordered = part.ordered;
        takeLook(copy, entity);
        out.push_back(std::move(copy));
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
    out.reserve(insert->block->entities.size());
    for (const auto& part : insert->block->entities) {
        if (std::holds_alternative<Insert>(part.geometry)) {
            for (const auto& nested : partsOf(part)) {
                addPart(nested);
            }
        } else {
            addPart(part);
        }
    }
    return out;
}

std::vector<Entity> attributeTextsOf(const Entity& entity) {
    std::vector<Entity> out;
    const auto* insert = std::get_if<Insert>(&entity.geometry);
    if (insert == nullptr || !insert->block) {
        return out;
    }
    for (const auto& part : insert->block->entities) {
        const auto* definition = std::get_if<geo::Text>(&part.geometry);
        if (definition == nullptr || !definition->attribute) {
            continue;
        }
        auto text = *definition;
        text.setContent(attributeValue(*insert, *definition));
        auto copy = part;
        copy.geometry = *placed(text, *insert); // texts take any scale
        copy.space = entity.space;
        copy.ordered = part.ordered;
        takeLook(copy, entity);
        out.push_back(std::move(copy));
    }
    return out;
}

std::vector<Entity> explodeEntity(const Entity& entity) {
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
            return true;
        }
        return false;
    };
    for (const auto& part : insert->block->entities) {
        if (const auto* text = std::get_if<geo::Text>(&part.geometry); text != nullptr && text->attribute) {
            if (const auto shown = shownAttribute(*insert, *text)) {
                auto plain = part;
                plain.geometry = *shown;
                add(plain);
            }
            continue;
        }
        if (!add(part)) {
            for (const auto& piece : partsOf(part)) {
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

geometry::BoundingBox Insert::boundingBox() const noexcept {
    geo::BoundingBox box;
    eachPart(*this, [&](const Entity& part) { box.expandToInclude(part.boundingBox()); });
    if (!box.isValid()) {
        box.expandToInclude(position);
    }
    return box;
}

geometry::Vec2 Insert::closestPoint(const geometry::Vec2& point) const noexcept {
    geo::Vec2 best = position;
    double distance = std::numeric_limits<double>::infinity();
    eachPart(*this, [&](const Entity& part) {
        const auto candidate = part.closestPoint(point);
        const double d = candidate.distanceTo(point);
        if (d < distance) {
            best = candidate;
            distance = d;
        }
    });
    return best;
}

double Insert::distanceToPoint(const geometry::Vec2& point) const noexcept {
    double distance = std::numeric_limits<double>::infinity();
    eachPart(*this, [&](const Entity& part) { distance = std::min(distance, part.distanceToPoint(point)); });
    return std::isfinite(distance) ? distance : position.distanceTo(point);
}

} // namespace microcad::core::model
