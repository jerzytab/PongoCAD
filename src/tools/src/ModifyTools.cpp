// Tools that change existing objects: PRZESUŃ, KOPIUJ, OBRÓĆ, SKALA, LUSTRO,
// ODSUNIĘCIE, WYMAŻ.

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
    for (const auto id : selection) {
        if (const auto* entity = document.findEntity(id)) {
            out.shapes.push_back(PreviewShape{map(entity->geometry), PreviewStyle::Ghost});
        }
    }
}

/// Picking the base point with the cursor sets the scale factor as
/// distance / kScaleReferenceLength.
constexpr double kScaleReferenceLength = 50.0;

double cursorScaleFactor(const geo::Vec2& base, const geo::Vec2& cursor) noexcept {
    return std::clamp(base.distanceTo(cursor) / kScaleReferenceLength, 0.05, 100.0);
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
        host.prompt("Polecenie:");
        markFinished();
    }
};

/// PRZESUŃ and KOPIUJ: displacement from the base point.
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
        out.labels.push_back(
            PreviewLabel{geo::midpoint(base, target), 10.0, -24.0, shownLength(document, base.distanceTo(target)), true}
        );
        return out;
    }
};

class MoveTool final : public DisplaceTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Move; }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "PRZESUŃ Określ punkt bazowy:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "PRZESUŃ Określ drugi punkt przemieszczenia lub wpisz odległość:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const auto delta = point - base;
        modifySelection(host, "PRZESUŃ", [&](const EntityGeometry& g) {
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
    [[nodiscard]] const char* basePrompt() const noexcept override { return "KOPIUJ Określ punkt bazowy:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "KOPIUJ Określ drugi punkt [lub Enter/Esc aby zakończyć]:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        const auto delta = point - base;
        copySelection(host, "KOPIUJ", [&](const EntityGeometry& g) {
            return core::model::translateGeometry(g, delta);
        });
        host.prompt("KOPIUJ Określ kolejny punkt wstawienia [lub Enter/Esc aby zakończyć]:");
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
        host.prompt(std::format("OBRÓĆ Obrócono o {}.", core::model::formatSpan(units, turned)));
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
        out.labels.push_back(PreviewLabel{target, 18.0, -24.0, core::model::formatTurn(document.units(), angle.radians()), true});
        return out;
    }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "OBRÓĆ Określ punkt bazowy obrotu:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "OBRÓĆ Określ kąt obrotu kursorem lub wpisz kąt:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        rotate(host, base, (point - base).angle());
        done(host);
    }

private:
    static void rotate(ToolHost& host, const geo::Vec2& base, geo::Angle angle) {
        modifySelection(host, "OBRÓĆ", [&](const EntityGeometry& g) {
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
        host.prompt(std::format("SKALA Przeskalowano ze współczynnikiem {}.", fixed(value, 3)));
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
        addGhosts(out, document, selection, [&](const EntityGeometry& g) {
            return core::model::scaleGeometry(g, base, factor);
        });
        addGuide(out, base, target);
        out.labels.push_back(PreviewLabel{target, 18.0, -24.0, "×" + fixed(factor, 3), true});
        return out;
    }

protected:
    [[nodiscard]] const char* basePrompt() const noexcept override { return "SKALA Określ punkt bazowy skali:"; }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "SKALA Określ współczynnik skali (np. 2 lub 0.5) lub wskaż odległość:";
    }

    void apply(ToolHost& host, const geo::Vec2& base, const geo::Vec2& point) override {
        scale(host, base, cursorScaleFactor(base, point));
        done(host);
    }

private:
    static void scale(ToolHost& host, const geo::Vec2& base, double factor) {
        modifySelection(host, "SKALA", [&](const EntityGeometry& g) {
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
        return "LUSTRO Określ pierwszy punkt linii odbicia:";
    }
    [[nodiscard]] const char* secondPrompt() const noexcept override {
        return "LUSTRO Określ drugi punkt linii odbicia:";
    }

    void apply(ToolHost& host, const geo::Vec2& p1, const geo::Vec2& p2) override {
        if (!geo::areClose(p1, p2)) {
            copySelection(host, "LUSTRO", [&](const EntityGeometry& g) {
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
            host.prompt(std::format(
                "ODSUNIĘCIE (d = {}) Określ punkt po stronie odsunięcia lub wpisz nową odległość:",
                shownLength(host.document(), distance_)
            ));
        } else {
            host.prompt(std::format(
                "ODSUNIĘCIE (d = {}) Wybierz obiekt do odsunięcia lub wpisz odległość:", shownLength(host.document(), distance_)
            ));
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!target_) {
            target_ = host.pickEntity(point);
            if (target_) {
                host.prompt(std::format(
                    "ODSUNIĘCIE (d = {}) Określ punkt po stronie odsunięcia lub wpisz odległość:",
                    shownLength(host.document(), distance_)
                ));
            } else {
                host.prompt("ODSUNIĘCIE Kliknij bezpośrednio w obiekt (linię, łuk, okrąg, polilinię, elipsę, splajn, region):");
            }
            return;
        }
        if (const auto* entity = host.document().findEntity(*target_)) {
            std::vector<AddEntitiesCommand::NewEntitySpec> specs;
            for (auto& offset : core::model::offsetObject(entity->geometry, distance_, point)) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(offset)));
            }
            if (!specs.empty()) {
                host.execute(std::make_unique<AddEntitiesCommand>(std::move(specs), "ODSUNIĘCIE"));
            }
        }
        target_.reset();
        host.prompt(std::format(
            "ODSUNIĘCIE (d = {}) Wybierz kolejny obiekt do odsunięcia [lub Enter/Esc]:", shownLength(host.document(), distance_)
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
            host.prompt(std::format(
                "ODSUNIĘCIE Ustawiono d = {}. Wybierz obiekt do odsunięcia:", shownLength(host.document(), distance_)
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
        host.execute(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(ids), "WYMAŻ"));
        host.clearSelection();
        host.prompt(std::format("WYMAŻ Usunięto obiektów: {}", count));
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
