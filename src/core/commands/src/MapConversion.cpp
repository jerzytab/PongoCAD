#include <pongocad/core/commands/MapConversion.hpp>

#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ucs.hpp>
#include <pongocad/core/model/View.hpp>

#include <type_traits>
#include <utility>
#include <vector>

namespace pongocad::core::commands {

namespace {

namespace geo = geometry;
using geo::Vec2;

/// A point without a place is only noted: the whole conversion is given up at the end.
class Map {
public:
    /// `step`: a length over which the map can be taken for even, about a metre.
    Map(const MapPoint& place, double step) : place_{place}, step_{step} {}

    [[nodiscard]] Vec2 at(const Vec2& point) {
        const auto there = place_(point);
        failed_ = failed_ || !there;
        return there.value_or(point);
    }
    /// Where the X axis points there, and how long a unit is.
    [[nodiscard]] Vec2 axisAt(const Vec2& point) {
        const Vec2 half{step_ / 2.0, 0.0};
        return (at(point + half) - at(point - half)) / step_;
    }
    [[nodiscard]] geo::Angle turnAt(const Vec2& point) { return axisAt(point).angle(); }

    /// Moved and turned as the map at `middle`, and grown when `grows`.
    [[nodiscard]] model::EntityGeometry whole(const model::EntityGeometry& geometry, const Vec2& middle, bool grows) {
        const auto there = at(middle);
        const auto axis = axisAt(middle);
        if (failed_) {
            return geometry;
        }
        const auto turned = model::rotateGeometry(model::translateGeometry(geometry, there - middle), there, axis.angle());
        return grows ? model::scaleGeometry(turned, there, axis.length()) : turned;
    }

    [[nodiscard]] bool failed() const noexcept { return failed_; }

private:
    const MapPoint& place_;
    double step_;
    bool failed_{false};
};

model::EntityGeometry moved(const model::EntityGeometry& geometry, Map& map) {
    const auto point = [&](const Vec2& p) { return map.at(p); };
    return std::visit(
        [&](const auto& item) -> model::EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                return geo::LineSegment{map.at(item.start), map.at(item.end)};
            } else if constexpr (std::is_same_v<T, geo::Polyline>) {
                auto out = item;
                for (auto& vertex : out.vertices) {
                    vertex.position = map.at(vertex.position);
                }
                return out;
            } else if constexpr (std::is_same_v<T, geo::Hatch>) {
                auto out = item;
                out.origin = map.at(item.origin);
                out.rotation = item.rotation + map.turnAt(item.boundingBox().center());
                for (auto& loop : out.loops) {
                    for (auto& vertex : loop.vertices) {
                        vertex.position = map.at(vertex.position);
                    }
                }
                return out;
            } else if constexpr (std::is_same_v<T, geo::Arc>) {
                // Its ends stay together with those of the lines beside it.
                const auto out = geo::Arc::fromThreePoints(map.at(item.startPoint()), map.at(item.midPoint()), map.at(item.endPoint()));
                return out ? model::EntityGeometry{*out} : map.whole(item, item.center, true);
            } else if constexpr (std::is_same_v<T, geo::Spline>) {
                auto out = item;
                for (auto* points : {&out.controls, &out.fitPoints}) {
                    for (auto& p : *points) {
                        p = map.at(p);
                    }
                }
                return out;
            } else if constexpr (std::is_same_v<T, geo::Region> || std::is_same_v<T, geo::Leader> || std::is_same_v<T, model::Multiline>) {
                return item.withPointsMoved(point);
            } else if constexpr (std::is_same_v<T, geo::Dimension>) {
                auto out = item;
                out.rotation = item.rotation + map.turnAt(item.first);
                for (Vec2* p : {&out.first, &out.second, &out.vertex, &out.linePoint}) {
                    const bool used = p == &out.vertex ? item.kind == geo::DimensionKind::Angular || item.kind == geo::DimensionKind::ArcLength
                                    : p == &out.second ? item.kind != geo::DimensionKind::Ordinate
                                                       : true;
                    if (used) {
                        *p = map.at(*p);
                    }
                }
                return out;
            } else if constexpr (std::is_same_v<T, geo::ConstructionLine>) {
                return map.whole(item, item.base, false);
            } else if constexpr (std::is_same_v<T, geo::Point> || std::is_same_v<T, geo::Text> || std::is_same_v<T, geo::Table>) {
                return map.whole(item, item.position, false);
            } else if constexpr (std::is_same_v<T, model::SheetView>) {
                return item;
            } else {
                return map.whole(item, item.boundingBox().center(), true); // the insertion point may be far away, as of attached maps
            }
        },
        geometry
    );
}

void turnView(model::ViewArea& area, Map& map) {
    area.level = area.level + map.turnAt(area.center);
    area.center = map.at(area.center);
}

/// The systems of coordinates and the saved views, which look at the same place as before.
void addViews(CompositeCommand& change, const model::Document& document, Map& map) {
    auto ucs = document.ucsState();
    const auto follow = [&](model::Ucs& one) {
        if (!one.isWorld()) {
            one.angle = one.angle + map.turnAt(one.origin);
            one.origin = map.at(one.origin);
        }
    };
    follow(ucs.current);
    ucs.previous.clear();
    for (auto& [name, one] : ucs.named) {
        follow(one);
    }
    change.add(std::make_unique<SetUcsCommand>(std::move(ucs)));
    auto views = document.namedViews();
    for (auto& view : views) {
        if (view.space.isModel()) {
            turnView(view.area, map);
        }
    }
    change.add(std::make_unique<SetViewsCommand>(std::move(views)));
}

class DropTiesCommand final : public Command {
public:
    [[nodiscard]] std::string_view description() const noexcept override { return "MAPCONVERT"; }
    void execute(model::Document& document) override { swap(document); }
    void undo(model::Document& document) override { swap(document); }

private:
    void swap(model::Document& document) {
        auto now = document.ties();
        document.setTies(std::exchange(other_, std::move(now)));
    }

    model::BlockBehavior other_{};
};

} // namespace

SetCoordinateSystemCommand::SetCoordinateSystemCommand(model::CoordinateSystem system) noexcept : other_{std::move(system)} {}

std::string_view SetCoordinateSystemCommand::description() const noexcept {
    return "MAPSYSTEM";
}

void SetCoordinateSystemCommand::execute(model::Document& document) {
    auto now = document.coordinateSystem();
    document.setCoordinateSystem(std::exchange(other_, std::move(now)));
}

void SetCoordinateSystemCommand::undo(model::Document& document) {
    execute(document);
}

SetMapContentsCommand::SetMapContentsCommand(model::MapContents contents, std::string_view description) noexcept
    : other_{std::move(contents)}, description_{description} {}

void SetMapContentsCommand::execute(model::Document& document) {
    auto now = document.mapContents();
    document.setMapContents(std::exchange(other_, std::move(now)));
}

void SetMapContentsCommand::undo(model::Document& document) {
    execute(document);
}

std::unique_ptr<Command> convertToMap(const model::Document& document, model::CoordinateSystem system, const MapPoint& place) {
    const auto unit = model::insertUnits()[static_cast<std::size_t>(document.units().insertUnit)].millimetres;
    Map map{place, unit > 0.0 ? 1000.0 / unit : 1.0};
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        auto now = entity;
        if (entity.space.isModel()) {
            now.geometry = moved(entity.geometry, map);
        } else if (auto* view = std::get_if<model::SheetView>(&now.geometry)) {
            view->viewCenter = map.at(view->viewCenter);
        } else {
            continue;
        }
        before.push_back(entity);
        after.push_back(std::move(now));
    }
    auto change = std::make_unique<CompositeCommand>("MAPCONVERT");
    if (!document.ties().empty()) {
        change->add(std::make_unique<DropTiesCommand>());
    }
    if (!after.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "MAPCONVERT"));
    }
    addViews(*change, document, map);
    if (auto contents = document.mapContents(); contents.area) { // the files are read anew for the other map
        const auto was = *contents.area;
        contents.area.emplace();
        for (const auto& corner : {was.min, was.max, Vec2{was.min.x, was.max.y}, Vec2{was.max.x, was.min.y}}) {
            contents.area->expandToInclude(map.at(corner));
        }
        change->add(std::make_unique<SetMapContentsCommand>(std::move(contents)));
    }
    change->add(std::make_unique<SetCoordinateSystemCommand>(std::move(system)));
    return map.failed() ? nullptr : std::move(change);
}

} // namespace pongocad::core::commands
