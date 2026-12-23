// ODLEG, POLE, ZMIERZPROMIEŃ, ZMIERZKĄT, ID and LISTA: they tell about the
// drawing and change nothing in it.

#include "BuiltinTools.hpp"

#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>
#include <microcad/core/model/Measure.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

std::string direction(const model::Document& document, const geo::Vec2& from, const geo::Vec2& to) {
    return model::formatDirection(document.units(), (to - from).angle().radians());
}

/// ODLEG: between two points, or along many.
class DistanceTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Distance; }

    void start(ToolHost& host) override { host.prompt("DIST Specify the first point:"); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        points_.push_back(point);
        if (points_.size() == 1) {
            host.prompt("DIST Specify the second point or [Multiple points (M)]:");
            return;
        }
        if (many_) {
            askNext(host);
            return;
        }
        const auto& document = host.document();
        const auto delta = point - points_.front();
        host.prompt(msg(
            "Distance = {}, angle = {}, delta X = {}, delta Y = {}", shownLength(document, delta.length()),
            direction(document, points_.front(), point), shownLength(document, delta.x), shownLength(document, delta.y)
        ));
        markFinished();
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (!many_ && points_.size() == 1 && (keyword == "W" || keyword == "WIELE")) {
            many_ = true;
            askNext(host);
        } else if (many_ && points_.size() > 1 && (keyword == "C" || keyword == "COFAJ")) {
            points_.pop_back();
            askNext(host);
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (many_ && points_.size() > 1) {
            host.prompt(msg("Distance = {}", shownLength(host.document(), total())));
        }
        Tool::finish(host);
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        for (std::size_t i = 1; i < points_.size(); ++i) {
            out.shapes.push_back({geo::LineSegment{points_[i - 1], points_[i]}, PreviewStyle::Rubber});
        }
        const auto& last = points_.back();
        out.shapes.push_back({geo::LineSegment{last, target}, PreviewStyle::Rubber});
        const double length = last.distanceTo(target);
        out.labels.push_back({geo::midpoint(last, target), 10.0, -24.0, shownLength(document, length), true, PreviewField::Length});
        out.labels.push_back({target, 18.0, -24.0, direction(document, last, target), false, PreviewField::Angle});
        out.fieldBase = last;
        if (many_) {
            out.labels.push_back({target, 18.0, 4.0, msg("Total: {}", shownLength(document, total() + length)).shown(), false});
        }
        return out;
    }

private:
    [[nodiscard]] double total() const {
        double sum = 0.0;
        for (std::size_t i = 1; i < points_.size(); ++i) {
            sum += points_[i - 1].distanceTo(points_[i]);
        }
        return sum;
    }

    void askNext(ToolHost& host) const {
        host.prompt(msg(
            "DIST Total = {}. Specify the next point or [Undo (U), Enter = done]:", shownLength(host.document(), total())
        ));
    }

    bool many_{false};
};

/// POLE: of an area given by its corners, by an object or by a point in it;
/// several can be added up and taken away.
class AreaTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Area; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return by_ == By::Corners; }

    void start(ToolHost& host) override { ask(host); }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto is = [&](std::string_view shortForm, std::string_view longForm) {
            return keyword == shortForm || keyword == longForm;
        };
        if (is("C", "COFAJ") && !points_.empty()) {
            points_.pop_back();
        } else if (!points_.empty()) {
            return false;
        } else if (is("N", "NAROŻNIKI")) {
            by_ = By::Corners;
        } else if (is("O", "OBIEKT")) {
            by_ = By::Object;
        } else if (is("W", "WNĘTRZE")) {
            by_ = By::Inside;
        } else if (is("D", "DODAJ")) {
            sign_ = 1.0;
        } else if (is("OD", "ODEJMIJ")) {
            sign_ = -1.0;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (by_ == By::Corners) {
            points_.push_back(point);
        } else if (by_ == By::Object) {
            const auto id = host.pickEntity(point);
            if (!id) {
                host.prompt("AREA No object was selected.");
            } else if (const auto found = model::measureArea(host.document().findEntity(*id)->geometry)) {
                take(host, *found);
            } else {
                host.prompt("AREA The selected object has no area.");
            }
        } else {
            model::HatchBoundary boundary{host.document(), model::CurveDetail::Fine, false};
            if (const auto loops = boundary.around(point)) {
                const geo::Region region{*loops};
                take(host, {region.area(), region.perimeter()});
            } else {
                host.prompt("AREA No closed area was found around this point.");
            }
        }
        if (!isFinished()) {
            ask(host);
        }
    }

    void finish(ToolHost& host) override {
        if (points_.empty()) {
            Tool::finish(host);
            return;
        }
        if (points_.size() < 3) {
            host.prompt("AREA At least three points are needed.");
        } else {
            const auto outline = outlineWith({});
            points_.clear();
            take(host, {std::abs(geo::signedArea(outline)), geo::lengthOf(outline)});
        }
        if (!isFinished()) {
            ask(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        auto outline = outlineWith(target);
        if (points_.size() > 1) {
            const auto area = model::formatArea(document.units(), std::abs(geo::signedArea(outline)));
            out.labels.push_back({target, 18.0, -24.0, msg("Area = {}", area).shown(), true});
        }
        out.shapes.push_back({std::move(outline), PreviewStyle::Rubber});
        return out;
    }

private:
    enum class By { Corners, Object, Inside };

    [[nodiscard]] geo::Polyline outlineWith(const std::optional<geo::Vec2>& next) const {
        geo::Polyline outline;
        outline.closed = true;
        outline.vertices.assign(points_.begin(), points_.end());
        if (next) {
            outline.vertices.emplace_back(*next);
        }
        return outline;
    }

    void take(ToolHost& host, const model::AreaMeasure& found) {
        const auto& document = host.document();
        const auto shown = [&](double area) { return model::formatArea(document.units(), area); };
        host.prompt(msg(
            "Area = {}, {} = {}", shown(found.area), found.closed ? "perimeter" : "length", shownLength(document, found.length)
        ));
        if (sign_ == 0.0) {
            markFinished();
            return;
        }
        total_ += sign_ * found.area;
        host.prompt(msg("Total area = {}", shown(total_)));
    }

    void ask(ToolHost& host) const {
        const char* mode = sign_ > 0.0 ? "(adding) " : sign_ < 0.0 ? "(subtracting) " : "";
        const auto say = [&](const Message& question) { host.prompt(msg("AREA {}{}", mode, question)); };
        if (!points_.empty()) {
            say("Specify the next corner point or [Undo (U), Enter = done]:");
            return;
        }
        const char* sums = sign_ > 0.0   ? "Subtract (S), Enter = done"
                           : sign_ < 0.0 ? "Add (A), Enter = done"
                                         : "Add (A)/Subtract (S)";
        switch (by_) {
            case By::Corners: say(msg("Specify the first corner point or [Object (O)/Internal point (I)/{}]:", sums)); break;
            case By::Object: say(msg("Select an object or [Corners (C)/Internal point (I)/{}]:", sums)); break;
            case By::Inside: say(msg("Pick a point inside the area or [Corners (C)/Object (O)/{}]:", sums)); break;
        }
    }

    By by_{By::Corners};
    double sign_{0.0}; ///< 0: one area; 1 adds the next ones, -1 takes them away
    double total_{0.0};
};

/// ZMIERZPROMIEŃ
class RadiusTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MeasureRadius; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override { host.prompt("MEASURERADIUS Select a circle or an arc:"); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto id = host.pickEntity(point);
        const auto found = id ? measurableAt(host.document().findEntity(*id)->geometry, point) : Measurable{};
        const auto* circle = std::get_if<geo::Circle>(&found);
        const auto* arc = std::get_if<geo::Arc>(&found);
        if (circle == nullptr && arc == nullptr) {
            host.prompt("MEASURERADIUS This is not a circle or an arc. Select a circle or an arc:");
            return;
        }
        const auto& document = host.document();
        const double radius = circle != nullptr ? circle->radius : arc->radius;
        host.prompt(msg(
            "Radius = {}, diameter = {}, {} = {}", shownLength(document, radius), shownLength(document, 2.0 * radius),
            circle != nullptr ? "perimeter" : "arc length",
            shownLength(document, circle != nullptr ? circle->circumference() : arc->length())
        ));
        markFinished();
    }
};

/// ZMIERZKĄT: of an arc, between two lines, or at a vertex.
class AngleTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MeasureAngle; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ != Stage::Object && stage_ != Stage::OtherLine;
    }

    void start(ToolHost& host) override { ask(host, Stage::Object); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (acquiresPoints()) {
            points_.push_back(point);
            if (points_.size() < 3) {
                ask(host, points_.size() == 1 ? Stage::FirstEnd : Stage::SecondEnd);
            } else if (geo::areClose(points_[0], points_[1]) || geo::areClose(points_[0], points_[2])) {
                points_.pop_back();
                host.prompt("MEASUREANGLE The point lies on the angle vertex.");
                ask(host, Stage::SecondEnd);
            } else {
                report(host, points_[1] - points_[0], points_[2] - points_[0]);
            }
            return;
        }
        const auto id = host.pickEntity(point);
        if (!id) {
            ask(host, stage_);
            return;
        }
        const auto& geometry = host.document().findEntity(*id)->geometry;
        const auto found = measurableAt(geometry, point);
        std::optional<Side> side;
        if (const auto* line = std::get_if<geo::LineSegment>(&found); line != nullptr && line->length() > 0.0) {
            side = Side{line->start, line->direction(), point};
        } else if (const auto* endless = std::get_if<geo::ConstructionLine>(&geometry)) {
            side = Side{endless->base, endless->direction, point};
        }
        if (side && stage_ == Stage::Object) {
            first_ = *side;
            ask(host, Stage::OtherLine);
        } else if (side) {
            between(host, *side);
        } else if (const auto* arc = std::get_if<geo::Arc>(&found); arc != nullptr && stage_ == Stage::Object) {
            host.prompt(msg("Angle = {}", model::formatSpan(host.document().units(), arc->sweepAngle().radians())));
            markFinished();
        } else if (const auto* circle = std::get_if<geo::Circle>(&found); circle != nullptr && stage_ == Stage::Object) {
            points_ = {circle->center, circle->closestPoint(point)};
            ask(host, Stage::SecondEnd);
        } else {
            host.prompt("MEASUREANGLE No angle can be measured on this object.");
            ask(host, stage_);
        }
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Object) {
            ask(host, Stage::Vertex);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.empty() ? std::nullopt : std::optional{points_.front()};
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        out.shapes.push_back({geo::LineSegment{points_[0], target}, PreviewStyle::Rubber});
        if (points_.size() > 1) {
            out.shapes.push_back({geo::LineSegment{points_[0], points_[1]}, PreviewStyle::Rubber});
            const double angle = angleBetween(points_[1] - points_[0], target - points_[0]);
            out.labels.push_back({target, 18.0, -24.0, model::formatSpan(document.units(), angle), true});
        }
        return out;
    }

private:
    enum class Stage { Object, OtherLine, Vertex, FirstEnd, SecondEnd };
    struct Side {
        geo::Vec2 base;
        geo::Vec2 direction;
        geo::Vec2 picked;
    };

    static double angleBetween(const geo::Vec2& a, const geo::Vec2& b) {
        return std::atan2(std::abs(a.cross(b)), a.dot(b));
    }

    /// Of the angles between two lines, the one the picked points are in.
    void between(ToolHost& host, const Side& second) {
        const double cross = first_.direction.cross(second.direction);
        if (geo::isZero(cross, 1e-12)) {
            host.prompt("The lines are parallel.");
            markFinished();
            return;
        }
        const auto corner = first_.base + first_.direction * ((second.base - first_.base).cross(second.direction) / cross);
        const auto towards = [&](const Side& side) {
            return side.direction * ((side.picked - corner).dot(side.direction) < 0.0 ? -1.0 : 1.0);
        };
        report(host, towards(first_), towards(second));
    }

    void report(ToolHost& host, const geo::Vec2& a, const geo::Vec2& b) {
        host.prompt(msg("Angle = {}", model::formatSpan(host.document().units(), angleBetween(a, b))));
        markFinished();
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Object:
                host.prompt("MEASUREANGLE Select an arc, circle or line [Enter = specify vertex]:");
                break;
            case Stage::OtherLine: host.prompt("MEASUREANGLE Select the second line:"); break;
            case Stage::Vertex: host.prompt("MEASUREANGLE Specify the angle vertex:"); break;
            case Stage::FirstEnd: host.prompt("MEASUREANGLE Specify the first endpoint of the angle:"); break;
            case Stage::SecondEnd: host.prompt("MEASUREANGLE Specify the second endpoint of the angle:"); break;
        }
    }

    Stage stage_{Stage::Object};
    Side first_{};
};

/// ID
class PointCoordinatesTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PointCoordinates; }

    void start(ToolHost& host) override { host.prompt("ID Specify a point:"); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto& document = host.document();
        host.prompt(msg("X = {}, Y = {}", shownLength(document, point.x), shownLength(document, point.y)));
        markFinished();
    }
};

/// LISTA: all that is known about the selected objects.
class ListTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::List; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        constexpr std::size_t kMost = 100;
        const auto ids = host.selection();
        std::string all;
        for (const auto id : ids.first(std::min(ids.size(), kMost))) {
            const auto text = listing(host.document(), id);
            all += (all.empty() ? "" : "\n\n") + text;
            host.prompt(Message::verbatim(text));
        }
        if (ids.size() > kMost) {
            const auto note = msg("LIST {} of {} objects shown.", kMost, ids.size());
            all += "\n\n" + note.shown();
            host.prompt(note);
        }
        host.settings().listing = std::move(all);
        markFinished();
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

private:
    static std::string listing(const model::Document& document, model::EntityId id) {
        const auto& entity = *document.findEntity(id);
        const auto sheet = describeSelection(document, std::array{id});
        std::string out = msg("{} (no. {})", Message::ofProgram(sheet.title), id.value).shown();
        const auto add = [&](const Message& label, const std::string& value) {
            out += std::format("\n    {}: {}", label.shown(), value);
        };
        const auto has = [&](std::string_view key) { return std::ranges::contains(sheet.rows, key, &PropertyRow::key); };
        for (const auto& row : sheet.rows) {
            add(Message::ofProgram(row.label), valueText(document, row));
        }
        // What the palette leaves out.
        if (const auto length = model::curveLength(entity.geometry);
            length && !has("length") && !has("arcLength") && !has("circumference")) {
            add("Length", shownLength(document, *length));
        }
        if (const auto area = model::measureArea(entity.geometry); area && !has("area")) {
            add(area->closed ? "Area" : "Area when closed", model::formatArea(document.units(), area->area));
        }
        if (const auto* line = std::get_if<geo::Polyline>(&entity.geometry)) {
            constexpr std::size_t kMostVertices = 200;
            for (std::size_t i = 0; i < std::min(line->vertices.size(), kMostVertices); ++i) {
                const auto& vertex = line->vertices[i];
                auto text = std::format("{}, {}", shownLength(document, vertex.position.x), shownLength(document, vertex.position.y));
                const auto next = line->vertices[(i + 1) % line->vertices.size()].position;
                const bool hasNext = line->closed || i + 1 < line->vertices.size();
                if (const auto arc = hasNext ? geo::bulgeToArc(vertex.position, next, vertex.bulge) : std::nullopt) {
                    text += msg(", then an arc of radius {}", shownLength(document, arc->radius)).shown();
                }
                add(msg("Point {}", i + 1), text);
            }
            if (line->vertices.size() > kMostVertices) {
                out += "\n    ...";
            }
        }
        return out;
    }
};

} // namespace

std::unique_ptr<Tool> makeInquiryTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::Distance: return std::make_unique<DistanceTool>();
        case ToolKind::Area: return std::make_unique<AreaTool>();
        case ToolKind::MeasureRadius: return std::make_unique<RadiusTool>();
        case ToolKind::MeasureAngle: return std::make_unique<AngleTool>();
        case ToolKind::PointCoordinates: return std::make_unique<PointCoordinatesTool>();
        case ToolKind::List: return std::make_unique<ListTool>();
        default: return nullptr;
    }
}

} // namespace microcad::tools::detail
