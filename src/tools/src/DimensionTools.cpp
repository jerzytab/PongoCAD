// Dimension commands. One tool covers every kind: what is measured comes from
// points or from a picked object, then the dimension is placed.

#include "BuiltinTools.hpp"
#include "DimensionPlacing.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/SeenThrough.hpp>
#include <microcad/core/model/Ucs.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <variant>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class DimensionTool final : public Tool {
public:
    explicit DimensionTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Typing; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ != Stage::Object && stage_ != Stage::OtherLine && stage_ != Stage::Typing;
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        const bool leader = stage_ == Stage::Place && kind_ == ToolKind::DimOrdinate;
        return stage_ == Stage::Second || stage_ == Stage::ArmEnd || leader ? lastPoint() : std::nullopt;
    }

    void start(ToolHost& host) override {
        ucs_ = host.document().ucs();
        if (kind_ == ToolKind::DimLinear || kind_ == ToolKind::DimAligned || kind_ == ToolKind::DimOrdinate) {
            ask(host, Stage::First);
        } else {
            ask(host, Stage::Object);
        }
    }

    /// Enter: the other way of saying what to measure.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::First && points_.empty() && kind_ != ToolKind::DimOrdinate) {
            ask(host, Stage::Object);
        } else if (stage_ == Stage::Object && kind_ == ToolKind::DimAngular) {
            ask(host, Stage::Vertex);
        } else if (stage_ == Stage::Object && kind_ == ToolKind::Dimension) {
            ask(host, Stage::First);
        } else if (stage_ == Stage::Typing) {
            ask(host, Stage::Place);
        } else {
            Tool::finish(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Place) {
            return false;
        }
        if (keyword == "T") {
            ask(host, Stage::Typing);
            return true;
        }
        if (shape_.kind == geo::DimensionKind::Ordinate && (keyword == "X" || keyword == "Y")) {
            direction_ = directionOf(ucs_, keyword == "Y");
            ask(host, Stage::Place);
            return true;
        }
        if (shape_.kind != geo::DimensionKind::Linear) {
            return false;
        }
        if (keyword == "H") {
            direction_ = directionOf(ucs_, false);
        } else if (keyword == "V") {
            direction_ = directionOf(ucs_, true);
        } else if (keyword == "R") {
            ask(host, Stage::Direction);
            return true;
        } else {
            return false;
        }
        ask(host, Stage::Place);
        return true;
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Direction ? NumberKind::Direction : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ == Stage::Direction) {
            direction_ = geo::Angle::fromDegrees(value);
            ask(host, Stage::Place);
            return true;
        }
        const bool straight = shape_.kind == geo::DimensionKind::Linear || shape_.kind == geo::DimensionKind::Aligned;
        if (stage_ != Stage::Place || !straight || value <= geo::kDefaultEps) {
            return false;
        }
        // Distance of the dimension line from the second point, on the cursor's side.
        const auto d = placedAt(cursor);
        const auto ends = d.lineEnds();
        const auto axis = d.kind == geo::DimensionKind::Linear ? geo::Vec2::fromPolar(1.0, d.rotation)
                                                               : (ends[1] - ends[0]).normalized();
        const auto side = axis.perpCcw();
        const double sign = (cursor - d.second).dot(side) >= 0.0 ? 1.0 : -1.0;
        add(host, placedAt(d.second + side * (sign * value), d.rotation));
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::First:
                if (kind_ == ToolKind::DimOrdinate) {
                    shape_.kind = geo::DimensionKind::Ordinate;
                    shape_.first = shape_.second = point;
                    shape_.vertex = ucs_.toWorld({});
                    ask(host, Stage::Place);
                    break;
                }
                shape_.kind = kind_ == ToolKind::DimAligned ? geo::DimensionKind::Aligned : geo::DimensionKind::Linear;
                shape_.first = point;
                points_.push_back(point);
                ask(host, Stage::Second);
                break;
            case Stage::Second:
                if (geo::areClose(shape_.first, point)) {
                    host.prompt(msg("{} The points must be different. Specify the second point:", name()));
                    return;
                }
                shape_.second = point;
                ask(host, Stage::Place);
                break;
            case Stage::Object:
                pickObject(host, point);
                break;
            case Stage::OtherLine:
                pickOtherLine(host, point);
                break;
            case Stage::Vertex:
                shape_.kind = geo::DimensionKind::Angular;
                shape_.vertex = point;
                points_.push_back(point);
                ask(host, Stage::ArmEnd);
                break;
            case Stage::ArmEnd:
                if (geo::areClose(shape_.vertex, point)) {
                    host.prompt("DIMANGULAR The point must not be the vertex. Specify a point on the side:");
                    return;
                }
                (haveFirstArm_ ? shape_.second : shape_.first) = point;
                ask(host, haveFirstArm_ ? Stage::Place : Stage::ArmEnd);
                haveFirstArm_ = true;
                break;
            case Stage::StandIn:
                if (geo::areClose(point, shape_.first) || point.distanceTo(shape_.first) >= shape_.value()) {
                    host.prompt("DIMJOGGED It has to be inside the circle and not at its centre. Specify the point shown as the centre:");
                    return;
                }
                shape_.vertex = point;
                ask(host, Stage::Place);
                break;
            case Stage::Place:
                if (shape_.kind == geo::DimensionKind::JoggedRadius) {
                    shape_ = placedAt(point);
                    ask(host, Stage::Jog);
                } else {
                    add(host, placedAt(point));
                }
                break;
            case Stage::Jog:
                add(host, placedAt(point));
                break;
            case Stage::Direction:
            case Stage::Typing:
                break;
        }
    }

    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    void onText(ToolHost& host, std::string_view line) override {
        typed_.clear();
        shape_.text = line == "<>" ? std::string_view{} : line;
        ask(host, Stage::Place);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::Second || stage_ == Stage::ArmEnd) {
            addGuide(out, points_.back(), target);
            if (haveFirstArm_) {
                addGuide(out, shape_.vertex, shape_.first);
            }
        } else if (stage_ == Stage::Place || stage_ == Stage::Typing || stage_ == Stage::Direction || stage_ == Stage::Jog) {
            auto shown = measured(document, placedAt(target));
            if (stage_ == Stage::Typing) {
                shown.text = typed_ + "|";
            }
            out.shapes.push_back(PreviewShape{std::move(shown), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Stage { First, Second, Object, OtherLine, Vertex, ArmEnd, StandIn, Place, Jog, Direction, Typing };

    [[nodiscard]] const char* name() const noexcept {
        switch (kind_) {
            case ToolKind::DimLinear: return "DIMLINEAR";
            case ToolKind::DimAligned: return "DIMALIGNED";
            case ToolKind::DimRadius: return "DIMRADIUS";
            case ToolKind::DimDiameter: return "DIMDIAMETER";
            case ToolKind::DimAngular: return "DIMANGULAR";
            case ToolKind::DimArcLength: return "DIMARC";
            case ToolKind::DimOrdinate: return "DIMORDINATE";
            case ToolKind::DimJogged: return "DIMJOGGED";
            default: return "DIM";
        }
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        host.prompt(msg("{} {}", name(), question()));
    }

    [[nodiscard]] Message question() const {
        switch (stage_) {
            case Stage::First:
                return kind_ == ToolKind::DimOrdinate ? "Specify the point whose coordinate is shown:"
                    : kind_ == ToolKind::Dimension    ? "Specify the first point:"
                                                    : "Specify the first point [Enter = select object]:";
            case Stage::Second: return "Specify the second point:";
            case Stage::Object:
                switch (kind_) {
                    case ToolKind::DimArcLength: return "Select an arc:";
                    case ToolKind::DimJogged:
                    case ToolKind::DimRadius:
                    case ToolKind::DimDiameter: return "Select a circle or an arc:";
                    case ToolKind::DimAngular: return "Select an arc or the first line [Enter = vertex and two points]:";
                    case ToolKind::Dimension: return "Select a line, circle or arc [Enter = two points]:";
                    default: return "Select a line or an arc to dimension:";
                }
            case Stage::OtherLine: return "Select the second line:";
            case Stage::Vertex: return "Specify the angle vertex:";
            case Stage::ArmEnd: return haveFirstArm_ ? "Specify a point on the second side:"
                                                     : "Specify a point on the first side:";
            case Stage::StandIn: return "Specify the point shown as the centre:";
            case Stage::Jog: return "Specify the place of the jog:";
            case Stage::Place:
                if (shape_.kind == geo::DimensionKind::Ordinate) {
                    return "Specify the end of the leader or [X (X)/Y (Y)/Text (T)]:";
                }
                return shape_.kind == geo::DimensionKind::Linear
                    ? "Specify the dimension line location [Text (T)/Horizontal (H)/Vertical (V)/Rotated (R)]:"
                    : "Specify the dimension line location [Text (T)]:";
            case Stage::Direction: return "Enter the angle of the dimension line:";
            case Stage::Typing: return "Enter the dimension text (<> stands for the measured value):";
        }
        return {};
    }

    /// What is on the sheet itself comes before what a view shows there.
    [[nodiscard]] static Measurable measurableUnder(const ToolHost& host, const geo::Vec2& point) {
        const auto& document = host.document();
        if (const auto id = host.pickEntity(point)) {
            const auto* entity = document.findEntity(*id);
            if (auto found = entity != nullptr ? measurableAt(entity->geometry, point) : Measurable{};
                !std::holds_alternative<std::monostate>(found)) {
                return found;
            }
        }
        if (const auto seen = host.pickThroughView(point)) {
            const auto* view = document.findEntity(seen->view);
            const auto* object = document.findEntity(seen->object);
            if (view != nullptr && object != nullptr) {
                return measurableAt(model::geometryOnSheet(object->geometry, std::get<model::SheetView>(view->geometry)), point);
            }
        }
        return {};
    }

    void pickObject(ToolHost& host, const geo::Vec2& point) {
        const auto picked = measurableUnder(host, point);
        if (const auto* line = std::get_if<geo::LineSegment>(&picked)) {
            if (kind_ == ToolKind::DimAngular) {
                firstLine_ = *line;
                ask(host, Stage::OtherLine);
                return;
            }
            if (!needsRound()) {
                measureChord(host, line->start, line->end);
                return;
            }
        } else if (const auto* circle = std::get_if<geo::Circle>(&picked)) {
            if (kind_ != ToolKind::DimAngular && kind_ != ToolKind::DimArcLength) {
                measureRound(host, circle->center, circle->radius, true);
                return;
            }
        } else if (const auto* arc = std::get_if<geo::Arc>(&picked)) {
            if (kind_ == ToolKind::DimAngular || kind_ == ToolKind::DimArcLength) {
                shape_.kind = kind_ == ToolKind::DimAngular ? geo::DimensionKind::Angular : geo::DimensionKind::ArcLength;
                shape_.vertex = arc->center;
                shape_.first = arc->startPoint();
                shape_.second = arc->endPoint();
                shape_.linePoint = arc->midPoint();
                ask(host, Stage::Place);
            } else if (kind_ == ToolKind::DimLinear || kind_ == ToolKind::DimAligned) {
                measureChord(host, arc->startPoint(), arc->endPoint());
            } else {
                measureRound(host, arc->center, arc->radius, false);
            }
            return;
        }
        host.prompt(msg("{} This cannot be dimensioned that way. {}", name(), question()));
    }

    [[nodiscard]] bool needsRound() const noexcept {
        return kind_ == ToolKind::DimRadius || kind_ == ToolKind::DimDiameter || kind_ == ToolKind::DimJogged
            || kind_ == ToolKind::DimArcLength;
    }

    /// DIM takes the diameter of a circle, the radius of an arc and the
    /// true length of a slanted line.
    void measureRound(ToolHost& host, const geo::Vec2& center, double radius, bool whole) {
        const auto side = ucs_.directionToWorld({radius, 0.0});
        if (kind_ == ToolKind::DimLinear || kind_ == ToolKind::DimAligned) {
            measureChord(host, center - side, center + side);
            return;
        }
        const bool diameter = kind_ == ToolKind::DimDiameter || (kind_ == ToolKind::Dimension && whole);
        shape_.kind = diameter ? geo::DimensionKind::Diameter : geo::DimensionKind::Radius;
        shape_.first = diameter ? center - side : center;
        shape_.second = center + side;
        if (kind_ == ToolKind::DimJogged) {
            shape_.kind = geo::DimensionKind::JoggedRadius;
            ask(host, Stage::StandIn);
        } else {
            ask(host, Stage::Place);
        }
    }

    void measureChord(ToolHost& host, const geo::Vec2& a, const geo::Vec2& b) {
        const auto across = ucs_.directionFromWorld(b - a);
        const bool slanted = !geo::isZero(across.x) && !geo::isZero(across.y);
        const bool aligned = kind_ == ToolKind::DimAligned || (kind_ == ToolKind::Dimension && slanted);
        shape_.kind = aligned ? geo::DimensionKind::Aligned : geo::DimensionKind::Linear;
        shape_.first = a;
        shape_.second = b;
        ask(host, Stage::Place);
    }

    void pickOtherLine(ToolHost& host, const geo::Vec2& point) {
        const auto picked = measurableUnder(host, point);
        if (const auto* line = std::get_if<geo::LineSegment>(&picked)) {
            if (geo::Dimension::betweenLines(firstLine_, *line, point)) {
                shape_.kind = geo::DimensionKind::Angular;
                otherLine_ = *line;
                ask(host, Stage::Place);
                return;
            }
            host.prompt("DIMANGULAR The lines are parallel. Select the second line:");
            return;
        }
        host.prompt("DIMANGULAR No line was selected. Select the second line:");
    }

    [[nodiscard]] geo::Dimension placedAt(
        const geo::Vec2& point,
        std::optional<geo::Angle> rotation = std::nullopt
    ) const {
        auto d = shape_;
        if (otherLine_) {
            // Whichever of the four angles the cursor is in.
            if (auto angle = geo::Dimension::betweenLines(firstLine_, *otherLine_, point)) {
                d = *angle;
                d.text = shape_.text;
            }
            return d;
        }
        if (d.kind == geo::DimensionKind::Linear) {
            d.rotation = rotation ? *rotation
                : direction_      ? *direction_
                                  : directionTowards(ucs_, d.first, d.second, point);
        }
        if (stage_ == Stage::Jog) {
            d.placeJog(point);
            return d;
        }
        if (d.kind == geo::DimensionKind::Ordinate) {
            const auto way = ucs_.directionFromWorld(point - d.first);
            d.rotation = direction_ ? *direction_ : directionOf(ucs_, std::abs(way.x) > std::abs(way.y));
        }
        d.placeLine(point);
        return d;
    }

    void add(ToolHost& host, geo::Dimension d) {
        d = measured(host.document(), std::move(d));
        host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(d), name()));
        Tool::finish(host);
    }

    ToolKind kind_;
    Stage stage_{Stage::First};
    model::Ucs ucs_{};
    geo::Dimension shape_{};
    std::optional<geo::Angle> direction_;
    geo::LineSegment firstLine_{};
    std::optional<geo::LineSegment> otherLine_;
    bool haveFirstArm_{false};
    std::string typed_;
};

/// DIMCONTINUE: each dimension starts where the last one ended, on one line.
/// DIMBASELINE: all start at the same point, each line further out.
class DimensionChainTool final : public Tool {
public:
    explicit DimensionChainTool(bool baseline) : baseline_{baseline} {}

    [[nodiscard]] ToolKind kind() const noexcept override {
        return baseline_ ? ToolKind::DimBaseline : ToolKind::DimContinue;
    }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return previous_.has_value(); }

    void start(ToolHost& host) override {
        for (const auto& entity : host.document().entities() | std::views::reverse) {
            if (entity.space == host.document().currentSpace() && use(entity.geometry)) {
                break;
            }
        }
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword != "S") {
            return false;
        }
        previous_.reset();
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!previous_) {
            if (const auto id = host.pickEntity(point)) {
                if (const auto* entity = host.document().findEntity(*id)) {
                    use(entity->geometry);
                }
            }
            ask(host);
            return;
        }
        previous_ = next(host.document(), point);
        host.execute(std::make_unique<core::commands::AddEntityCommand>(*previous_, name()));
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (previous_) {
            out.shapes.push_back(PreviewShape{next(document, target), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    [[nodiscard]] const char* name() const noexcept { return baseline_ ? "DIMBASELINE" : "DIMCONTINUE"; }

    void ask(ToolHost& host) {
        host.prompt(msg(
            "{} {}", name(),
            previous_ ? "Specify the next point or [Select (S)] another dimension [Enter = done]:"
                      : "Select a linear or aligned dimension to start from:"
        ));
    }

    bool use(const model::EntityGeometry& geometry) {
        const auto* d = std::get_if<geo::Dimension>(&geometry);
        if (d == nullptr || (d->kind != geo::DimensionKind::Linear && d->kind != geo::DimensionKind::Aligned)) {
            return false;
        }
        previous_ = *d;
        if (d->kind == geo::DimensionKind::Aligned) {
            // The rest of the chain keeps its direction.
            previous_->rotation = (d->second - d->first).angle().normalizedTwoPi();
            previous_->kind = geo::DimensionKind::Linear;
        }
        return true;
    }

    [[nodiscard]] geo::Dimension next(const model::Document& document, const geo::Vec2& point) const {
        auto d = *previous_;
        d.text.clear();
        d.textShift.reset();
        if (baseline_) {
            const auto outward = previous_->lineEnds()[0] - previous_->first;
            const auto side = geo::Vec2::fromPolar(1.0, d.rotation).perpCcw();
            const double sign = outward.dot(side) >= 0.0 ? 1.0 : -1.0;
            d.linePoint += side * (sign * baselineStep(d));
        } else {
            d.first = previous_->second;
        }
        d.second = point;
        if (const double factor = model::viewFactorOf(document, d, document.currentSpace()); !geo::isClose(factor, 1.0)) {
            d.viewFactor = factor;
        }
        return d;
    }

    bool baseline_;
    std::optional<geo::Dimension> previous_;
};

} // namespace

geo::Angle directionOf(const model::Ucs& ucs, bool vertical) {
    return (ucs.angle + geo::Angle::fromDegrees(vertical ? 90.0 : 0.0)).normalizedTwoPi();
}

geo::Angle directionTowards(const model::Ucs& ucs, const geo::Vec2& first, const geo::Vec2& second, const geo::Vec2& at) {
    const auto a = ucs.fromWorld(first);
    const auto b = ucs.fromWorld(second);
    const auto cursor = ucs.fromWorld(at);
    const auto outside = [](double v, double p, double q) {
        return std::max({std::min(p, q) - v, v - std::max(p, q), 0.0});
    };
    const double sideways = outside(cursor.x, a.x, b.x);
    const double upwards = outside(cursor.y, a.y, b.y);
    bool vertical = sideways > upwards;
    if (geo::isZero(sideways) && geo::isZero(upwards)) {
        vertical = std::abs(b.y - a.y) > std::abs(b.x - a.x);
    }
    return directionOf(ucs, vertical);
}

geo::Dimension measured(const model::Document& document, geo::Dimension d) {
    d.style = document.currentDimensionStyle();
    d.level = document.ucs().angle;
    d.annotation = model::newAnnotation(document, d.style.annotative);
    d.viewFactor = model::viewFactorOf(document, d, document.currentSpace());
    return d;
}

double baselineStep(const geo::Dimension& d) {
    // Never so close that the text would touch the next line.
    return std::max(d.style.baselineSpacing, d.style.textHeight + 2.0 * d.style.textGap) * d.style.shownScale(d.annotation);
}

Measurable measurableAt(const model::EntityGeometry& geometry, const geo::Vec2& point) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return *line;
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return *circle;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return *arc;
    }
    Measurable best;
    if (std::holds_alternative<geo::Polyline>(geometry) || std::holds_alternative<geo::Region>(geometry)
        || std::holds_alternative<model::Multiline>(geometry)) {
        double nearest = 0.0;
        for (const auto& piece : model::explodeGeometry(geometry)) {
            const double distance = std::visit([&](const auto& g) { return g.distanceToPoint(point); }, piece);
            if (std::holds_alternative<std::monostate>(best) || distance < nearest) {
                nearest = distance;
                best = measurableAt(piece, point);
            }
        }
    }
    return best;
}

std::unique_ptr<Tool> makeDimensionTool(ToolKind kind) {
    if (kind == ToolKind::DimBaseline || kind == ToolKind::DimContinue) {
        return std::make_unique<DimensionChainTool>(kind == ToolKind::DimBaseline);
    }
    return std::make_unique<DimensionTool>(kind);
}

} // namespace microcad::tools::detail
