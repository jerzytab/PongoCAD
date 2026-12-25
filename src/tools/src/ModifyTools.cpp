// Tools that change existing objects: MOVE, COPY, ROTATE, SCALE, MIRROR,
// OFFSET, ERASE.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/PolylineOffset.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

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
    [[nodiscard]] const char* basePrompt() const noexcept override { return "MOVE Specify the base point:"; }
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
    [[nodiscard]] const char* basePrompt() const noexcept override { return "COPY Specify the base point:"; }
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

class RotateTool final : public SelectionTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Rotate; }

    [[nodiscard]] NumberKind numberKind() const noexcept override { return NumberKind::Turn; }

    /// Typed angle in degrees.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (points_.empty()) {
            return false;
        }
        rotate(host, points_.front(), geo::Angle::fromDegrees(value));
        const auto& units = host.document().units();
        const double turned = core::model::turnSign(units) * geo::Angle::fromDegrees(value).radians();
        host.prompt(msg("ROTATE Rotated by {}.", core::model::formatSpan(units, turned)));
        markFinished();
        return true;
    }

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
        const auto angle = (target - base).angle();
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::rotateGeometry(g, base, angle);
        });
        addGuide(out, base, target);
        out.fieldBase = base;
        out.labels.push_back(
            {target, 18.0, -24.0, core::model::formatTurn(document.units(), angle.radians()), true, PreviewField::Turn}
        );
        return out;
    }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "ROTATE Specify the base point of the rotation:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "ROTATE Specify the rotation angle with the cursor or type it:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        rotate(host, base, (point - base).angle());
        done(host);
    }

private:
    static void rotate(ToolHost& host, const geo::Vec2& base, geo::Angle angle) {
        modifySelection(host, "ROTATE", [&](const EntityGeometry& g) {
            return core::model::rotateGeometry(g, base, angle);
        });
    }
};

class ScaleTool final : public SelectionTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Scale; }

    /// Typed scale factor.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (points_.empty() || std::abs(value) <= geo::kDefaultEps) {
            return false;
        }
        scale(host, points_.front(), value);
        host.prompt(msg("SCALE Scaled by a factor of {}.", fixed(value, 3)));
        markFinished();
        return true;
    }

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
        const double factor = cursorScaleFactor(base, target);
        if (factor <= geo::kDefaultEps) {
            return out;
        }
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::scaleGeometry(g, base, factor);
        });
        addGuide(out, base, target);
        out.fieldBase = base;
        out.fieldUnit = kScaleReferenceLength;
        out.labels.push_back({target, 18.0, -24.0, "×" + fixed(factor, 3), true, PreviewField::Length});
        return out;
    }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "SCALE Specify the base point of the scaling:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "SCALE Specify the scale factor (e.g. 2 or 0.5) or pick a distance:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const double factor = cursorScaleFactor(base, point);
        if (factor <= geo::kDefaultEps) {
            host.prompt(secondPrompt());
            return;
        }
        scale(host, base, factor);
        done(host);
    }

private:
    static void scale(ToolHost& host, const geo::Vec2& base, double factor) {
        modifySelection(host, "SCALE", [&](const EntityGeometry& g) {
            return core::model::scaleGeometry(g, base, factor);
        });
    }
};

/// Adds mirrored copies; the originals stay.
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
            host.prompt(msg(
                "OFFSET (d = {}) Select the object to offset or type a distance:", shownLength(host.document(), distance_)
            ));
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!target_) {
            target_ = host.pickEntity(point);
            if (target_) {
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
            for (auto& offset : core::model::offsetObject(entity->geometry, distance_, point)) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(offset)));
                specs.back().source.reset(); // it is another shape, not a copy
            }
            if (!specs.empty()) {
                host.execute(std::make_unique<AddEntitiesCommand>(std::move(specs), "OFFSET"));
            }
        }
        target_.reset();
        host.prompt(msg(
            "OFFSET (d = {}) Select the next object to offset [or Enter/Esc]:", shownLength(host.document(), distance_)
        ));
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (value <= geo::kDefaultEps) {
            return false;
        }
        distance_ = value;
        host.settings().offsetDistance = value;
        if (target_) {
            onPoint(host, cursor);
        } else {
            host.prompt(msg(
                "OFFSET Set d = {}. Select the object to offset:", shownLength(host.document(), distance_)
            ));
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
            out.labels.push_back(PreviewLabel{target, 16.0, -24.0, "d = " + shownLength(document, distance_), true});
        }
        return out;
    }

private:
    /// Regions and polylines take a while, yet only the side of the cursor
    /// matters to them.
    [[nodiscard]] std::vector<core::model::EntityGeometry> offsetFor(
        const core::model::Entity& entity, const geo::Vec2& target
    ) const {
        const auto* region = std::get_if<geo::Region>(&entity.geometry);
        const auto* line = std::get_if<geo::Polyline>(&entity.geometry);
        if (region == nullptr && line == nullptr) {
            return core::model::offsetObject(entity.geometry, distance_, target);
        }
        const Shown wanted{entity.id, line ? geo::isLeftOf(*line, target) : region->contains(target), distance_};
        if (shown_ != wanted) {
            shownOffset_ = core::model::offsetObject(entity.geometry, distance_, target);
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

} // namespace microcad::tools::detail
