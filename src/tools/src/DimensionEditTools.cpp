// Commands that change dimensions already drawn: DIMSPACE, DIMBREAK,
// DIMTEXT..., DIMOBLIQUE, DIMUPDATE, DIMREASSOCIATE and DIMDISASSOCIATE.

#include "BuiltinTools.hpp"
#include "DimensionPlacing.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/DimensionBreaks.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

const geo::Dimension* dimensionIn(const ToolHost& host, std::optional<model::EntityId> id) {
    const auto* entity = id ? host.document().findEntity(*id) : nullptr;
    return entity != nullptr ? std::get_if<geo::Dimension>(&entity->geometry) : nullptr;
}

std::vector<model::EntityId> selectedDimensions(const ToolHost& host) {
    std::vector<model::EntityId> out;
    std::ranges::copy_if(host.selection(), std::back_inserter(out), [&](auto id) { return dimensionIn(host, id) != nullptr; });
    return out;
}

using LinksPtr = std::shared_ptr<const model::Links>;

/// `change` (entity, dimension) returns whether it has changed the dimension.
/// Gives how many it has. It may also take the links.
std::size_t changeAll(ToolHost& host, std::span<const model::EntityId> ids, const char* name, const auto& change) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        const auto* entity = host.document().findEntity(id);
        if (entity == nullptr || !std::holds_alternative<geo::Dimension>(entity->geometry)) {
            continue;
        }
        auto changed = *entity;
        auto& dimension = std::get<geo::Dimension>(changed.geometry);
        bool isChanged = false;
        if constexpr (std::is_invocable_v<decltype(change), const model::Entity&, geo::Dimension&, LinksPtr&>) {
            isChanged = change(*entity, dimension, changed.links);
        } else {
            isChanged = change(*entity, dimension);
        }
        if (isChanged) {
            before.push_back(*entity);
            after.push_back(std::move(changed));
        }
    }
    const auto count = after.size();
    if (count > 0) {
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), name));
    }
    return count;
}

/// What the tools below have in common: they begin with selected dimensions.
class SelectedDimensionsTool : public Tool {
public:
    explicit SelectedDimensionsTool(ToolKind kind) : kind_{kind} {}
    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) final {
        ids_ = selectedDimensions(host);
        host.clearSelection();
        if (ids_.empty()) {
            host.prompt(msg("{} There are no dimensions among the selected objects.", name()));
            markFinished();
            return;
        }
        begin(host);
    }

protected:
    virtual void begin(ToolHost& host) = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;

    void end(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }

    ToolKind kind_;
    std::vector<model::EntityId> ids_;
};

/// DIMTEXTHOME, -LEFT, -CENTER, -RIGHT and DIMUPDATE: done at once.
class InstantTool final : public SelectedDimensionsTool {
public:
    using SelectedDimensionsTool::SelectedDimensionsTool;
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

private:
    void begin(ToolHost& host) override {
        const auto& document = host.document();
        changeAll(host, ids_, name(), [&](const model::Entity&, geo::Dimension& d) {
            switch (kind_) {
                case ToolKind::DimTextHome:
                    d.textShift.reset();
                    d.textAngle.reset();
                    break;
                case ToolKind::DimTextLeft: d.alignText(geo::TextAlignH::Left); break;
                case ToolKind::DimTextCenter: d.alignText(geo::TextAlignH::Center); break;
                case ToolKind::DimTextRight: d.alignText(geo::TextAlignH::Right); break;
                default:
                    d.style = document.currentDimensionStyle();
                    d.annotation = model::newAnnotation(document, d.style.annotative);
                    break;
            }
            return true;
        });
        end(host);
    }

    [[nodiscard]] const char* name() const noexcept override {
        switch (kind_) {
            case ToolKind::DimTextHome: return "DIMTEXTHOME";
            case ToolKind::DimTextLeft: return "DIMTEXTLEFT";
            case ToolKind::DimTextCenter: return "DIMTEXTCENTER";
            case ToolKind::DimTextRight: return "DIMTEXTRIGHT";
            default: return "DIMUPDATE";
        }
    }
};

/// DIMTEXTANGLE and DIMOBLIQUE: a direction, typed or shown by two points.
class DirectionTool final : public SelectedDimensionsTool {
public:
    using SelectedDimensionsTool::SelectedDimensionsTool;

    [[nodiscard]] NumberKind numberKind() const noexcept override { return NumberKind::Direction; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return from_; }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        apply(host, geo::Angle::fromDegrees(value));
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!from_) {
            from_ = point;
            host.prompt(msg("{} Specify the second point of the direction:", name()));
        } else if (!geo::areClose(*from_, point)) {
            apply(host, (point - *from_).angle());
        }
    }

    /// Enter: back to how it was drawn.
    void finish(ToolHost& host) override { apply(host, std::nullopt); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!from_ || geo::areClose(*from_, target)) {
            return out;
        }
        out.shapes.push_back({geo::LineSegment{*from_, target}, PreviewStyle::Guide});
        for (const auto id : ids_) {
            const auto* entity = document.findEntity(id);
            if (entity == nullptr) {
                continue;
            }
            auto d = std::get<geo::Dimension>(entity->geometry);
            if (turn(d, (target - *from_).angle())) {
                out.shapes.push_back({std::move(d), PreviewStyle::Rubber});
            }
        }
        return out;
    }

private:
    void begin(ToolHost& host) override {
        host.prompt(
            isText() ? "DIMTEXTANGLE Enter the angle of the text or specify two points [Enter = along the dimension line]:"
                     : "DIMOBLIQUE Enter the angle of the extension lines or specify two points [Enter = perpendicular]:"
        );
    }

    [[nodiscard]] bool isText() const noexcept { return kind_ == ToolKind::DimTextAngle; }
    [[nodiscard]] const char* name() const noexcept override { return isText() ? "DIMTEXTANGLE" : "DIMOBLIQUE"; }

    [[nodiscard]] bool turn(geo::Dimension& d, std::optional<geo::Angle> direction) const {
        if (isText()) {
            d.textAngle = direction ? std::optional{direction->normalizedTwoPi()} : std::nullopt;
            return true;
        }
        if (!direction) {
            d.slant = {};
            return d.isStraight();
        }
        return d.slantTo(*direction);
    }

    void apply(ToolHost& host, std::optional<geo::Angle> direction) {
        const auto count = changeAll(host, ids_, name(), [&](const model::Entity&, geo::Dimension& d) { return turn(d, direction); });
        if (count == 0) {
            host.prompt("DIMOBLIQUE Only linear and aligned dimensions can be slanted, and not along their own line.");
            markFinished();
            return;
        }
        end(host);
    }

    std::optional<geo::Vec2> from_;
};

class BreakTool final : public SelectedDimensionsTool {
public:
    using SelectedDimensionsTool::SelectedDimensionsTool;
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    /// Enter: everything that crosses.
    void finish(ToolHost& host) override { breakAt(host, std::nullopt); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (const auto id = host.pickEntity(point)) {
            breakAt(host, id);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword != "R") {
            return false;
        }
        changeAll(host, ids_, name(), [](const model::Entity&, geo::Dimension& d, LinksPtr& links) {
            const bool followed = links && !links->crossed.empty();
            setCrossed(links, {});
            return !std::exchange(d.breaks, {}).empty() || followed;
        });
        end(host);
        return true;
    }

private:
    void begin(ToolHost& host) override {
        host.prompt("DIMBREAK Select the object that crosses the dimension or [Remove breaks (R)] [Enter = all that cross]:");
    }
    [[nodiscard]] const char* name() const noexcept override { return "DIMBREAK"; }

    /// The gaps follow these objects from now on.
    static void setCrossed(LinksPtr& links, std::vector<model::EntityId> crossed) {
        auto now = links ? *links : model::Links{};
        now.crossed = std::move(crossed);
        links = now.holds() || !now.crossed.empty() ? std::make_shared<const model::Links>(std::move(now)) : nullptr;
    }

    void breakAt(ToolHost& host, std::optional<model::EntityId> crossing) {
        const std::vector<model::EntityId> only(crossing ? 1 : 0, crossing.value_or(model::EntityId{}));
        const auto count = changeAll(host, ids_, name(), [&](const model::Entity& entity, geo::Dimension& d, LinksPtr& links) {
            auto found = model::breaksFor(host.document(), entity, only);
            if (found.empty()) {
                return false;
            }
            if (crossing) {
                d.breaks.insert(d.breaks.end(), found.begin(), found.end());
            } else {
                d.breaks = std::move(found);
            }
            auto after = entity;
            after.geometry = d;
            auto crossed = model::crossersOf(host.document(), after);
            if (crossing && links) { // those out of the way now may come back
                crossed.insert(crossed.end(), links->crossed.begin(), links->crossed.end());
                std::ranges::sort(crossed);
                const auto repeated = std::ranges::unique(crossed);
                crossed.erase(repeated.begin(), repeated.end());
            }
            setCrossed(links, std::move(crossed));
            return true;
        });
        if (count == 0) {
            host.prompt("DIMBREAK Nothing crosses the lines of these dimensions.");
            markFinished();
            return;
        }
        end(host);
    }
};

/// Where a dimension line is, among others beside it.
struct Row {
    model::EntityId id;
    double distance; ///< from the dimension that stays; negative on its other side
};

class SpaceTool final : public SelectedDimensionsTool {
public:
    using SelectedDimensionsTool::SelectedDimensionsTool;
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (base_) {
            return;
        }
        const auto id = host.pickEntity(point);
        const auto* picked = dimensionIn(host, id);
        if (picked == nullptr || !(picked->isStraight() || picked->isRound())) {
            host.prompt("DIMSPACE It has to be a linear or an angular dimension. Select the one that stays in place:");
            return;
        }
        base_ = id;
        host.prompt("DIMSPACE Enter the distance between dimension lines, 0 puts them in one line [Enter = automatic]:");
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (!base_ || value < 0.0) {
            return false;
        }
        arrange(host, value);
        return true;
    }

    void finish(ToolHost& host) override {
        if (const auto* base = dimensionIn(host, base_)) {
            arrange(host, baselineStep(*base));
        } else {
            Tool::finish(host);
        }
    }

private:
    void begin(ToolHost& host) override { host.prompt("DIMSPACE Select the dimension that stays in place:"); }
    [[nodiscard]] const char* name() const noexcept override { return "DIMSPACE"; }

    static geo::Vec2 directionOfLine(const geo::Dimension& d) {
        return d.kind == geo::DimensionKind::Aligned ? (d.second - d.first).normalized() : geo::Vec2::fromPolar(1.0, d.rotation);
    }

    /// nullopt when the lines are not parallel, or not round one centre.
    static std::optional<double> distanceFrom(const geo::Dimension& base, const geo::Dimension& d) {
        if (base.isRound()) {
            const bool sameCenter = d.isRound() && geo::areClose(base.vertex, d.vertex, 1e-6);
            return sameCenter ? std::optional{d.linePoint.distanceTo(d.vertex) - base.linePoint.distanceTo(base.vertex)} : std::nullopt;
        }
        const auto along = directionOfLine(base);
        if (!d.isStraight() || std::abs(along.cross(directionOfLine(d))) > 1e-6) {
            return std::nullopt;
        }
        return (d.linePoint - base.linePoint).dot(along.perpCcw());
    }

    static void moveLine(const geo::Dimension& base, geo::Dimension& d, double by) {
        if (base.isRound()) {
            const auto out = d.linePoint - d.vertex;
            d.linePoint = d.vertex + out * std::max(0.01, (out.length() + by) / out.length());
        } else {
            d.linePoint += directionOfLine(base).perpCcw() * by;
        }
    }

    /// Lines at one distance, such as a chain, go on being in one row.
    static std::vector<std::pair<model::EntityId, double>> placesOf(std::vector<Row> rows, double step) {
        std::vector<std::pair<model::EntityId, double>> out;
        std::ranges::sort(rows, {}, [](const Row& row) { return std::abs(row.distance); });
        for (const double side : {-1.0, 1.0}) {
            double last = 0.0;
            int row = 0;
            for (const auto& [id, distance] : rows) {
                if ((distance < 0.0) != (side < 0.0)) {
                    continue;
                }
                if (!geo::isClose(distance, last, 1e-6)) {
                    ++row;
                    last = distance;
                }
                out.emplace_back(id, side * step * row);
            }
        }
        return out;
    }

    void arrange(ToolHost& host, double step) {
        const auto base = *dimensionIn(host, base_);
        std::vector<Row> rows;
        for (const auto id : ids_) {
            const auto* d = dimensionIn(host, id);
            if (const auto distance = d != nullptr && id != *base_ ? distanceFrom(base, *d) : std::nullopt) {
                rows.push_back({id, *distance});
            }
        }
        const auto places = placesOf(rows, step);
        changeAll(host, ids_, name(), [&](const model::Entity& entity, geo::Dimension& d) {
            const auto place = std::ranges::find(places, entity.id, &std::pair<model::EntityId, double>::first);
            if (place == places.end()) {
                return false;
            }
            moveLine(base, d, place->second - *distanceFrom(base, d));
            return true;
        });
        end(host);
    }

    std::optional<model::EntityId> base_;
};

/// DIMDISASSOCIATE: the dimensions stay as they are when the objects change.
class DisassociateTool final : public SelectedDimensionsTool {
public:
    using SelectedDimensionsTool::SelectedDimensionsTool;
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

private:
    void begin(ToolHost& host) override {
        const auto count = changeAll(host, ids_, name(), [](const model::Entity&, geo::Dimension&, LinksPtr& links) {
            if (!links || !links->holds()) {
                return false;
            }
            model::Links left;
            left.crossed = links->crossed; // the gaps at other objects are another matter
            links = left.crossed.empty() ? nullptr : std::make_shared<const model::Links>(std::move(left));
            return true;
        });
        host.prompt(msg("DIMDISASSOCIATE Dimensions that no longer follow objects: {}", count));
        markFinished();
    }

    [[nodiscard]] const char* name() const noexcept override { return "DIMDISASSOCIATE"; }
};

class ReassociateTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::DimReassociate; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return id_ && !needsRound(); }
    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!id_) {
            if (const auto id = host.pickEntity(point); const auto* picked = dimensionIn(host, id)) {
                id_ = id;
                shape_ = *picked;
            }
            ask(host);
        } else if (needsRound()) {
            pickRound(host, point);
        } else {
            place(point);
            next(host);
        }
    }

    /// Enter: this point stays.
    void finish(ToolHost& host) override {
        if (!id_ || needsRound()) {
            Tool::finish(host);
        } else {
            next(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (id_ && !needsRound()) {
            auto shown = *this;
            shown.place(target);
            out.shapes.push_back({std::move(shown.shape_), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    [[nodiscard]] bool needsRound() const noexcept { return shape_.isRadial() || shape_.kind == geo::DimensionKind::ArcLength; }
    [[nodiscard]] std::size_t pointCount() const { return shape_.definitionPoints().size(); }

    void place(const geo::Vec2& point) {
        auto moved = shape_.withGripMoved(step_, point);
        // Two points in one place measure nothing.
        const auto points = moved.definitionPoints();
        if (points.size() < 2 || !geo::areClose(points[0], points[1])) {
            shape_ = std::move(moved);
        }
    }

    void ask(ToolHost& host) const {
        if (!id_) {
            host.prompt("DIMREASSOCIATE Select a dimension:");
        } else if (shape_.kind == geo::DimensionKind::ArcLength) {
            host.prompt("DIMREASSOCIATE Select an arc:");
        } else if (needsRound()) {
            host.prompt("DIMREASSOCIATE Select a circle or an arc:");
        } else if (step_ == 2) {
            host.prompt("DIMREASSOCIATE Specify the angle vertex [Enter = as it is]:");
        } else {
            host.prompt(
                step_ == 0 ? "DIMREASSOCIATE Specify the first point measured [Enter = as it is]:"
                           : "DIMREASSOCIATE Specify the second point measured [Enter = as it is]:"
            );
        }
    }

    void next(ToolHost& host) {
        if (++step_ < pointCount()) {
            ask(host);
        } else {
            apply(host);
        }
    }

    void pickRound(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id && *id != *id_ ? host.document().findEntity(*id) : nullptr;
        const auto picked = entity != nullptr ? measurableAt(entity->geometry, point) : Measurable{};
        const auto* arc = std::get_if<geo::Arc>(&picked);
        const auto* circle = std::get_if<geo::Circle>(&picked);
        if (shape_.kind == geo::DimensionKind::ArcLength && arc != nullptr) {
            const double radius = shape_.linePoint.distanceTo(shape_.vertex) - shape_.first.distanceTo(shape_.vertex) + arc->radius;
            shape_.vertex = arc->center;
            shape_.first = arc->startPoint();
            shape_.second = arc->endPoint();
            shape_.linePoint = arc->center + (arc->midPoint() - arc->center) * (std::max(radius, 0.01 * arc->radius) / arc->radius);
        } else if (shape_.isRadial() && (arc != nullptr || circle != nullptr)) {
            measure(arc != nullptr ? arc->center : circle->center, arc != nullptr ? arc->radius : circle->radius);
        } else {
            ask(host);
            return;
        }
        apply(host);
    }

    /// The text stays as far from the circle, in the same direction.
    void measure(const geo::Vec2& center, double radius) {
        const auto out = (shape_.second - shape_.first).normalized();
        const auto rim = center + out * radius;
        const auto moved = rim - shape_.second;
        shape_.linePoint += moved;
        shape_.vertex += moved;
        shape_.second = rim;
        shape_.first = shape_.kind == geo::DimensionKind::Diameter ? center - out * radius : center;
    }

    void apply(ToolHost& host) {
        const auto before = *host.document().findEntity(*id_);
        auto after = before;
        after.geometry = shape_;
        after.links = model::linksOf(host.document(), after);
        const bool holds = after.links != nullptr;
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{before}, std::vector{std::move(after)}, "DIMREASSOCIATE"
        ));
        host.prompt(holds ? "DIMREASSOCIATE The dimension follows the object." : "DIMREASSOCIATE There is no object at these points to follow.");
        markFinished();
    }

    std::optional<model::EntityId> id_;
    geo::Dimension shape_{};
    std::size_t step_{0};
};

} // namespace

std::unique_ptr<Tool> makeDimensionEditTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::DimSpace: return std::make_unique<SpaceTool>(kind);
        case ToolKind::DimBreak: return std::make_unique<BreakTool>(kind);
        case ToolKind::DimTextAngle:
        case ToolKind::DimOblique: return std::make_unique<DirectionTool>(kind);
        case ToolKind::DimReassociate: return std::make_unique<ReassociateTool>();
        case ToolKind::DimDisassociate: return std::make_unique<DisassociateTool>(kind);
        default: return std::make_unique<InstantTool>(kind);
    }
}

} // namespace pongocad::tools::detail
