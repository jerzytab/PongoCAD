// PROSTA and PÓŁPROSTA: lines without an end.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/ConstructionLine.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Entity.hpp>

#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <string>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// The straight object under the point, or the side of a polyline there.
std::optional<geo::ConstructionLine> straightAt(const model::EntityGeometry& geometry, const geo::Vec2& point) {
    if (const auto* line = std::get_if<geo::ConstructionLine>(&geometry)) {
        return *line;
    }
    if (const auto* segment = std::get_if<geo::LineSegment>(&geometry)) {
        return geo::ConstructionLine::through(segment->start, segment->end);
    }
    std::optional<geo::ConstructionLine> best;
    if (std::holds_alternative<geo::Polyline>(geometry) || std::holds_alternative<geo::Region>(geometry)) {
        double nearest = std::numeric_limits<double>::infinity();
        for (const auto& piece : model::explodeGeometry(geometry)) {
            const auto line = std::holds_alternative<geo::LineSegment>(piece) ? straightAt(piece, point) : std::nullopt;
            const double distance = std::visit([&](const auto& g) { return g.distanceToPoint(point); }, piece);
            if (distance < nearest) {
                nearest = distance;
                best = line; // none on an arc
            }
        }
    }
    return best;
}

/// Each point gives one more line until Enter.
class ConstructionLineTool final : public Tool {
public:
    explicit ConstructionLineTool(ToolKind kind) : ray_{kind == ToolKind::Ray} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return ray_ ? ToolKind::Ray : ToolKind::ConstructionLine; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ != Stage::PickReference && stage_ != Stage::PickParallel;
    }

    void start(ToolHost& host) override { ask(host, Stage::Base); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Base:
                points_.assign(1, point);
                ask(host, Stage::Through);
                return;
            case Stage::Fixed:
                add(host, geo::ConstructionLine{point, direction_, false});
                return;
            case Stage::Angle:
                // Two points show the angle as well.
                if (points_.empty()) {
                    points_.push_back(point);
                    ask(host, Stage::Angle);
                } else if (const auto line = geo::ConstructionLine::through(points_[0], point)) {
                    fix(host, line->direction);
                }
                return;
            case Stage::PickReference:
                if (const auto line = pick(host, point)) {
                    reference_ = line->direction;
                    relative_ = true;
                    ask(host, Stage::Angle);
                }
                return;
            case Stage::Vertex:
            case Stage::FirstArm:
                if (points_.empty() || !geo::areClose(points_.back(), point)) {
                    points_.push_back(point);
                    ask(host, stage_ == Stage::Vertex ? Stage::FirstArm : Stage::Through);
                }
                return;
            case Stage::Distance:
                // Shown by two points, or by a point from the first one.
                if (points_.empty()) {
                    points_.push_back(point);
                    host.prompt("XLINE Specify the second point:");
                } else {
                    onNumber(host, points_[0].distanceTo(point), point);
                }
                return;
            case Stage::PickParallel:
                if ((parallelTo_ = pick(host, point))) {
                    ask(host, Stage::Side);
                }
                return;
            case Stage::Through:
            case Stage::Side:
                if (const auto line = lineAt(point)) {
                    add(host, *line);
                    if (stage_ == Stage::Side) {
                        ask(host, Stage::PickParallel);
                    }
                }
                return;
        }
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ != Stage::Angle ? NumberKind::Length : relative_ ? NumberKind::Turn : NumberKind::Direction;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ == Stage::Angle) {
            fix(host, reference_.rotated(geo::Angle::fromDegrees(value)));
            return true;
        }
        if (stage_ == Stage::Distance) {
            if (value <= geo::kDefaultEps) {
                return false;
            }
            host.settings().offsetDistance = value;
            distance_ = value;
            ask(host, Stage::PickParallel);
            return true;
        }
        if (stage_ == Stage::Through && !points_.empty() && value > geo::kDefaultEps) {
            onPoint(host, pointTowards(points_[0], cursor, value));
            return true;
        }
        return false;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto is = [&](std::string_view shortForm, std::string_view longForm) {
            return keyword == shortForm || keyword == longForm;
        };
        if (stage_ == Stage::Base && !ray_) {
            if (is("P", "POZIOM") || is("H", "HOR")) {
                fix(host, {1.0, 0.0});
            } else if (is("I", "PION") || is("V", "VER")) {
                fix(host, {0.0, 1.0});
            } else if (is("K", "KĄT") || is("A", "ANG")) {
                ask(host, Stage::Angle);
            } else if (is("D", "DWUSIECZNA") || is("B", "BISECT")) {
                bisects_ = true;
                ask(host, Stage::Vertex);
            } else if (is("O", "ODSUŃ") || is("OFFSET", "ODSUN")) {
                distance_ = host.settings().offsetDistance;
                ask(host, Stage::Distance);
            } else {
                return false;
            }
            return true;
        }
        if (stage_ == Stage::Angle && (is("O", "ODNIESIENIE") || is("R", "REFERENCE"))) {
            ask(host, Stage::PickReference);
            return true;
        }
        if (stage_ == Stage::Distance && (is("P", "PRZEZ") || is("T", "THROUGH"))) {
            distance_.reset();
            ask(host, Stage::PickParallel);
            return true;
        }
        return false;
    }

    /// Enter takes the distance or angle offered, and ends the rest.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::Distance) {
            ask(host, Stage::PickParallel);
        } else if (stage_ == Stage::Angle && points_.empty()) {
            fix(host, reference_);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        const bool aims = stage_ == Stage::Through || stage_ == Stage::FirstArm || stage_ == Stage::Angle;
        return aims && !points_.empty() ? std::optional{points_.front()} : std::nullopt;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (const auto line = lineAt(target)) {
            out.shapes.push_back({*line, PreviewStyle::Rubber});

            out.labels.push_back({target, 18.0, -24.0, core::model::formatDirection(document.units(), line->direction.angle().radians()), false});
        }
        const bool guided = stage_ == Stage::FirstArm || stage_ == Stage::Angle || stage_ == Stage::Distance || bisects_;
        if (guided && !points_.empty()) {
            out.shapes.push_back({geo::LineSegment{points_.front(), target}, PreviewStyle::Guide});
        }
        if (bisects_ && stage_ == Stage::Through) {
            out.shapes.push_back({geo::LineSegment{points_[0], points_[1]}, PreviewStyle::Guide});
        }
        return out;
    }

private:
    enum class Stage {
        Base,
        Through,       ///< another point of the line, or the other arm of the angle to halve
        Fixed,         ///< a point of a line in a set direction
        Angle,
        PickReference, ///< what the angle is measured from
        Vertex,        ///< of the angle to halve
        FirstArm,
        Distance,
        PickParallel,
        Side
    };

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Base:
                host.prompt(ray_ ? "RAY Specify the start point:"
                                 : "XLINE Specify a point or [Hor/Ver/Ang/Bisect/Offset]:");
                break;
            case Stage::Through:
                host.prompt(bisects_ ? "XLINE Specify a point on the second side of the angle [Enter = done]:"
                                     : msg("{} Specify the through point [Enter = done]:", name()));
                break;
            case Stage::Fixed:
                host.prompt("XLINE Specify the through point [Enter = done]:");
                break;
            case Stage::Angle: {
                const bool shown = !points_.empty();

                host.prompt(shown ? Message{"XLINE Specify the second point of the angle:"}
                            : relative_ ? Message{"XLINE Enter the angle from the selected line <0>:"}
                                       : msg("XLINE Enter the angle of the line or [Reference] <{}>:",
                                             core::model::formatDirection(host.document().units(), 0.0)));
                break;
            }
            case Stage::PickReference:
                host.prompt("XLINE Select the line the angle is measured from:");
                break;
            case Stage::Vertex:
                host.prompt("XLINE Specify the angle vertex:");
                break;
            case Stage::FirstArm:
                host.prompt("XLINE Specify a point on the first side of the angle:");
                break;
            case Stage::Distance:
                points_.clear();
                host.prompt(msg(
                    "XLINE Specify the offset distance or [Through] <{}>:", shownLength(host.document(), *distance_)
                ));
                break;
            case Stage::PickParallel:
                points_.clear();
                parallelTo_.reset();
                host.prompt("XLINE Select the line to be parallel to [Enter = done]:");
                break;
            case Stage::Side:
                host.prompt(distance_ ? "XLINE Specify the side to offset:" : "XLINE Specify the through point:");
                break;
        }
    }

    [[nodiscard]] std::string_view name() const noexcept { return ray_ ? "PÓŁPROSTA" : "PROSTA"; }

    void fix(ToolHost& host, const geo::Vec2& direction) {
        direction_ = direction.normalized();
        points_.clear();
        ask(host, Stage::Fixed);
    }

    [[nodiscard]] std::optional<geo::ConstructionLine> pick(ToolHost& host, const geo::Vec2& point) const {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        auto line = entity != nullptr ? straightAt(entity->geometry, point) : std::nullopt;
        if (!line) {
            host.prompt("XLINE Click a line, a construction line or a straight polyline segment:");
        }
        return line;
    }

    /// The line that a click at `point` would add.
    [[nodiscard]] std::optional<geo::ConstructionLine> lineAt(const geo::Vec2& point) const {
        if (stage_ == Stage::Fixed) {
            return geo::ConstructionLine{point, direction_, false};
        }
        if (stage_ == Stage::Side) {
            const auto across = parallelTo_->direction.perpCcw();
            const double off = (point - parallelTo_->base).dot(across);
            const double by = distance_ ? std::copysign(*distance_, off) : off;
            return geo::ConstructionLine{parallelTo_->base + across * by, parallelTo_->direction, false};
        }
        if (stage_ != Stage::Through) {
            return std::nullopt;
        }
        const auto line = geo::ConstructionLine::through(points_[0], point, ray_);
        if (!line || !bisects_) {
            return line;
        }
        const auto arm = (points_[1] - points_[0]).normalized();
        const auto middle = arm + line->direction;
        // Arms in one line: straight across.
        const auto along = middle.length() > 1e-9 ? middle.normalized() : arm.perpCcw();
        return geo::ConstructionLine{points_[0], along, false};
    }

    void add(ToolHost& host, const geo::ConstructionLine& line) {
        host.execute(std::make_unique<core::commands::AddEntityCommand>(line, ray_ ? "PÓŁPROSTA" : "PROSTA"));
    }

    bool ray_;
    Stage stage_{Stage::Base};
    bool bisects_{false};
    geo::Vec2 direction_{1.0, 0.0};
    geo::Vec2 reference_{1.0, 0.0};
    bool relative_{false}; ///< the angle is counted from reference_
    std::optional<double> distance_; ///< none: through a point
    std::optional<geo::ConstructionLine> parallelTo_;
};

} // namespace

std::unique_ptr<Tool> makeConstructionLineTool(ToolKind kind) {
    return std::make_unique<ConstructionLineTool>(kind);
}

} // namespace microcad::tools::detail
