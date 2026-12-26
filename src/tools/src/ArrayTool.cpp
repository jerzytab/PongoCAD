// ARRAY: copies of the selection in rows and columns, or around a point.

#include "BuiltinTools.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

#include <microcad/core/model/Measure.hpp>
#include <microcad/tools/ArrayForm.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Placement = ArrayPlacement;

std::optional<int> wholeNumber(double value) {
    if (value < 1.0 || value > static_cast<double>(kMostArrayed) || value != std::floor(value)) {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

class ArrayTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Array; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ == Stage::Spacing || stage_ == Stage::RowSpacing || stage_ == Stage::Centre || stage_ == Stage::Base;
    }
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return stage_ == Stage::Spacing; }

    void start(ToolHost& host) override {
        ucs_ = host.document().ucs();
        for (const auto id : host.selection()) {
            if (const auto* entity = host.document().findEntity(id)) {
                bounds_.expandToInclude(inUcs(*entity));
            }
        }
        if (const auto* only = bounds_.isValid() || host.selection().empty() ? nullptr : host.document().findEntity(host.selection().front())) {
            bounds_.expandToInclude(core::model::computeGripPoints(only->geometry).front()); // construction lines
        }
        ask(host, Stage::Kind);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto offset = ucs_.directionFromWorld(point - start());
        if (stage_ == Stage::Spacing) {
            setSpacing(host, offset);
        } else if (stage_ == Stage::RowSpacing) {
            setSpacing(host, {spacing_.x, offset.y});
        } else if (stage_ == Stage::Centre) {
            centre_ = point;
            points_.assign(1, point);
            ask(host, Stage::Count);
        } else if (stage_ == Stage::Base) {
            base_ = point;
            ask(host, Stage::Kind);
        } else if (stage_ == Stage::Path) {
            pickPath(host, point);
        }
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Angle ? NumberKind::Turn : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        auto& settings = host.settings();
        switch (stage_) {
            case Stage::Columns:
            case Stage::Rows:
            case Stage::Count: {
                const auto count = wholeNumber(value);
                if (!count) {
                    host.prompt("ARRAY Enter a whole number, at least 1.");
                    ask(host, stage_);
                    return true;
                }
                if (stage_ == Stage::Columns) {
                    settings.arrayColumns = *count;
                    ask(host, Stage::Rows);
                } else if (stage_ == Stage::Rows) {
                    settings.arrayRows = *count;
                    rowsKnown(host);
                } else {
                    settings.arrayCount = *count;
                    countKnown(host);
                }
                return true;
            }
            case Stage::Spacing:
                if (columns_ == 1) {
                    setSpacing(host, {0.0, value});
                } else if (rows_ == 1) {
                    setSpacing(host, {value, 0.0});
                } else if (geo::isZero(value)) {
                    setSpacing(host, {}); // explains
                } else {
                    spacing_.x = value;
                    ask(host, Stage::RowSpacing);
                }
                return true;
            case Stage::RowSpacing:
                setSpacing(host, {spacing_.x, value});
                return true;
            case Stage::Angle:
                if (geo::isZero(value) || std::abs(value) > 360.0) {
                    host.prompt("ARRAY Enter an angle from -360 to 360 degrees other than zero.");
                    ask(host, stage_);
                    return true;
                }
                settings.arrayAngle = value;
                angle_ = value;
                ask(host, Stage::Turn);
                return true;
            case Stage::PathCount: {
                const auto count = wholeNumber(value);
                if (!count) {
                    host.prompt("ARRAY Enter a whole number, at least 1.");
                    ask(host, stage_);
                } else if (isReasonable(host, static_cast<std::size_t>(*count))) {
                    settings.arrayCount = *count;
                    layPath(host, model::dividedAt(path_, pathStart_ ? *count - 1 : *count), true);
                } else {
                    ask(host, stage_);
                }
                return true;
            }
            case Stage::PathStep: {
                const double length = model::curveLength(path_).value_or(0.0);
                if (value <= geo::kDefaultEps || value > length) {
                    host.prompt(msg("ARRAY Enter a spacing above zero and not above the length of the path ({}).", shownLength(host.document(), length)));
                    ask(host, stage_);
                } else if (isReasonable(host, static_cast<std::size_t>(length / value) + 1)) {
                    layPath(host, model::measuredAt(path_, value, pathStart_ ? pathStart_->point : picked_), false);
                } else {
                    ask(host, stage_);
                }
                return true;
            }
            case Stage::Kind:
            case Stage::Centre:
            case Stage::Turn:
            case Stage::Base:
            case Stage::Path:
            case Stage::PathAlign:
                break;
        }
        return false;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ == Stage::Kind) {
            if (keyword == "R") {
                ask(host, Stage::Columns);
            } else if (keyword == "P") {
                ask(host, Stage::Centre);
            } else if (keyword == "PA") {
                ask(host, Stage::Path);
            } else if (keyword == "B") {
                ask(host, Stage::Base);
            } else {
                return false;
            }
            return true;
        }
        if (stage_ == Stage::PathCount && keyword == "S") {
            ask(host, Stage::PathStep);
            return true;
        }
        if (stage_ == Stage::Turn || stage_ == Stage::PathAlign) {
            if (keyword == "Y") {
                turnItems_ = true;
            } else if (keyword == "N") {
                turnItems_ = false;
            } else {
                return false;
            }
            apply(host);
            return true;
        }
        return false;
    }

    /// Enter takes the value offered.
    void finish(ToolHost& host) override {
        const auto& settings = host.settings();
        switch (stage_) {
            case Stage::Kind:
                onKeyword(host, "R");
                break;
            case Stage::Columns:
                onNumber(host, settings.arrayColumns, {});
                break;
            case Stage::Rows:
                onNumber(host, settings.arrayRows, {});
                break;
            case Stage::Count:
                onNumber(host, settings.arrayCount, {});
                break;
            case Stage::Angle:
                onNumber(host, settings.arrayAngle, {});
                break;
            case Stage::Turn:
            case Stage::PathAlign:
                onKeyword(host, "Y");
                break;
            case Stage::PathCount:
                onNumber(host, settings.arrayCount, {});
                break;
            case Stage::PathStep:
                ask(host, Stage::PathCount);
                break;
            case Stage::Base:
                ask(host, Stage::Kind);
                break;
            case Stage::Path:
            case Stage::Spacing:
                setSpacing(host, usualSpacing());
                break;
            case Stage::RowSpacing:
                setSpacing(host, {spacing_.x, usualSpacing().y});
                break;
            case Stage::Centre:
                Tool::finish(host);
                break;
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> selection, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        std::vector<Placement> placements;
        if (stage_ == Stage::Spacing || stage_ == Stage::RowSpacing) {
            const auto offset = ucs_.directionFromWorld(target - start());
            const geo::Vec2 spacing{stage_ == Stage::Spacing ? offset.x : spacing_.x, offset.y};
            placements = grid(spacing);
            out.labels.push_back(PreviewLabel{
                target, 18.0, -24.0,
                std::format("{} × {}   {} × {}", columns_, rows_, shownLength(document, spacing.x), shownLength(document, spacing.y)), true
            });
            addGuide(out, start(), target);
        } else if (stage_ == Stage::Angle || stage_ == Stage::Turn) {
            placements = circle();
        } else if (stage_ == Stage::PathAlign) {
            placements = alongPath();
        }
        for (const auto& placement : placements) {
            for (const auto id : selection) {
                if (out.shapes.size() >= kMaxGhosts) {
                    return out;
                }
                if (const auto* entity = document.findEntity(id)) {
                    out.shapes.push_back(PreviewShape{placement.of(entity->geometry), PreviewStyle::Ghost});
                }
            }
        }
        return out;
    }

private:
    enum class Stage {
        Kind, Columns, Rows, Spacing, RowSpacing, Centre, Count, Angle, Turn, Base, Path, PathCount, PathStep, PathAlign
    };

    void pickPath(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto length = entity != nullptr ? model::curveLength(entity->geometry) : std::nullopt;
        if (!length || std::ranges::contains(host.selection(), *id)) {
            host.prompt("ARRAY The path is a line, polyline, arc, circle, ellipse or spline, and none of the objects.");
            ask(host, Stage::Path);
            return;
        }
        path_ = entity->geometry;
        picked_ = point;
        pathStart_.reset();
        pathEnd_.reset();
        if (const auto ends = model::openEnds(path_)) {
            const auto middle = base_.value_or(ucs_.toWorld(bounds_.center()));
            const bool turned = ends->second.distanceTo(middle) < ends->first.distanceTo(middle);
            pathStart_ = model::nearestOn(path_, turned ? ends->second : ends->first);
            pathEnd_ = model::nearestOn(path_, turned ? ends->first : ends->second);
        }
        ask(host, Stage::PathCount);
    }

    /// The object stays where it is, as if it was at the first point.
    void layPath(ToolHost& host, std::vector<model::CurvePoint> points, bool withEnd) {
        if (pathStart_) {
            points.insert(points.begin(), *pathStart_);
            if (withEnd && pathEnd_) {
                points.push_back(*pathEnd_);
            }
        }
        along_ = std::move(points);
        ask(host, Stage::PathAlign);
    }

    [[nodiscard]] std::vector<Placement> alongPath() const {
        std::vector<Placement> out;
        for (std::size_t i = 1; i < along_.size(); ++i) {
            const auto turn = turnItems_ ? along_[i].direction.angle() - along_.front().direction.angle() : geo::Angle{};
            const auto held = base_.value_or(along_.front().point);
            out.push_back(Placement{held, turn, along_[i].point - along_.front().point});
        }
        return out;
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        const auto& settings = host.settings();
        switch (stage) {
            case Stage::Kind:
                host.prompt("ARRAY Enter the type [Rectangular (R)/Path (PA)/Polar (P)/Base point (B)] <R>:");
                break;
            case Stage::Columns:
                host.prompt(msg("ARRAY Enter the number of columns <{}>:", settings.arrayColumns));
                break;
            case Stage::Rows:
                host.prompt(msg("ARRAY Enter the number of rows <{}>:", settings.arrayRows));
                break;
            case Stage::Spacing: {
                const auto usual = usualSpacing();
                if (columns_ == 1 || rows_ == 1) {
                    host.prompt(msg(
                        "ARRAY Pick or type the spacing between {} <{}>:", columns_ == 1 ? "rows" : "columns",
                        shownLength(host.document(), columns_ == 1 ? usual.y : usual.x)
                    ));
                } else {
                    host.prompt(msg(
                        "ARRAY Pick the spacings or type the spacing between columns <{} × {}>:", shownLength(host.document(), usual.x),
                        shownLength(host.document(), usual.y)
                    ));
                }
                break;
            }
            case Stage::RowSpacing:
                host.prompt(msg("ARRAY Enter the spacing between rows <{}>:", shownLength(host.document(), usualSpacing().y)));
                break;
            case Stage::Centre:
                host.prompt("ARRAY Specify the center of the polar array:");
                break;
            case Stage::Count:
                host.prompt(msg("ARRAY Enter the number of items including the original <{}>:", settings.arrayCount));
                break;
            case Stage::Angle:
                host.prompt(msg(
                    "ARRAY Enter the angle to fill <{}>:",
                    model::formatSpan(host.document().units(), model::turnSign(host.document().units()) * geo::Angle::fromDegrees(settings.arrayAngle).radians())
                ));
                break;
            case Stage::Turn:
                host.prompt("ARRAY Rotate the items around the center? [Yes (Y)/No (N)] <Y>:");
                break;
            case Stage::Base:
                host.prompt("ARRAY Specify the base point of the objects:");
                break;
            case Stage::Path:
                host.prompt("ARRAY Select the path, a line or a curve:");
                break;
            case Stage::PathCount:
                host.prompt(msg("ARRAY Enter the number of items along the path or [Spacing (S)] <{}>:", settings.arrayCount));
                break;
            case Stage::PathStep:
                host.prompt("ARRAY Enter the spacing along the path:");
                break;
            case Stage::PathAlign:
                host.prompt("ARRAY Turn the items along the path? [Yes (Y)/No (N)] <Y>:");
                break;
        }
    }

    /// False, with the reason said, when the array would be one item or huge.
    bool isReasonable(ToolHost& host, std::size_t items) const {
        if (items < 2) {
            host.prompt("ARRAY An array needs at least 2 items.");
            return false;
        }
        if ((items - 1) * host.selection().size() > kMostArrayed) {
            host.prompt(msg("ARRAY Too many objects (at most {}).", kMostArrayed));
            return false;
        }
        return true;
    }

    void rowsKnown(ToolHost& host) {
        columns_ = host.settings().arrayColumns;
        rows_ = host.settings().arrayRows;
        if (!isReasonable(host, static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_))) {
            ask(host, Stage::Columns);
            return;
        }
        points_.assign(1, start());
        ask(host, Stage::Spacing);
    }

    void countKnown(ToolHost& host) {
        count_ = host.settings().arrayCount;
        if (!isReasonable(host, static_cast<std::size_t>(count_))) {
            ask(host, Stage::Count);
            return;
        }
        angle_ = host.settings().arrayAngle;
        ask(host, Stage::Angle);
    }

    void setSpacing(ToolHost& host, const geo::Vec2& spacing) {
        if ((columns_ > 1 && geo::isZero(spacing.x)) || (rows_ > 1 && geo::isZero(spacing.y))) {
            host.prompt("ARRAY The spacing cannot be zero, the copies would lie on each other.");
            ask(host, stage_);
            return;
        }
        spacing_ = spacing;
        columnsAndRows_ = true;
        apply(host);
    }

    [[nodiscard]] geo::BoundingBox inUcs(const model::Entity& entity) const {
        if (!ucs_.isTurned()) {
            const auto box = entity.boundingBox();
            return {ucs_.fromWorld(box.min), ucs_.fromWorld(box.max)};
        }
        auto turned = entity;
        turned.geometry = model::translateGeometry(model::rotateGeometry(entity.geometry, ucs_.origin, -ucs_.angle), -ucs_.origin);
        return turned.boundingBox();
    }

    /// Half of the object's size left free between the copies.
    [[nodiscard]] geo::Vec2 usualSpacing() const {
        const auto spaced = [](double size) { return size > geo::kDefaultEps ? 1.5 * size : 10.0; };
        return {spaced(bounds_.width()), spaced(bounds_.height())};
    }

    /// Without the original.
    [[nodiscard]] std::vector<Placement> grid(const geo::Vec2& spacing) const {
        std::vector<Placement> out;
        for (int row = 0; row < rows_; ++row) {
            for (int column = 0; column < columns_; ++column) {
                if (row > 0 || column > 0) {
                    out.push_back(Placement{{}, {}, ucs_.directionToWorld({column * spacing.x, row * spacing.y})});
                }
            }
        }
        return out;
    }

    [[nodiscard]] std::vector<Placement> circle() const {
        // A full circle has no last item on top of the first.
        const bool full = geo::isZero(std::abs(angle_) - 360.0);
        const double step = angle_ / (full ? count_ : count_ - 1);
        std::vector<Placement> out;
        for (int i = 1; i < count_; ++i) {
            const auto turn = geo::Angle::fromDegrees(step * i);
            if (turnItems_) {
                out.push_back(Placement{centre_, turn, {}});
            } else {
                const auto middle = base_.value_or(ucs_.toWorld(bounds_.center()));
                out.push_back(Placement{{}, {}, middle.rotatedAround(centre_, turn) - middle});
            }
        }
        return out;
    }

    void apply(ToolHost& host) {
        const auto placements = !along_.empty() ? alongPath() : columnsAndRows_ ? grid(spacing_) : circle();
        const auto count = placements.size() * host.selection().size();
        if (auto command = arrayCommand(host.document(), host.selection(), placements)) {
            host.execute(std::move(command));
        }
        host.prompt(msg("ARRAY Objects added: {}", count));
        markFinished();
    }

    /// What the spacings are measured from.
    [[nodiscard]] geo::Vec2 start() const { return base_.value_or(ucs_.toWorld(bounds_.min)); }

    std::optional<geo::Vec2> base_; ///< of the objects, when chosen
    model::EntityGeometry path_{};
    geo::Vec2 picked_{};
    std::optional<model::CurvePoint> pathStart_; ///< none on a closed path
    std::optional<model::CurvePoint> pathEnd_;
    std::vector<model::CurvePoint> along_;
    Stage stage_{Stage::Kind};
    model::Ucs ucs_{};
    geo::BoundingBox bounds_{}; ///< in the UCS
    int columns_{1};
    int rows_{1};
    geo::Vec2 spacing_{};
    bool columnsAndRows_{false};
    geo::Vec2 centre_{};
    int count_{2};
    double angle_{360.0};
    bool turnItems_{true};
};

/// The array of the window, shown in the drawing before it is made.
class ArrayPreviewTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ArrayPreview; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        host.settings().arrayMade = false;
        const auto& form = host.settings().arrayForm;
        placements_ = form.placements(host.document().ucs(), middleOf(host.document(), host.selection()));
        host.prompt("ARRAYCLASSIC Press Enter to make the array, or click to go back to the window:");
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override { markFinished(); }

    void finish(ToolHost& host) override {
        if (auto command = arrayCommand(host.document(), host.selection(), placements_)) {
            host.execute(std::move(command));
            host.settings().arrayMade = true;
        }
        markFinished();
    }

    void cancel(ToolHost& /*host*/) override { markFinished(); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> selection, const geo::Vec2& /*target*/
    ) const override {
        ToolPreview out;
        for (const auto& placement : placements_) {
            for (const auto id : selection) {
                if (out.shapes.size() >= kMaxGhosts) {
                    return out;
                }
                if (const auto* entity = document.findEntity(id)) {
                    out.shapes.push_back(PreviewShape{placement.of(entity->geometry), PreviewStyle::Ghost});
                }
            }
        }
        return out;
    }

private:
    std::vector<Placement> placements_;
};

} // namespace

std::unique_ptr<Tool> makeArrayTool(ToolKind kind) {
    if (kind == ToolKind::ArrayPreview) {
        return std::make_unique<ArrayPreviewTool>();
    }
    return std::make_unique<ArrayTool>();
}

} // namespace microcad::tools::detail
