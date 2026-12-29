// Tools that change existing objects: MOVE, COPY, ROTATE, SCALE, MIRROR,
// OFFSET, ERASE.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/PolylineOffset.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/EditGeometry.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
using core::commands::AddEntitiesCommand;
using core::model::EntityGeometry;
using GeometryMap = std::function<EntityGeometry(const EntityGeometry&)>;

/// Replaces each selected entity's geometry with map(geometry), as one undo step.
void modifySelection(ToolHost& host, const char* description, const GeometryMap& map) {
    std::vector<core::model::Entity> before;
    std::vector<core::model::Entity> after;
    for (const auto id : host.selection()) {
        if (const auto* entity = host.document().findEntity(id)) {
            before.push_back(*entity);
            auto updated = *entity;
            updated.geometry = map(entity->geometry);
            after.push_back(std::move(updated));
        }
    }
    if (!after.empty()) {
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::move(before), std::move(after), description
        ));
    }
}

/// Adds map(geometry) of each selected entity, keeping layer and colour.
void copySelection(ToolHost& host, const char* description, const GeometryMap& map) {
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto id : core::model::inDrawOrder(host.document(), host.selection())) {
        if (const auto* entity = host.document().findEntity(id)) {
            specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, map(entity->geometry)));
        }
    }
    if (!specs.empty()) {
        host.execute(std::make_unique<AddEntitiesCommand>(std::move(specs), description));
    }
}

/// Transformed copies of the selection for the preview.
void addGhosts(
    ToolPreview& out,
    const core::model::Document& document,
    std::span<const core::model::EntityId> selection,
    const GeometryMap& map,
    bool originalsStay = false
) {
    if (!originalsStay) {
        addChanged(out, document, selection, [&](const core::model::Entity& e) { return map(e.geometry); });
        return;
    }
    const std::size_t step = (selection.size() + kMaxGhosts - 1) / kMaxGhosts;
    for (std::size_t i = 0; i < selection.size(); i += step) {
        if (const auto* entity = document.findEntity(selection[i])) {
            out.shapes.push_back(PreviewShape{map(entity->geometry), PreviewStyle::Ghost});
        }
    }
}

/// Picking the base point with the cursor sets the scale factor as
/// distance / kScaleReferenceLength.
constexpr double kScaleReferenceLength = 50.0;

double cursorScaleFactor(const geo::Vec2& base, const geo::Vec2& cursor) noexcept {
    return base.distanceTo(cursor) / kScaleReferenceLength;
}

/// Works on the current selection: base point first, then the second point.
class SelectionTool : public Tool {
public:
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override { host.prompt(basePrompt()); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt(secondPrompt());
            return;
        }
        apply(host, points_.front(), point);
    }

protected:
    [[nodiscard]] virtual const char* basePrompt() const noexcept = 0;
    [[nodiscard]] virtual const char* secondPrompt() const noexcept = 0;
    virtual void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) = 0;

    void done(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }
};

/// MOVE and COPY: displacement from the base point.
class DisplaceTool : public SelectionTool {
public:
    /// A displacement is a point seen from the origin.
    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword != "D" || !points_.empty()) {
            return false;
        }
        points_.push_back(host.document().ucs().origin);
        host.prompt(msg("{} Specify the displacement as x,y or as a point seen from 0,0:", kind() == ToolKind::Copy ? "COPY" : "MOVE"));
        return true;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return !points_.empty(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto base = points_.front();
        const auto delta = target - base;
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::translateGeometry(g, delta);
        }, kind() == ToolKind::Copy);
        addGuide(out, base, target);
        addPolarFields(out, document, base, target);
        return out;
    }
};

class MoveTool final : public DisplaceTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Move; }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "MOVE Specify the base point or [Displacement (D)]:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "MOVE Specify the second point or type the distance:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const auto delta = point - base;
        modifySelection(host, "MOVE", [&](const EntityGeometry& g) {
            return core::model::translateGeometry(g, delta);
        });
        done(host);
    }
};

/// Stays active after each copy until Enter or Esc.
class CopyTool final : public DisplaceTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Copy; }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "COPY Specify the base point or [Displacement (D)]:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "COPY Specify the second point [or Enter/Esc to finish]:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const auto delta = point - base;
        copySelection(host, "COPY", [&](const EntityGeometry& g) {
            return core::model::translateGeometry(g, delta);
        });
        host.prompt("COPY Specify the next insertion point [or Enter/Esc to finish]:");
    }
};

/// ROTATE and SCALE: a value shown or typed, also seen from a reference.
class ReferenceTool : public SelectionTool {
public:
    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (points_.empty() || stage_ != Stage::Value) {
            return false;
        }
        if (keyword == "C") {
            copies_ = !copies_;
        } else if (keyword == "R") {
            stage_ = Stage::First;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
        } else if (stage_ == Stage::First) {
            first_ = point;
            stage_ = Stage::Second;
        } else if (stage_ == Stage::Second) {
            if (!geo::areClose(first_, point)) {
                takeReference(first_, point);
                stage_ = Stage::New;
            }
        } else {
            apply(host, points_.front(), point);
            return;
        }
        ask(host);
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return stage_ == Stage::Second ? std::optional{first_} : lastPoint();
    }

    /// Enter goes back from the reference.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::Value) {
            SelectionTool::finish(host);
            return;
        }
        stage_ = Stage::Value;
        ask(host);
    }

protected:
    enum class Stage {
        Value,
        First, ///< of the reference
        Second,
        New ///< what the reference becomes
    };

    virtual void takeReference(const geo::Vec2& from, const geo::Vec2& to) = 0;
    [[nodiscard]] virtual const char* referencePrompt() const noexcept = 0;
    [[nodiscard]] virtual const char* newPrompt() const noexcept = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    void ask(ToolHost& host) const {
        switch (stage_) {
            case Stage::Value: host.prompt(msg("{}{}", secondPrompt(), copies_ ? " (a copy)" : "")); break;
            case Stage::First: host.prompt(referencePrompt()); break;
            case Stage::Second: host.prompt(msg("{} Specify the second point:", name())); break;
            case Stage::New: host.prompt(newPrompt()); break;
        }
    }

    void change(ToolHost& host, const GeometryMap& map) const {
        if (copies_) {
            copySelection(host, std::string{name()}.c_str(), map);
        } else {
            modifySelection(host, std::string{name()}.c_str(), map);
        }
    }

    Stage stage_{Stage::Value};
    bool copies_{false};
    geo::Vec2 first_{};
};

class RotateTool final : public ReferenceTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Rotate; }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Value ? NumberKind::Turn : NumberKind::Direction;
    }

    /// Typed angle in degrees.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (points_.empty() || stage_ == Stage::Second) {
            return false;
        }
        const auto typed = geo::Angle::fromDegrees(value);
        if (stage_ == Stage::First) {
            reference_ = typed;
            stage_ = Stage::New;
            ask(host);
            return true;
        }
        const auto angle = typed - reference_;
        rotate(host, points_.front(), angle);
        const auto& units = host.document().units();
        host.prompt(msg("ROTATE Rotated by {}.", core::model::formatSpan(units, core::model::turnSign(units) * angle.radians())));
        markFinished();
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty() || stage_ == Stage::First) {
            return out;
        }
        if (stage_ == Stage::Second) {
            addGuide(out, first_, target);
            return out;
        }
        const auto base = points_.front();
        const auto angle = (target - base).angle() - reference_;
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::rotateGeometry(g, base, angle);
        }, copies_);
        addGuide(out, base, target);
        out.fieldBase = base;
        out.labels.push_back({
            target, 18.0, -24.0, core::model::formatTurn(document.units(), angle.radians()), true,
            stage_ == Stage::Value ? PreviewField::Turn : PreviewField::None
        });
        return out;
    }

protected:
    [[nodiscard]] std::string_view name() const noexcept override { return "ROTATE"; }
    [[nodiscard]] const char* basePrompt() const noexcept override { return "ROTATE Specify the base point of the rotation:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "ROTATE Specify the rotation angle with the cursor, type it or choose [Copy (C)/Reference (R)]:";
    }
    [[nodiscard]] const char* referencePrompt() const noexcept override {
        return "ROTATE Type the reference angle or specify the first point of it:";
    }
    [[nodiscard]] const char* newPrompt() const noexcept override { return "ROTATE Specify the new angle or type it:"; }

    void takeReference(const geo::Vec2& from, const geo::Vec2& to) override { reference_ = (to - from).angle(); }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        rotate(host, base, (point - base).angle() - reference_);
        done(host);
    }

private:
    void rotate(ToolHost& host, const geo::Vec2& base, geo::Angle angle) const {
        change(host, [&](const EntityGeometry& g) { return core::model::rotateGeometry(g, base, angle); });
    }

    geo::Angle reference_{};
};

class ScaleTool final : public ReferenceTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Scale; }

    /// Typed scale factor, or a length.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (points_.empty() || stage_ == Stage::Second || std::abs(value) <= geo::kDefaultEps) {
            return false;
        }
        if (stage_ != Stage::Value && value < 0.0) {
            return false;
        }
        if (stage_ == Stage::First) {
            reference_ = value;
            stage_ = Stage::New;
            ask(host);
            return true;
        }
        const double factor = stage_ == Stage::New ? value / reference_ : value;
        scale(host, points_.front(), factor);
        host.prompt(msg("SCALE Scaled by a factor of {}.", fixed(factor, 3)));
        markFinished();
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty() || stage_ == Stage::First) {
            return out;
        }
        if (stage_ == Stage::Second) {
            addGuide(out, first_, target);
            return out;
        }
        const auto base = points_.front();
        const double factor = shownFactor(base, target);
        if (factor <= geo::kDefaultEps) {
            return out;
        }
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::scaleGeometry(g, base, factor);
        }, copies_);
        addGuide(out, base, target);
        out.fieldBase = base;
        out.fieldUnit = kScaleReferenceLength;
        out.labels.push_back({
            target, 18.0, -24.0, "×" + fixed(factor, 3), true, stage_ == Stage::Value ? PreviewField::Length : PreviewField::None
        });
        return out;
    }

protected:
    [[nodiscard]] std::string_view name() const noexcept override { return "SCALE"; }
    [[nodiscard]] const char* basePrompt() const noexcept override { return "SCALE Specify the base point of the scaling:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "SCALE Specify the scale factor (e.g. 2 or 0.5), pick a distance or choose [Copy (C)/Reference (R)]:";
    }
    [[nodiscard]] const char* referencePrompt() const noexcept override {
        return "SCALE Type the reference length or specify the first point of it:";
    }
    [[nodiscard]] const char* newPrompt() const noexcept override { return "SCALE Specify the new length or type it:"; }

    void takeReference(const geo::Vec2& from, const geo::Vec2& to) override { reference_ = from.distanceTo(to); }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const double factor = shownFactor(base, point);
        if (factor <= geo::kDefaultEps) {
            ask(host);
            return;
        }
        scale(host, base, factor);
        done(host);
    }

private:
    [[nodiscard]] double shownFactor(const geo::Vec2& base, const geo::Vec2& point) const noexcept {
        return stage_ == Stage::New ? base.distanceTo(point) / reference_ : cursorScaleFactor(base, point);
    }

    void scale(ToolHost& host, const geo::Vec2& base, double factor) const {
        change(host, [&](const EntityGeometry& g) { return core::model::scaleGeometry(g, base, factor); });
    }

    double reference_{1.0};
};

class MirrorTool final : public SelectionTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Mirror; }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto p1 = points_.front();
        if (!geo::areClose(p1, target)) {
            addGhosts(out, document, selection, [&](const EntityGeometry& g) {
                return core::model::mirrorGeometry(g, p1, target);
            }, true);
        }
        addGuide(out, p1, target);
        return out;
    }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override {
        return "MIRROR Specify the first point of the mirror line:";
    }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "MIRROR Specify the second point of the mirror line:";
    }

    void apply(ToolHost& host, const geo::Vec2& p1, const geo::Vec2& p2) override {
        if (!geo::areClose(p1, p2)) {
            copySelection(host, "MIRROR", [&](const EntityGeometry& g) {
                return core::model::mirrorGeometry(g, p1, p2);
            });
        }
        done(host);
    }
};

/// Picks an object, then a point on the side to offset to. Repeats until
/// Enter/Esc. A typed number sets the distance (kept in ToolSettings).
class OffsetTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Offset; }

    void start(ToolHost& host) override {
        distance_ = host.settings().offsetDistance;
        const auto selection = host.selection();
        if (selection.size() == 1) {
            target_ = selection.front();
            host.prompt(msg(
                "OFFSET (d = {}) Specify a point on the side to offset or type a new distance:",
                shownLength(host.document(), distance_)
            ));
        } else {
            askObject(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        auto& settings = host.settings();
        if (asked_ == Asked::Erase && (keyword == "Y" || keyword == "N")) {
            settings.offsetErases = keyword == "Y";
        } else if (asked_ == Asked::Layer && (keyword == "C" || keyword == "S")) {
            settings.offsetToCurrentLayer = keyword == "C";
        } else if (asked_ != Asked::Object || target_) {
            return false;
        } else if (keyword == "T") {
            through_ = true;
        } else if (keyword == "E") {
            asked_ = Asked::Erase;
            host.prompt(msg("OFFSET Erase the object it is made from? [Yes (Y)/No (N)] <{}>:", settings.offsetErases ? "Yes" : "No"));
            return true;
        } else if (keyword == "L") {
            asked_ = Asked::Layer;
            host.prompt(msg(
                "OFFSET Layer of the new object [Current (C)/Source (S)] <{}>:", settings.offsetToCurrentLayer ? "Current" : "Source"
            ));
            return true;
        } else {
            return false;
        }
        askObject(host);
        return true;
    }

    void finish(ToolHost& host) override {
        if (asked_ == Asked::Object) {
            Tool::finish(host);
        } else {
            askObject(host);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (asked_ != Asked::Object) {
            return;
        }
        if (!target_) {
            target_ = host.pickEntity(point);
            if (target_ && through_) {
                host.prompt("OFFSET Specify the point it is to go through:");
            } else if (target_) {
                host.prompt(msg(
                    "OFFSET (d = {}) Specify a point on the side to offset or type a distance:",
                    shownLength(host.document(), distance_)
                ));
            } else {
                host.prompt("OFFSET Click directly on an object (line, arc, circle, polyline, multiline, ellipse, spline, region):");
            }
            return;
        }
        if (const auto* entity = host.document().findEntity(*target_)) {
            std::vector<AddEntitiesCommand::NewEntitySpec> specs;
            for (auto& offset : core::model::offsetObject(entity->geometry, distanceTo(entity->geometry, point), point)) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(offset)));
                specs.back().source.reset(); // it is another shape, not a copy
                if (host.settings().offsetToCurrentLayer) {
                    specs.back().layerId.reset();
                }
            }
            if (!specs.empty() && host.settings().offsetErases) {
                host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::vector{entity->id}, std::move(specs), "OFFSET"));
            } else if (!specs.empty()) {
                host.execute(std::make_unique<AddEntitiesCommand>(std::move(specs), "OFFSET"));
            }
        }
        target_.reset();
        askObject(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (value <= geo::kDefaultEps || asked_ != Asked::Object) {
            return false;
        }
        distance_ = value;
        through_ = false;
        host.settings().offsetDistance = value;
        if (target_) {
            onPoint(host, cursor);
        } else {
            askObject(host);
        }
        return true;
    }

    /// Picking the object uses the pickbox, not snapped points.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return target_.has_value(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!target_) {
            return out;
        }
        if (const auto* entity = document.findEntity(*target_)) {
            for (auto& offset : offsetFor(*entity, target)) {
                out.shapes.push_back(PreviewShape{std::move(offset), PreviewStyle::Ghost});
            }
            out.labels.push_back(PreviewLabel{target, 16.0, -24.0, "d = " + shownLength(document, distanceTo(entity->geometry, target)), true});
        }
        return out;
    }

private:
    enum class Asked { Object, Erase, Layer };

    void askObject(ToolHost& host) {
        asked_ = Asked::Object;
        const char* options = "Through (T)/Erase (E)/Layer (L)";
        if (through_) {
            host.prompt(msg("OFFSET (through a point) Select the object to offset, type a distance or choose [{}] [Enter = done]:", options));
        } else {
            host.prompt(msg(
                "OFFSET (d = {}) Select the object to offset, type a distance or choose [{}] [Enter = done]:",
                shownLength(host.document(), distance_), options
            ));
        }
    }

    /// Of the new object; through a point when that was chosen.
    [[nodiscard]] double distanceTo(const EntityGeometry& geometry, const geo::Vec2& point) const {
        if (!through_) {
            return distance_;
        }
        if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
            return std::abs((line->end - line->start).normalized().cross(point - line->start));
        }
        if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
            return std::abs(arc->center.distanceTo(point) - arc->radius);
        }
        return std::visit([&](const auto& shape) { return shape.distanceToPoint(point); }, geometry);
    }

    /// Regions and polylines take a while, yet only the side of the cursor
    /// matters to them.
    [[nodiscard]] std::vector<core::model::EntityGeometry> offsetFor(
        const core::model::Entity& entity, const geo::Vec2& target
    ) const {
        const auto* region = std::get_if<geo::Region>(&entity.geometry);
        const auto* line = std::get_if<geo::Polyline>(&entity.geometry);
        const double distance = distanceTo(entity.geometry, target);
        if (region == nullptr && line == nullptr) {
            return core::model::offsetObject(entity.geometry, distance, target);
        }
        const Shown wanted{entity.id, line ? geo::isLeftOf(*line, target) : region->contains(target), distance};
        if (shown_ != wanted) {
            shownOffset_ = core::model::offsetObject(entity.geometry, distance, target);
            shown_ = wanted;
        }
        return shownOffset_;
    }

    struct Shown {
        core::model::EntityId id;
        bool side; ///< inside, or left
        double distance;
        bool operator==(const Shown&) const = default;
    };
    mutable std::optional<Shown> shown_{};
    mutable std::vector<core::model::EntityGeometry> shownOffset_{};
    double distance_{0.0};
    bool through_{false};
    Asked asked_{Asked::Object};
    std::optional<core::model::EntityId> target_{};
};

/// Erases the selection as soon as there is one.
class EraseTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Erase; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        const auto selection = host.selection();
        std::vector<core::model::EntityId> ids(selection.begin(), selection.end());
        const auto count = ids.size();
        host.execute(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(ids), "ERASE"));
        host.clearSelection();
        host.prompt(msg("ERASE Objects erased: {}", count));
        markFinished();
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

} // namespace

std::unique_ptr<Tool> makeModifyTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::Move:
            return std::make_unique<MoveTool>();
        case ToolKind::Copy:
            return std::make_unique<CopyTool>();
        case ToolKind::Rotate:
            return std::make_unique<RotateTool>();
        case ToolKind::Scale:
            return std::make_unique<ScaleTool>();
        case ToolKind::Mirror:
            return std::make_unique<MirrorTool>();
        case ToolKind::Offset:
            return std::make_unique<OffsetTool>();
        case ToolKind::Erase:
            return std::make_unique<EraseTool>();
        default:
            return nullptr;
    }
}

} // namespace pongocad::tools::detail
