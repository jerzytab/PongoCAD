// Everyday editing: TRIM, EXTEND, LENGTHEN, FILLET, CHAMFER, BLEND, BREAK,
// BREAKATPOINT, JOIN. The geometry is in core_model (EditGeometry.hpp);
// these tools pick objects, ask for values and make the undoable command.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Blend.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/MultilineEdit.hpp>

#include <algorithm>
#include <cmath>
#include <expected>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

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
    std::optional<geo::BoundingBox> area,
    std::span<const model::EntityId> chosen = {} ///< only these, unless there are none
) {
    std::vector<EntityGeometry> out;
    const auto take = [&](const model::Entity& entity) {
        if (entity.id != exclude && isOnVisibleLayer(document, entity)
            && (chosen.empty() || std::ranges::contains(chosen, entity.id))) {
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

/// Every visible object is an edge, unless some are chosen, and each click
/// edits one more piece until Enter.
class EdgeTool final : public Tool {
public:
    explicit EdgeTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return asked_ == Asked::Edges && !isFinished(); }
    [[nodiscard]] bool acceptsNoObjects() const noexcept override { return true; }

    /// Called once more when the edges are selected.
    void start(ToolHost& host) override {
        if (asked_ == Asked::Edges) {
            edges_.assign(host.selection().begin(), host.selection().end());
            host.clearSelection();
            ask(host, Asked::Piece);
        } else {
            ask(host, host.settings().trimAsksForEdges ? Asked::Edges : Asked::Piece);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_ == Asked::Mode && (keyword == "Q" || keyword == "S")) {
            host.settings().trimAsksForEdges = keyword == "S";
            edges_.clear();
            ask(host, keyword == "S" ? Asked::Edges : Asked::Piece);
            return true;
        }
        if (asked_ != Asked::Piece) {
            return false;
        }
        if (keyword == (trims() ? "T" : "B")) {
            ask(host, Asked::Edges);
        } else if (keyword == "C") {
            ask(host, Asked::FirstCorner);
        } else if (keyword == "O") {
            ask(host, Asked::Mode);
        } else if (keyword == "R" && trims()) {
            ask(host, Asked::Erase);
        } else if (keyword == "U") {
            if (steps_ > 0) {
                --steps_;
                host.undoLast();
            }
            ask(host, Asked::Piece);
        } else {
            return false;
        }
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (asked_) {
            case Asked::FirstCorner:
                corner_ = point;
                level_ = host.levelDirection();
                ask(host, Asked::SecondCorner);
                break;
            case Asked::SecondCorner:
                editCrossed(host, point);
                break;
            case Asked::Piece:
                editPicked(host, point);
                break;
            case Asked::Erase:
                if (const auto* entity = pickOrExplain(host, point, name())) {
                    host.execute(std::make_unique<core::commands::RemoveEntitiesCommand>(std::vector{entity->id}, std::string{name()}));
                    ++steps_;
                    ask(host, Asked::Erase);
                }
                break;
            case Asked::Mode:
            case Asked::Edges:
                break;
        }
    }

    void finish(ToolHost& host) override {
        if (asked_ == Asked::Piece) {
            Tool::finish(host);
        } else {
            ask(host, Asked::Piece);
        }
    }

    [[nodiscard]] bool takesStrokes() const noexcept override { return asked_ == Asked::Piece; }

    void onStroke(ToolHost& host, std::span<const geo::Vec2> stroke) override {
        const EntityGeometry path = pathOf(stroke);
        const auto touched = editAll(host, std::get<geo::Polyline>(path).boundingBox(), [&](const model::Entity& entity) {
            return editedAlong(host.document(), entity, path);
        });
        if (!touched) {
            host.prompt(trims() ? "TRIM There is nothing to trim there. Drag across the parts to remove:"
                                : "EXTEND There is nothing to extend there. Drag across objects near their ends:");
            return;
        }
        ask(host, Asked::Piece);
    }

    [[nodiscard]] ToolPreview strokePreview(const model::Document& document, std::span<const geo::Vec2> stroke) const override {
        const EntityGeometry path = pathOf(stroke);
        ToolPreview out;
        out.shapes.push_back({path, PreviewStyle::Guide});
        if (!trims()) {
            return out; // looking for boundaries in the whole drawing takes too long for each move
        }
        for (const auto* entity : document.queryEntities(std::get<geo::Polyline>(path).boundingBox())) {
            if (!mayChange(document, *entity)) {
                continue;
            }
            if (auto left = editedAlong(document, *entity, path)) {
                out.leaving.push_back({entity->id, std::move(*left)});
            }
        }
        return out;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (asked_ == Asked::SecondCorner) {
            addFrame(out, windowTo(target), level_);
            return out;
        }
        const auto* entity = trims() && asked_ == Asked::Piece && pointedEntity() ? document.findEntity(*pointedEntity()) : nullptr;
        // After a cut the cursor may rest where the object no longer is.
        if (entity == nullptr || entity->distanceToPoint(target) > pickReach()) {
            return out;
        }
        if (auto left = edited(document, *entity, target)) {
            out.leaving.push_back({entity->id, std::move(*left)});
        }
        return out;
    }

private:
    enum class Asked { Piece, Edges, Mode, Erase, FirstCorner, SecondCorner };

    [[nodiscard]] bool trims() const noexcept { return kind_ == ToolKind::Trim; }
    [[nodiscard]] std::string_view name() const noexcept { return trims() ? "TRIM" : "EXTEND"; }

    /// What becomes of the object pointed at there.
    [[nodiscard]] std::expected<std::vector<EntityGeometry>, model::EditError> edited(
        const model::Document& document, const model::Entity& entity, const geo::Vec2& at
    ) const {
        if (trims()) {
            const auto area = model::searchBounds(entity.geometry).inflated(geo::kDefaultEps);
            return model::trimGeometry(entity.geometry, edgesFor(document, entity.id, area, edges_), at);
        }
        return model::extendGeometry(entity.geometry, edgesFor(document, entity.id, std::nullopt, edges_), at)
            .transform([](EntityGeometry longer) { return std::vector{std::move(longer)}; });
    }

    void editPicked(ToolHost& host, const geo::Vec2& point) {
        const auto* entity = pickOrExplain(host, point, name());
        if (entity == nullptr) {
            return;
        }
        auto result = edited(host.document(), *entity, point);
        if (!result) {
            const auto why = Message::ofProgram(result.error().message);
            host.prompt(trims() ? msg("TRIM {} Select another part:", why) : msg("EXTEND {} Select another object:", why));
            return;
        }
        replace(host, {entity->id}, std::move(*result), *entity, trims() ? "TRIM" : "EXTEND");
        ++steps_;
        ask(host, Asked::Piece);
    }

    [[nodiscard]] geo::BoundingBox windowTo(const geo::Vec2& corner) const {
        return geo::BoundingBox::fromTwoPoints(corner_.rotated(-level_), corner.rotated(-level_));
    }

    /// Where the window crosses or holds the object, as if it was clicked there.
    [[nodiscard]] std::optional<geo::Vec2> pickIn(
        const geo::BoundingBox& window, const EntityGeometry& frame, const EntityGeometry& geometry
    ) const {
        const auto crossings = model::intersectGeometries(geometry, frame);
        const auto middle = crossings.size() >= 2 ? geo::midpoint(crossings[0], crossings[1])
            : crossings.size() == 1               ? crossings[0]
                                                  : window.center().rotated(level_);
        const auto nearest = model::nearestOn(geometry, middle);
        if (!nearest) {
            return std::nullopt;
        }
        const bool inside = window.inflated(geo::kDefaultEps).contains(nearest->point.rotated(-level_));
        return inside || !crossings.empty() ? std::optional{nearest->point} : std::nullopt;
    }

    [[nodiscard]] static geo::Polyline pathOf(std::span<const geo::Vec2> stroke) {
        geo::Polyline out;
        out.vertices.assign(stroke.begin(), stroke.end());
        return out;
    }

    /// The object after every part that the path crosses was clicked; nullopt when nothing comes of it.
    [[nodiscard]] std::optional<std::vector<EntityGeometry>> editedAlong(
        const model::Document& document, const model::Entity& entity, const EntityGeometry& path
    ) const {
        const double reach = std::max(1e-6, 0.01 * pickReach());
        std::vector<EntityGeometry> pieces{entity.geometry};
        bool changed = false;
        for (const auto& at : model::intersectGeometries(entity.geometry, path)) {
            auto part = entity;
            const auto piece = std::ranges::find_if(pieces, [&](const EntityGeometry& geometry) {
                part.geometry = geometry;
                return part.distanceToPoint(at) <= reach;
            });
            if (piece == pieces.end()) {
                continue; // an earlier crossing took it away
            }
            auto result = edited(document, part, at);
            if (!result || result->empty()) {
                continue;
            }
            pieces.erase(piece);
            std::ranges::move(*result, std::back_inserter(pieces));
            changed = true;
            if (!trims()) {
                break; // once: at the same end it would go on to the next boundary
            }
        }
        return changed ? std::optional{std::move(pieces)} : std::nullopt;
    }

    [[nodiscard]] static bool mayChange(const model::Document& document, const model::Entity& entity) {
        const auto* layer = document.findLayer(entity.layerId);
        return isOnVisibleLayer(document, entity) && (layer == nullptr || !layer->locked);
    }

    /// Changes what `change` gives something for, as one step; false when there is no such object.
    template <class Change>
    bool editAll(ToolHost& host, const geo::BoundingBox& area, const Change& change) {
        std::vector<model::EntityId> removed;
        std::vector<AddEntitiesCommand::NewEntitySpec> specs;
        for (const auto* entity : host.document().queryEntities(area)) {
            const auto result = mayChange(host.document(), *entity) ? change(*entity) : std::nullopt;
            if (!result) {
                continue;
            }
            removed.push_back(entity->id);
            for (std::size_t i = 0; i < result->size(); ++i) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, (*result)[i]));
                if (i == 0) {
                    specs.back().keeps = entity->id;
                }
            }
        }
        if (removed.empty()) {
            return false;
        }
        host.execute(std::make_unique<ReplaceEntitiesCommand>(std::move(removed), std::move(specs), std::string{name()}));
        ++steps_;
        return true;
    }

    /// All that the window touches, as one step.
    void editCrossed(ToolHost& host, const geo::Vec2& point) {
        const auto window = windowTo(point);
        ToolPreview outline;
        addFrame(outline, window, level_);
        const auto& frame = outline.shapes.front().geometry;
        editAll(host, std::get<geo::Polyline>(frame).boundingBox(), [&](const model::Entity& entity) -> std::optional<std::vector<EntityGeometry>> {
            const auto at = pickIn(window, frame, entity.geometry);
            auto result = at ? edited(host.document(), entity, *at) : std::vector<EntityGeometry>{};
            return result && !result->empty() ? std::optional{std::move(*result)} : std::nullopt;
        });
        ask(host, Asked::Piece);
    }

    void ask(ToolHost& host, Asked asked) {
        asked_ = asked;
        switch (asked) {
            case Asked::Piece:
                host.prompt(
                    trims() ? "TRIM Select the part to remove, drag across several or [Cutting edges (T)/Crossing (C)/Mode (O)/Erase (R)/Undo (U)] [Enter = done]:"
                            : "EXTEND Select an object near the end to extend, drag across several or [Boundary edges (B)/Crossing (C)/Mode (O)/Undo (U)] [Enter = done]:"
                );
                break;
            case Asked::Edges:
                host.prompt(
                    trims() ? "TRIM Select the cutting edges and press Enter [Enter alone = all objects]:"
                            : "EXTEND Select the boundary edges and press Enter [Enter alone = all objects]:"
                );
                break;
            case Asked::Mode:
                host.prompt(msg(
                    "{} Mode [Quick (Q)/Standard (S)] (quick: all objects are edges; standard: it asks for them first) <{}>:", name(),
                    host.settings().trimAsksForEdges ? "Standard" : "Quick"
                ));
                break;
            case Asked::Erase: host.prompt("TRIM Select an object to erase [Enter = back to trimming]:"); break;
            case Asked::FirstCorner: host.prompt(msg("{} Specify the first corner:", name())); break;
            case Asked::SecondCorner: host.prompt(msg("{} Specify the opposite corner:", name())); break;
        }
    }

    ToolKind kind_;
    Asked asked_{Asked::Piece};
    std::vector<model::EntityId> edges_; ///< none: all objects
    std::size_t steps_{0};
    geo::Vec2 corner_{};
    geo::Angle level_{};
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

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (askedTrim_) {
            if (keyword != "T" && keyword != "N") {
                return false;
            }
            host.settings().trimCorners = keyword == "T";
            backToFirst(host);
            return true;
        }
        if (first_ || polylineMode_) {
            return false;
        }
        if (keyword == "P") {
            polylineMode_ = true;
            host.prompt(msg("{} Select a 2D polyline:", name()));
        } else if (keyword == "T") {
            askedTrim_ = true;
            host.prompt(msg(
                "{} Shorten the objects to the corner? [Trim (T)/No trim (N)] <{}>:", name(),
                host.settings().trimCorners ? "Trim" : "No trim"
            ));
        } else if (keyword == "M") {
            multiple_ = true;
            askFirst(host);
        } else if (keyword == "U") {
            if (steps_ > 0) {
                --steps_;
                host.undoLast();
            }
            askFirst(host);
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (askedTrim_ || polylineMode_) {
            backToFirst(host);
        } else {
            Tool::finish(host);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (askedTrim_) {
            backToFirst(host);
            return;
        }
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
        if (!host.settings().trimCorners) {
            std::vector<EntityGeometry> bridges;
            if (edit->bridge) {
                bridges.push_back(*edit->bridge);
            }
            addBridges(host, *firstEntity, std::move(bridges));
            oneDone(host);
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
        ++steps_;
        oneDone(host);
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

    [[nodiscard]] const char* trimState(ToolHost& host) const { return host.settings().trimCorners ? "" : ", no trim"; }

private:
    void backToFirst(ToolHost& host) {
        askedTrim_ = polylineMode_ = false;
        first_.reset();
        askFirst(host);
    }

    void oneDone(ToolHost& host) {
        if (multiple_) {
            backToFirst(host);
            return;
        }
        host.prompt("Command:");
        markFinished();
    }

    void addBridges(ToolHost& host, const model::Entity& like, std::vector<EntityGeometry> bridges) {
        std::vector<AddEntitiesCommand::NewEntitySpec> specs;
        for (auto& bridge : bridges) {
            specs.push_back(AddEntitiesCommand::NewEntitySpec::like(like, std::move(bridge)));
            specs.back().source.reset(); // no piece of the object
        }
        if (!specs.empty()) {
            host.execute(std::make_unique<AddEntitiesCommand>(std::move(specs), std::string{name()}));
            ++steps_;
        }
    }

    /// The pieces of `cut` that go beside `line`.
    [[nodiscard]] static std::vector<EntityGeometry> bridgesOf(const geo::Polyline& line, const geo::Polyline& cut) {
        std::vector<EntityGeometry> out;
        for (std::size_t i = 0; i < cut.segmentCount(); ++i) {
            const auto& from = cut.vertices[i];
            const auto to = cut.vertices[(i + 1) % cut.vertices.size()].position;
            const auto half = 0.5 * (to - from.position);
            const auto middle = from.position + half + geo::Vec2{half.y, -half.x} * from.bulge;
            if (line.distanceToPoint(middle) <= geo::kDefaultEps) {
                continue;
            }
            if (const auto arc = geo::bulgeToArc(from.position, to, from.bulge)) {
                out.emplace_back(*arc);
            } else {
                out.emplace_back(geo::LineSegment{from.position, to});
            }
        }
        return out;
    }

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
            if (host.settings().trimCorners) {
                replace(host, {entity.id}, {result->polyline}, entity, name() == "CHAMFER" ? "CHAMFER" : "FILLET");
                ++steps_;
            } else {
                addBridges(host, entity, bridgesOf(*poly, result->polyline));
            }
            host.prompt(result->skipped == 0
                    ? msg("{} Corners changed: {}.", name(), result->corners)
                    : msg("{} Corners changed: {}, too short: {}.", name(), result->corners, result->skipped));
        }
        oneDone(host);
    }

    struct Pick {
        model::EntityId id;
        geo::Vec2 point;
    };
    std::optional<Pick> first_;
    bool polylineMode_{false};
    bool askedTrim_{false};
    bool multiple_{false};
    std::size_t steps_{0};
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
        return CornerTool::onKeyword(host, keyword);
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
            "FILLET (radius = {}{}) Select the first object or [Undo (U)/Polyline (P)/Radius (R)/Trim (T)/Multiple (M)]:",
            shownLength(host.document(), host.settings().filletRadius), trimState(host)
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
        if (keyword == "D" && awaiting_ == Awaiting::Nothing) {
            awaiting_ = Awaiting::FirstDistance;
            host.prompt(msg(
                "CHAMFER Enter the first chamfer distance <{}>:", shownLength(host.document(), host.settings().chamferFirstDistance)
            ));
            return true;
        }
        if (awaiting_ == Awaiting::Method && (keyword == "D" || keyword == "A")) {
            host.settings().chamferByAngle = keyword == "A";
            again(host);
            return true;
        }
        if (awaiting_ != Awaiting::Nothing) {
            return false;
        }
        if (keyword == "A") {
            awaiting_ = Awaiting::Length;
            host.prompt(msg(
                "CHAMFER Type the length along the first object <{}>:", shownLength(host.document(), host.settings().chamferLength)
            ));
            return true;
        }
        if (keyword == "E") {
            awaiting_ = Awaiting::Method;
            host.prompt(msg(
                "CHAMFER The chamfer is given by [Distance (D)/Angle (A)] <{}>:", host.settings().chamferByAngle ? "Angle" : "Distance"
            ));
            return true;
        }
        return CornerTool::onKeyword(host, keyword);
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return awaiting_ == Awaiting::Angle ? NumberKind::Turn : NumberKind::Length;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        awaiting_ = Awaiting::Nothing;
        CornerTool::onPoint(host, point);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (value < 0.0) {
            return false;
        }
        auto& settings = host.settings();
        if (awaiting_ == Awaiting::Method) {
            return false;
        }
        if (awaiting_ == Awaiting::Length) {
            settings.chamferLength = value;
            awaiting_ = Awaiting::Angle;
            host.prompt(msg(
                "CHAMFER Type the angle from the first object <{}>:",
                model::formatSpan(host.document().units(), geo::Angle::fromDegrees(settings.chamferAngle).radians())
            ));
            return true;
        }
        if (awaiting_ == Awaiting::Angle) {
            if (value <= 0.0 || value >= 180.0) {
                return false;
            }
            settings.chamferAngle = value;
            settings.chamferByAngle = true;
            again(host);
            return true;
        }
        settings.chamferByAngle = false;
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
        if (awaiting_ == Awaiting::Length) {
            onNumber(host, host.settings().chamferLength, {});
            return;
        }
        if (awaiting_ == Awaiting::Angle) {
            onNumber(host, host.settings().chamferAngle, {});
            return;
        }
        if (awaiting_ == Awaiting::FirstDistance) {
            onNumber(host, host.settings().chamferFirstDistance, {});
            return;
        }
        if (awaiting_ == Awaiting::Method) {
            again(host);
            return;
        }
        if (awaiting_ == Awaiting::SecondDistance) {
            host.settings().chamferSecondDistance = host.settings().chamferFirstDistance;
            awaiting_ = Awaiting::Nothing;
            askFirst(host);
            return;
        }
        CornerTool::finish(host);
    }

private:
    enum class Awaiting { Nothing, FirstDistance, SecondDistance, Length, Angle, Method };

    void again(ToolHost& host) {
        awaiting_ = Awaiting::Nothing;
        askFirst(host);
    }

    [[nodiscard]] std::string_view name() const noexcept override { return "CHAMFER"; }
    [[nodiscard]] std::string_view whatItTakes() const noexcept override {
        return "works on lines, arcs and multilines (polylines: the option Polyline).";
    }
    [[nodiscard]] bool accepts(const EntityGeometry& g) const noexcept override {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<geo::Arc>(g) || std::holds_alternative<model::Multiline>(g);
    }

    void askFirst(ToolHost& host) override {
        const auto& settings = host.settings();
        const auto shown = [&](double value) { return shownLength(host.document(), value); };
        const char* options = "Undo (U)/Polyline (P)/Distance (D)/Angle (A)/Trim (T)/Method (E)/Multiple (M)";
        if (settings.chamferByAngle) {
            host.prompt(msg(
                "CHAMFER (length = {}, angle = {}{}) Select the first object or [{}]:", shown(settings.chamferLength),
                model::formatSpan(host.document().units(), geo::Angle::fromDegrees(settings.chamferAngle).radians()), trimState(host), options
            ));
        } else {
            host.prompt(msg(
                "CHAMFER (dist. 1 = {}, dist. 2 = {}{}) Select the first object or [{}]:", shown(settings.chamferFirstDistance),
                shown(settings.chamferSecondDistance), trimState(host), options
            ));
        }
    }

    [[nodiscard]] std::expected<model::CurveCornerEdit, model::EditError> corner(
        ToolHost& host,
        const EntityGeometry& first,
        const geo::Vec2& firstPick,
        const EntityGeometry& second,
        const geo::Vec2& secondPick
    ) const override {
        const auto& settings = host.settings();
        if (settings.chamferByAngle) {
            const auto* a = std::get_if<geo::LineSegment>(&first);
            const auto* b = std::get_if<geo::LineSegment>(&second);
            const auto reach = a != nullptr && b != nullptr
                ? model::chamferReach(*a, firstPick, *b, secondPick, settings.chamferLength, geo::Angle::fromDegrees(settings.chamferAngle))
                : std::nullopt;
            if (!reach) {
                return std::unexpected{model::EditError{"A chamfer by an angle needs two lines that it can reach."}};
            }
            return model::chamferCurves(first, firstPick, second, secondPick, settings.chamferLength, *reach);
        }
        return model::chamferCurves(
            first, firstPick, second, secondPick, settings.chamferFirstDistance, settings.chamferSecondDistance
        );
    }

    [[nodiscard]] std::expected<model::PolylineCornerResult, model::EditError> polylineCorners(
        ToolHost& host,
        const geo::Polyline& polyline
    ) const override {
        const auto& settings = host.settings();
        if (settings.chamferByAngle) {
            return model::chamferPolylineByAngle(polyline, settings.chamferLength, geo::Angle::fromDegrees(settings.chamferAngle));
        }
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
            return std::make_unique<EdgeTool>(kind);
        case ToolKind::Extend:
            return std::make_unique<EdgeTool>(kind);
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

} // namespace pongocad::tools::detail
