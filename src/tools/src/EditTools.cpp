// Everyday editing: PRZETNIJ, WYDŁUŻ, ZAOKRĄGL, FAZUJ, PRZERWIJ,
// PRZERWIJPUNKT, POŁĄCZ. The geometry is in core_model (EditGeometry.hpp);
// these tools pick objects, ask for values and make the undoable command.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/EditGeometry.hpp>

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
            if (entity.space != document.currentSpace()) {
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

bool isKeyword(std::string_view typed, std::string_view shortForm, std::string_view longForm) {
    return typed == shortForm || typed == longForm;
}

// --- PRZETNIJ / WYDŁUŻ ------------------------------------------------------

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
        const auto* entity = pickOrExplain(host, point, "PRZETNIJ");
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
        replace(host, {entity->id}, std::move(*result), *entity, "PRZETNIJ");
        host.prompt("TRIM Select the next part to remove [Enter = done]:");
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
        const auto* entity = pickOrExplain(host, point, "WYDŁUŻ");
        if (entity == nullptr) {
            return;
        }
        const auto edges = edgesFor(host.document(), entity->id, std::nullopt);
        auto result = model::extendGeometry(entity->geometry, edges, point);
        if (!result) {
            host.prompt(msg("EXTEND {} Select another object:", Message::ofProgram(result.error().message)));
            return;
        }
        replace(host, {entity->id}, {std::move(*result)}, *entity, "WYDŁUŻ");
        host.prompt("EXTEND Select the next object to extend [Enter = done]:");
    }
};

// --- ZAOKRĄGL / FAZUJ -------------------------------------------------------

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

    /// The [Polilinia] keyword: the next pick is a polyline.
    bool startPolylineMode(ToolHost& host, std::string_view keyword) {
        if (!isKeyword(keyword, "L", "POLILINIA")) {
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
            replace(host, {entity.id}, {result->polyline}, entity, name() == "FAZUJ" ? "FAZUJ" : "ZAOKRĄGL");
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
        if (isKeyword(keyword, "P", "PROMIEŃ") || isKeyword(keyword, "R", "RADIUS")) {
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
    [[nodiscard]] std::string_view name() const noexcept override { return "ZAOKRĄGL"; }
    [[nodiscard]] std::string_view whatItTakes() const noexcept override {
        return "works on lines, arcs, circles, ellipses and splines (polylines: the option Polyline).";
    }
    [[nodiscard]] bool accepts(const EntityGeometry& g) const noexcept override {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<geo::Arc>(g)
            || std::holds_alternative<geo::Circle>(g)
            || std::holds_alternative<geo::Ellipse>(g) || std::holds_alternative<geo::Spline>(g);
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
        if (isKeyword(keyword, "O", "ODLEGŁOŚĆ") || isKeyword(keyword, "D", "DISTANCE")) {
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

    [[nodiscard]] std::string_view name() const noexcept override { return "FAZUJ"; }
    [[nodiscard]] std::string_view whatItTakes() const noexcept override {
        return "works on lines and arcs (polylines: the option Polyline).";
    }
    [[nodiscard]] bool accepts(const EntityGeometry& g) const noexcept override {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<geo::Arc>(g);
    }

    void askFirst(ToolHost& host) override {
        host.prompt(msg(
            "CHAMFER (dist. 1 = {}, dist. 2 = {}) Select the first line or arc or [Distance/Polyline]:",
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

// --- PRZERWIJ / PRZERWIJPUNKT -----------------------------------------------

/// PRZERWIJ: the pick is the first break point (as in AutoCAD), then the
/// second point; [Pierwszy] asks for the first point again.
/// PRZERWIJPUNKT: pick the object, then the one point to split it at.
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
        replace(host, {entity->id}, std::move(*result), *entity, atPoint_ ? "PRZERWIJPUNKT" : "PRZERWIJ");
        host.prompt("Command:");
        markFinished();
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (!atPoint_ && target_ && (isKeyword(keyword, "P", "PIERWSZY") || isKeyword(keyword, "F", "FIRST"))) {
            first_.reset();
            host.prompt("BREAK Specify the first break point:");
            return true;
        }
        return false;
    }

private:
    [[nodiscard]] std::string_view name() const noexcept { return atPoint_ ? "PRZERWIJPUNKT" : "PRZERWIJ"; }

    bool atPoint_;
    std::optional<model::EntityId> target_;
    std::optional<geo::Vec2> first_;
};

// --- POŁĄCZ -----------------------------------------------------------------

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
        host.execute(std::make_unique<ReplaceEntitiesCommand>(std::move(removed), std::move(added), "POŁĄCZ"));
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
        case ToolKind::Fillet:
            return std::make_unique<FilletTool>();
        case ToolKind::Chamfer:
            return std::make_unique<ChamferTool>();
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
