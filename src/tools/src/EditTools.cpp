// Everyday editing: TRIM, EXTEND, LENGTHEN, FILLET, CHAMFER, BLEND, BREAK,
// BREAKATPOINT, JOIN. The geometry is in core_model (EditGeometry.hpp);
// these tools pick objects, ask for values and make the undoable command.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Blend.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/Measure.hpp>
#include <microcad/core/model/MultilineEdit.hpp>

#include <expected>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;
using core::commands::ReplaceEntitiesCommand;
using model::EntityGeometry;

/// Objects on layers that are shown and not frozen: what edges may be.
bool isOnVisibleLayer(const model::Document& document, const model::Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen);
}

/// Cutting edges / boundaries: every visible object except `exclude`.
/// With `area`, only objects whose bounds touch it (enough for TRIM).
std::vector<EntityGeometry> edgesFor(
    const model::Document& document,
    model::EntityId exclude,
    std::optional<geo::BoundingBox> area
) {
    std::vector<EntityGeometry> out;
    const auto take = [&](const model::Entity& entity) {
        if (entity.id != exclude && isOnVisibleLayer(document, entity)) {
            out.push_back(entity.geometry);
        }
    };
    if (area) {
        for (const auto* entity : document.queryEntities(*area)) {
            take(*entity);
        }
    } else {
        // EXTEND looks as far as the drawing goes.
        for (const auto& entity : document.entities()) {
            if (entity.space != document.currentSpace() || document.isOutOfReach(entity)) {
                continue;
            }
            take(entity);
        }
    }
    return out;
}

/// Replaces `removed` with `added` (looking like `style`) in one step. The first
/// new object is the one that was there, only changed.
void replace(
    ToolHost& host,
    std::vector<model::EntityId> removed,
    std::vector<EntityGeometry> added,
    const model::Entity& style,
    const char* description
) {
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (auto& geometry : added) {
        specs.push_back(AddEntitiesCommand::NewEntitySpec::like(style, std::move(geometry)));
    }
    if (!specs.empty()) {
        specs.front().keeps = style.id;
    }
    host.execute(std::make_unique<ReplaceEntitiesCommand>(std::move(removed), std::move(specs), description));
}

/// The entity under the point, or nullptr with a hint on the command line.
const model::Entity* pickOrExplain(ToolHost& host, const geo::Vec2& point, std::string_view command) {
    if (const auto id = host.pickEntity(point)) {
        if (const auto* entity = host.document().findEntity(*id)) {
            return entity;
        }
    }
    host.prompt(msg(
        "{} No object was selected. Click directly on an object:", command
    ));
    return nullptr;
}

// --- TRIM / EXTEND ------------------------------------------------------

/// Both work in AutoCAD's quick mode: every visible object is an edge, and
/// each click edits one more piece until Enter.
class TrimTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Trim; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        host.prompt("TRIM All objects are cutting edges. Select the part to remove [Enter = done]:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto* entity = pickOrExplain(host, point, "TRIM");
        if (entity == nullptr) {
            return;
        }
        const auto area = model::searchBounds(entity->geometry).inflated(geo::kDefaultEps);
        const auto edges = edgesFor(host.document(), entity->id, area);
        auto result = model::trimGeometry(entity->geometry, edges, point);
        if (!result) {
            host.prompt(msg("TRIM {} Select another part:", Message::ofProgram(result.error().message)));
            return;
        }
        replace(host, {entity->id}, std::move(*result), *entity, "TRIM");
        host.prompt("TRIM Select the next part to remove [Enter = done]:");
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* entity = pointedEntity() ? document.findEntity(*pointedEntity()) : nullptr;
        // After a cut the cursor may rest where the object no longer is.
        if (entity == nullptr || entity->distanceToPoint(target) > pickReach()) {
            return out;
        }
        const auto area = model::searchBounds(entity->geometry).inflated(geo::kDefaultEps);
        if (auto left = model::trimGeometry(entity->geometry, edgesFor(document, entity->id, area), target)) {
            out.leaving = PreviewLeaving{entity->id, std::move(*left)};
        }
        return out;
    }
};

class ExtendTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Extend; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        host.prompt("EXTEND All objects are boundaries. Select an object near the end to extend [Enter = done]:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto* entity = pickOrExplain(host, point, "EXTEND");
        if (entity == nullptr) {
            return;
        }
        const auto edges = edgesFor(host.document(), entity->id, std::nullopt);
        auto result = model::extendGeometry(entity->geometry, edges, point);
        if (!result) {
            host.prompt(msg("EXTEND {} Select another object:", Message::ofProgram(result.error().message)));
            return;
        }
        replace(host, {entity->id}, {std::move(*result)}, *entity, "EXTEND");
        host.prompt("EXTEND Select the next object to extend [Enter = done]:");
    }
};

// --- LENGTHEN ---------------------------------------------------------------

/// DIVIDE and others that need points on a curve do not take multilines.
std::optional<double> lengthOf(const EntityGeometry& geometry) {
    if (const auto* lines = std::get_if<model::Multiline>(&geometry)) {
        return model::middleLength(*lines);
    }
    return model::curveLength(geometry);
}

/// First how the length changes, then the objects, each by the end to move.
class LengthenTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Lengthen; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return dragged_.has_value(); }
    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return asksValue_ && isAngle() ? NumberKind::Turn : NumberKind::Length;
    }

    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (asksValue_) {
            ask(host);
            return;
        }
        if (dragged_) {
            const auto dragged = std::exchange(dragged_, std::nullopt);
            if (const auto* entity = host.document().findEntity(dragged->id)) {
                change(host, *entity, model::withEndAt(entity->geometry, point, dragged->point));
            }
            return;
        }
        const auto* entity = pickOrExplain(host, point, "LENGTHEN");
        if (entity == nullptr) {
            return;
        }
        if (!way_) {
            tellLength(host, entity->geometry);
            ask(host);
        } else if (way_ == Way::Dynamic) {
            // Any other length shows whether there is an end to move.
            const double length = lengthOf(entity->geometry).value_or(1.0);
            if (const auto shorter = model::withLength(entity->geometry, 0.5 * length, point); !shorter) {
                refuse(host, shorter.error());
                return;
            }
            dragged_ = Dragged{entity->id, point};
            ask(host);
        } else {
            change(host, *entity, changed(entity->geometry, point));
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        // A length may only be taken away when it is added to one.
        const bool isAllowed = way_ == Way::Delta || way_ == Way::DeltaAngle ? !geo::isZero(value) : value > geo::kDefaultEps;
        if (!asksValue_ || !isAllowed) {
            return false;
        }
        value_ = value;
        if (double* kept = remembered(host.settings())) {
            *kept = value;
        }
        asksValue_ = false;
        ask(host);
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (!way_) {
            way_ = keyword == "DE" ? Way::Delta : keyword == "P" ? Way::Percent : keyword == "T" ? Way::Total : Way::Dynamic;
            asksValue_ = way_ != Way::Dynamic;
        } else if (asksValue_ && keyword == "A") {
            way_ = way_ == Way::Delta ? Way::DeltaAngle : Way::TotalAngle;
        } else if (!asksValue_ && !dragged_ && keyword == "U") {
            if (changes_ == 0) {
                host.prompt("LENGTHEN There is nothing to undo.");
            } else {
                host.undoLast();
                --changes_;
            }
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    /// Enter takes the value used before.
    void finish(ToolHost& host) override {
        const double* kept = asksValue_ ? remembered(host.settings()) : nullptr;
        if (kept != nullptr && *kept != 0.0) {
            onNumber(host, *kept, {});
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* entity = dragged_ ? document.findEntity(dragged_->id) : nullptr;
        if (entity == nullptr) {
            return out;
        }
        if (auto now = model::withEndAt(entity->geometry, target, dragged_->point)) {
            out.labels.push_back({target, 18.0, -24.0, shownLength(document, lengthOf(*now).value_or(0.0))});
            out.shapes.push_back({std::move(*now), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Way { Delta, DeltaAngle, Percent, Total, TotalAngle, Dynamic };
    struct Dragged {
        model::EntityId id;
        geo::Vec2 point; ///< near the end that moves
    };

    [[nodiscard]] bool isAngle() const noexcept { return way_ == Way::DeltaAngle || way_ == Way::TotalAngle; }

    /// Where the value of this way is kept for the next time; angles are not.
    [[nodiscard]] double* remembered(ToolSettings& settings) const noexcept {
        return way_ == Way::Delta ? &settings.lengthenDelta
            : way_ == Way::Percent ? &settings.lengthenPercent
            : way_ == Way::Total   ? &settings.lengthenTotal
                                   : nullptr;
    }

    [[nodiscard]] std::expected<EntityGeometry, model::EditError> changed(const EntityGeometry& geometry, const geo::Vec2& pick) const {
        const double before = lengthOf(geometry).value_or(0.0);
        if (!isAngle()) {
            return model::withLength(
                geometry, way_ == Way::Delta ? before + value_ : way_ == Way::Percent ? before * value_ / 100.0 : value_, pick
            );
        }
        const auto* arc = std::get_if<geo::Arc>(&geometry);
        if (arc == nullptr) {
            return std::unexpected{model::EditError{"Only arcs have an angle."}};
        }
        const double by = geo::Angle::fromDegrees(value_).radians() * arc->radius;
        return model::withLength(geometry, way_ == Way::DeltaAngle ? before + by : by, pick);
    }

    void change(ToolHost& host, const model::Entity& entity, std::expected<EntityGeometry, model::EditError> result) {
        if (!result) {
            refuse(host, result.error());
            return;
        }
        replace(host, {entity.id}, {std::move(*result)}, entity, "LENGTHEN");
        ++changes_;
        ask(host);
    }

    void refuse(ToolHost& host, const model::EditError& error) const {
        host.prompt(msg("LENGTHEN {}", Message::ofProgram(error.message)));
        ask(host);
    }

    static void tellLength(ToolHost& host, const EntityGeometry& geometry) {
        const auto& document = host.document();
        const auto length = lengthOf(geometry);
        if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
            host.prompt(msg(
                "LENGTHEN Current length: {}, angle: {}.", shownLength(document, arc->length()),
                model::formatSpan(document.units(), arc->sweepAngle().radians())
            ));
        } else if (length) {
            host.prompt(msg("LENGTHEN Current length: {}.", shownLength(document, *length)));
        } else {
            host.prompt("LENGTHEN This object has no length.");
        }
    }

    void ask(ToolHost& host) const {
        if (!way_) {
            host.prompt("LENGTHEN Select an object to measure or [Delta (DE)/Percent (P)/Total (T)/Dynamic (DY)]:");
        } else if (asksValue_) {
            askValue(host);
        } else if (dragged_) {
            host.prompt("LENGTHEN Specify the new end point:");
        } else {
            host.prompt("LENGTHEN Select an object near the end to move or [Undo (U)] [Enter = done]:");
        }
    }

    void askValue(ToolHost& host) const {
        const auto& settings = host.settings();
        switch (*way_) {
            case Way::Delta:
                host.prompt(msg(
                    "LENGTHEN Specify by how much, negative = shorter, or [Angle (A)] <{}>:", shownLength(host.document(), settings.lengthenDelta)
                ));
                break;
            case Way::Percent:
                host.prompt(msg("LENGTHEN Specify the new length in percent of the old one <{}>:", settings.lengthenPercent));
                break;
            case Way::Total:
                host.prompt(msg("LENGTHEN Specify the total length or [Angle (A)] <{}>:", shownLength(host.document(), settings.lengthenTotal)));
                break;
            case Way::DeltaAngle:
                host.prompt("LENGTHEN Specify by what angle, negative = shorter:");
                break;
            case Way::TotalAngle:
                host.prompt("LENGTHEN Specify the total angle of the arc:");
                break;
            case Way::Dynamic:
                break;
        }
    }

    std::optional<Way> way_;
    bool asksValue_{false};
    double value_{0.0}; ///< angles in degrees
    std::optional<Dragged> dragged_;
    int changes_{0};
};

// --- BLEND ------------------------------------------------------------------

/// Two objects, each picked near an end; a spline joins the ends.
class BlendTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Blend; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override { ask(host); }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asksContinuity_ && (keyword == "T" || keyword == "S")) {
            host.settings().blendSmooth = keyword == "S";
            asksContinuity_ = false;
        } else if (!asksContinuity_ && !first_ && keyword == "C") {
            asksContinuity_ = true;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    /// Enter keeps the continuity as it is.
    void finish(ToolHost& host) override {
        if (std::exchange(asksContinuity_, false)) {
            ask(host);
        } else {
            Tool::finish(host);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (asksContinuity_) {
            ask(host);
            return;
        }
        const auto* entity = pickOrExplain(host, point, "BLEND");
        if (entity == nullptr) {
            return;
        }
        if (!first_) {
            if (model::canBlend(entity->geometry)) {
                first_ = Pick{entity->id, point};
            } else {
                host.prompt("BLEND Only open lines, arcs, polylines and curves have ends to join.");
            }
            ask(host);
            return;
        }
        const auto* firstEntity = host.document().findEntity(first_->id);
        if (firstEntity == nullptr) {
            first_.reset();
            ask(host);
            return;
        }
        auto blend = model::blendCurves(
            firstEntity->geometry, first_->point, entity->geometry, point,
            host.settings().blendSmooth ? model::BlendContinuity::Smooth : model::BlendContinuity::Tangent
        );
        if (!blend) {
            host.prompt(msg("BLEND {}", Message::ofProgram(blend.error().message)));
            ask(host);
            return;
        }
        auto spec = AddEntitiesCommand::NewEntitySpec::like(*firstEntity, std::move(*blend));
        spec.source.reset(); // no piece of the first
        host.execute(std::make_unique<AddEntitiesCommand>(std::vector{std::move(spec)}, "BLEND"));
        host.prompt("Command:");
        markFinished();
    }

private:
    struct Pick {
        model::EntityId id;
        geo::Vec2 point;
    };

    void ask(ToolHost& host) const {
        const Message now = host.settings().blendSmooth ? "smooth" : "tangent";
        if (asksContinuity_) {
            host.prompt(msg("BLEND How the curve goes on [Tangent (T)/Smooth, with the same bend (S)] <{}>:", now));
        } else if (first_) {
            host.prompt("BLEND Select the second object near its end:");
        } else {
            host.prompt(msg("BLEND Continuity: {}. Select the first object near its end or [Continuity (C)]:", now));
        }
    }

    std::optional<Pick> first_;
    bool asksContinuity_{false};
};

// --- FILLET / CHAMFER -------------------------------------------------------

/// Picks two objects and joins their corner, or with [Polilinia] every corner
/// of one polyline. The subclass makes the corner.
class CornerTool : public Tool {
public:
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override { askFirst(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto* entity = pickOrExplain(host, point, name());
        if (entity == nullptr) {
            return;
        }
        if (polylineMode_) {
            onPolyline(host, *entity);
            return;
        }
        if (!accepts(entity->geometry)) {
            host.prompt(msg(
                "{} {} Select another object:", name(), whatItTakes()
            ));
            return;
        }
        if (!first_) {
            first_ = Pick{entity->id, point};
            host.prompt(msg(
                "{} Select the second object:", name()
            ));
            return;
        }
        if (entity->id == first_->id) {
            host.prompt(msg(
                "{} Select another object:", name()
            ));
            return;
        }
        const auto* firstEntity = host.document().findEntity(first_->id);
        if (firstEntity == nullptr) {
            first_.reset();
            askFirst(host);
            return;
        }
        const auto edit = corner(host, firstEntity->geometry, first_->point, entity->geometry, point);
        if (!edit) {
            host.prompt(msg(
                "{} {} Select the first object:", name(), Message::ofProgram(edit.error().message)
            ));
            first_.reset();
            return;
        }
        // Each object keeps its own layer and colour; the bridge takes the first's.
        std::vector<AddEntitiesCommand::NewEntitySpec> specs{
            AddEntitiesCommand::NewEntitySpec::like(*firstEntity, edit->first),
            AddEntitiesCommand::NewEntitySpec::like(*entity, edit->second),
        };
        specs[0].keeps = firstEntity->id;
        specs[1].keeps = entity->id;
        if (edit->bridge) {
            specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*firstEntity, *edit->bridge));
            specs.back().source.reset(); // no piece of the first
        }
        host.execute(std::make_unique<ReplaceEntitiesCommand>(
            std::vector<model::EntityId>{first_->id, entity->id}, std::move(specs), std::string{name()}
        ));
        host.prompt("Command:");
        markFinished();
    }

protected:
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    virtual void askFirst(ToolHost& host) = 0;
    [[nodiscard]] virtual bool accepts(const EntityGeometry& geometry) const noexcept = 0;
    [[nodiscard]] virtual std::string_view whatItTakes() const noexcept = 0;
    [[nodiscard]] virtual std::expected<model::CurveCornerEdit, model::EditError> corner(
        ToolHost& host,
        const EntityGeometry& first,
        const geo::Vec2& firstPick,
        const EntityGeometry& second,
        const geo::Vec2& secondPick
    ) const = 0;
    [[nodiscard]] virtual std::expected<model::PolylineCornerResult, model::EditError> polylineCorners(
        ToolHost& host,
        const geo::Polyline& polyline
    ) const = 0;

    /// The [Polyline] keyword: the next pick is a polyline.
    bool startPolylineMode(ToolHost& host, std::string_view keyword) {
        if (keyword != "P") {
            return false;
        }
        polylineMode_ = true;
        first_.reset();
        host.prompt(msg(
            "{} Select a 2D polyline:", name()
        ));
        return true;
    }

private:
    void onPolyline(ToolHost& host, const model::Entity& entity) {
        const auto* poly = std::get_if<geo::Polyline>(&entity.geometry);
        if (poly == nullptr) {
            host.prompt(msg(
                "{} This is not a polyline. Select a 2D polyline:", name()
            ));
            return;
        }
        const auto result = polylineCorners(host, *poly);
        if (!result) {
            host.prompt(msg(
                "{} {}", name(), Message::ofProgram(result.error().message)
            ));
        } else if (result->corners == 0) {
            host.prompt(msg(
                "{} No corner had room for the change (too short: {}).", name(), result->skipped
            ));
        } else {
            replace(host, {entity.id}, {result->polyline}, entity, name() == "CHAMFER" ? "CHAMFER" : "FILLET");
            host.prompt(result->skipped == 0
                    ? msg("{} Corners changed: {}.", name(), result->corners)
                    : msg("{} Corners changed: {}, too short: {}.", name(), result->corners, result->skipped));
        }
        host.prompt("Command:");
        markFinished();
    }

    struct Pick {
        model::EntityId id;
        geo::Vec2 point;
    };
    std::optional<Pick> first_;
    bool polylineMode_{false};
};

class FilletTool final : public CornerTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Fillet; }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "R") {
            host.prompt(msg(
                "FILLET Enter the fillet radius <{}>:", shownLength(host.document(), host.settings().filletRadius)
            ));
            return true;
        }
        return startPolylineMode(host, keyword);
    }

    /// A number sets the radius (after P, or straight away).
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (value < 0.0) {
            return false;
        }
        host.settings().filletRadius = value;
        askFirst(host);
        return true;
    }

private:
    [[nodiscard]] std::string_view name() const noexcept override { return "FILLET"; }
    [[nodiscard]] std::string_view whatItTakes() const noexcept override {
        return "works on lines, arcs, circles, ellipses, splines and multilines (polylines: the option Polyline).";
    }
    [[nodiscard]] bool accepts(const EntityGeometry& g) const noexcept override {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<geo::Arc>(g)
            || std::holds_alternative<geo::Circle>(g)
            || std::holds_alternative<geo::Ellipse>(g) || std::holds_alternative<geo::Spline>(g)
            || std::holds_alternative<model::Multiline>(g);
    }

    void askFirst(ToolHost& host) override {
        host.prompt(msg(
            "FILLET (radius = {}) Select the first object or [Radius/Polyline]:",
            shownLength(host.document(), host.settings().filletRadius)
        ));
    }

    [[nodiscard]] std::expected<model::CurveCornerEdit, model::EditError> corner(
        ToolHost& host,
        const EntityGeometry& first,
        const geo::Vec2& firstPick,
        const EntityGeometry& second,
        const geo::Vec2& secondPick
    ) const override {
        return model::filletCurves(first, firstPick, second, secondPick, host.settings().filletRadius);
    }

    [[nodiscard]] std::expected<model::PolylineCornerResult, model::EditError> polylineCorners(
        ToolHost& host,
        const geo::Polyline& polyline
    ) const override {
        return model::filletPolyline(polyline, host.settings().filletRadius);
    }
};

class ChamferTool final : public CornerTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Chamfer; }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "D") {
            awaiting_ = Awaiting::FirstDistance;
            host.prompt(msg(
                "CHAMFER Enter the first chamfer distance <{}>:", shownLength(host.document(), host.settings().chamferFirstDistance)
            ));
            return true;
        }
        return startPolylineMode(host, keyword);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (value < 0.0) {
            return false;
        }
        auto& settings = host.settings();
        if (awaiting_ == Awaiting::SecondDistance) {
            settings.chamferSecondDistance = value;
            awaiting_ = Awaiting::Nothing;
            askFirst(host);
            return true;
        }
        // After O, or straight away: the first distance, then ask for the second.
        settings.chamferFirstDistance = value;
        awaiting_ = Awaiting::SecondDistance;
        host.prompt(msg(
            "CHAMFER Enter the second chamfer distance <{}>:", shownLength(host.document(), value)
        ));
        return true;
    }

    /// Enter while asked for the second distance keeps it equal to the first.
    void finish(ToolHost& host) override {
        if (awaiting_ == Awaiting::SecondDistance) {
            host.settings().chamferSecondDistance = host.settings().chamferFirstDistance;
            awaiting_ = Awaiting::Nothing;
            askFirst(host);
            return;
        }
        CornerTool::finish(host);
    }

private:
    enum class Awaiting { Nothing, FirstDistance, SecondDistance };

    [[nodiscard]] std::string_view name() const noexcept override { return "CHAMFER"; }
    [[nodiscard]] std::string_view whatItTakes() const noexcept override {
        return "works on lines, arcs and multilines (polylines: the option Polyline).";
    }
    [[nodiscard]] bool accepts(const EntityGeometry& g) const noexcept override {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<geo::Arc>(g) || std::holds_alternative<model::Multiline>(g);
    }

    void askFirst(ToolHost& host) override {
        host.prompt(msg(
            "CHAMFER (dist. 1 = {}, dist. 2 = {}) Select the first object or [Distance/Polyline]:",
            shownLength(host.document(), host.settings().chamferFirstDistance),
            shownLength(host.document(), host.settings().chamferSecondDistance)
        ));
    }

    [[nodiscard]] std::expected<model::CurveCornerEdit, model::EditError> corner(
        ToolHost& host,
        const EntityGeometry& first,
        const geo::Vec2& firstPick,
        const EntityGeometry& second,
        const geo::Vec2& secondPick
    ) const override {
        const auto& settings = host.settings();
        return model::chamferCurves(
            first, firstPick, second, secondPick, settings.chamferFirstDistance, settings.chamferSecondDistance
        );
    }

    [[nodiscard]] std::expected<model::PolylineCornerResult, model::EditError> polylineCorners(
        ToolHost& host,
        const geo::Polyline& polyline
    ) const override {
        const auto& settings = host.settings();
        return model::chamferPolyline(polyline, settings.chamferFirstDistance, settings.chamferSecondDistance);
    }

    Awaiting awaiting_{Awaiting::Nothing};
};

// --- BREAK / BREAKATPOINT -----------------------------------------------

/// BREAK: the pick is the first break point (as in AutoCAD), then the
/// second point; [Pierwszy] asks for the first point again.
/// BREAKATPOINT: pick the object, then the one point to split it at.
class BreakTool final : public Tool {
public:
    explicit BreakTool(bool atPoint) : atPoint_{atPoint} {}

    [[nodiscard]] ToolKind kind() const noexcept override {
        return atPoint_ ? ToolKind::BreakAtPoint : ToolKind::Break;
    }
    /// Picking the object uses the pickbox; the break points snap.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return target_.has_value(); }

    void start(ToolHost& host) override { host.prompt(msg("{} Select an object:", name())); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!target_) {
            const auto* entity = pickOrExplain(host, point, name());
            if (entity == nullptr) {
                return;
            }
            target_ = entity->id;
            if (atPoint_) {
                host.prompt("BREAKATPOINT Specify the break point:");
            } else {
                first_ = point;
                host.prompt("BREAK Specify the second break point or [First point]:");
            }
            return;
        }
        if (!atPoint_ && !first_) {
            first_ = point;
            host.prompt("BREAK Specify the second break point:");
            return;
        }
        const auto* entity = host.document().findEntity(*target_);
        if (entity == nullptr) {
            markFinished();
            return;
        }
        const geo::Vec2 first = atPoint_ ? point : *first_;
        auto result = model::breakGeometry(entity->geometry, first, point);
        if (!result) {
            host.prompt(msg(
                "{} {}", name(), Message::ofProgram(result.error().message)
            ));
            host.prompt("Command:");
            markFinished();
            return;
        }
        replace(host, {entity->id}, std::move(*result), *entity, atPoint_ ? "BREAKATPOINT" : "BREAK");
        host.prompt("Command:");
        markFinished();
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (!atPoint_ && target_ && keyword == "F") {
            first_.reset();
            host.prompt("BREAK Specify the first break point:");
            return true;
        }
        return false;
    }

private:
    [[nodiscard]] std::string_view name() const noexcept { return atPoint_ ? "BREAKATPOINT" : "BREAK"; }

    bool atPoint_;
    std::optional<model::EntityId> target_;
    std::optional<geo::Vec2> first_;
};

// --- JOIN -----------------------------------------------------------------

class JoinTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Join; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        const auto& document = host.document();
        std::vector<const model::Entity*> entities;
        std::vector<EntityGeometry> pieces;
        for (const auto id : host.selection()) {
            if (const auto* entity = document.findEntity(id)) {
                entities.push_back(entity);
                pieces.push_back(entity->geometry);
            }
        }
        const auto chains = model::joinGeometries(pieces);
        if (chains.empty()) {
            host.prompt("JOIN The ends of the selected objects do not meet. Nothing was joined.");
            markFinished();
            return;
        }
        std::vector<model::EntityId> removed;
        std::vector<AddEntitiesCommand::NewEntitySpec> added;
        std::size_t joined = 0;
        for (const auto& chain : chains) {
            const auto& style = *entities[chain.sources.front()];
            for (const auto index : chain.sources) {
                removed.push_back(entities[index]->id);
            }
            joined += chain.sources.size();
            added.push_back(AddEntitiesCommand::NewEntitySpec::like(style, chain.geometry));
            added.back().keeps = style.id;
        }
        host.execute(std::make_unique<ReplaceEntitiesCommand>(std::move(removed), std::move(added), "JOIN"));
        host.clearSelection();
        host.prompt(msg(
            "JOIN Objects joined: {} into {}.", joined, chains.size()
        ));
        markFinished();
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

} // namespace

std::unique_ptr<Tool> makeEditTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::Trim:
            return std::make_unique<TrimTool>();
        case ToolKind::Extend:
            return std::make_unique<ExtendTool>();
        case ToolKind::Lengthen:
            return std::make_unique<LengthenTool>();
        case ToolKind::Fillet:
            return std::make_unique<FilletTool>();
        case ToolKind::Chamfer:
            return std::make_unique<ChamferTool>();
        case ToolKind::Blend:
            return std::make_unique<BlendTool>();
        case ToolKind::Break:
            return std::make_unique<BreakTool>(false);
        case ToolKind::BreakAtPoint:
            return std::make_unique<BreakTool>(true);
        case ToolKind::Join:
            return std::make_unique<JoinTool>();
        default:
            return nullptr;
    }
}

} // namespace microcad::tools::detail
