// REVCLOUD: a revision cloud round a rectangle, a polygon or an object.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/RevisionCloud.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;

geo::Polyline outlineThrough(const std::vector<geo::Vec2>& points) {
    geo::Polyline out;
    out.closed = points.size() > 2;
    for (const auto& point : points) {
        out.vertices.emplace_back(point);
    }
    return out;
}

class RevisionCloudTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::RevisionCloud; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return asked_ == Asked::Points && !(shape_ == Shape::Freehand && !points_.empty());
    }
    [[nodiscard]] bool wantsText() const noexcept override { return asked_ == Asked::Layer; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }
    [[nodiscard]] bool followsCursor() const noexcept override {
        return asked_ == Asked::Points && shape_ == Shape::Freehand && !points_.empty();
    }

    void start(ToolHost& host) override {
        const auto& settings = host.settings();
        arcLength_ = settings.cloudArcLength;
        inward_ = settings.cloudInward;
        pen_ = settings.cloudPen;
        shape_ = settings.cloudFreehand ? Shape::Freehand : settings.cloudPolygon ? Shape::Polygon : Shape::Rectangle;
        ask(host);
    }

    /// Every small move of the hand is a point.
    void onMove(const geo::Vec2& point) override {
        if (points_.back().distanceTo(point) > pickReach()) {
            points_.push_back(point);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (asked_) {
            case Asked::Object: replaceObject(host, point); return;
            case Asked::Cloud: pickCloud(host, point); return;
            case Asked::Side: changeCloud(host, point); return;
            case Asked::Layer: return;
            case Asked::Length:
            case Asked::Style: asked_ = Asked::Points; break;
            case Asked::NewPart:
            case Asked::Points: break;
        }
        if (const auto last = lastPoint(); last && geo::areClose(*last, point)) {
            return;
        }
        if (asked_ == Asked::NewPart || shape_ == Shape::Polygon || points_.empty()) {
            points_.push_back(point);
            ask(host);
        } else if (shape_ == Shape::Freehand) {
            onMove(point);
            add(host, outlineThrough(points_));
        } else {
            add(host, host.document().ucs().rectangle(points_.front(), point));
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (value < 0.0) {
            return false;
        }
        if (asked_ == Asked::Length) {
            arcLength_ = host.settings().cloudArcLength = value;
            asked_ = Asked::Points;
            ask(host);
            return true;
        }
        const auto last = lastPoint();
        const bool draws = asked_ == Asked::NewPart || (asked_ == Asked::Points && shape_ == Shape::Polygon);
        if (!draws || !last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_ == Asked::Style) {
            if (keyword != "N" && keyword != "C") {
                return false;
            }
            pen_ = host.settings().cloudPen = keyword == "C";
            asked_ = Asked::Points;
            ask(host);
            return true;
        }
        if (keyword == "U" && !points_.empty() && (asked_ == Asked::NewPart || shape_ == Shape::Polygon)) {
            points_.pop_back();
            ask(host);
            return true;
        }
        if (asked_ != Asked::Points && asked_ != Asked::Object) {
            return false;
        }
        if (keyword == "S") {
            inward_ = host.settings().cloudInward = !inward_;
            ask(host);
            return true;
        }
        if (keyword == "A") {
            asked_ = Asked::Length;
            ask(host);
            return true;
        }
        if (!points_.empty()) {
            return false;
        }
        if (keyword == "R" || keyword == "P" || keyword == "F") {
            shape_ = keyword == "R" ? Shape::Rectangle : keyword == "P" ? Shape::Polygon : Shape::Freehand;
            host.settings().cloudPolygon = shape_ == Shape::Polygon;
            host.settings().cloudFreehand = shape_ == Shape::Freehand;
            asked_ = Asked::Points;
        } else if (keyword == "O") {
            asked_ = Asked::Object;
        } else if (keyword == "T") {
            asked_ = Asked::Style;
        } else if (keyword == "M") {
            asked_ = Asked::Cloud;
        } else if (keyword == "L") {
            asked_ = Asked::Layer;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    /// The name of a layer; "." is the current one.
    void onText(ToolHost& host, std::string_view line) override {
        typed_.clear();
        const std::string name{line};
        if (name == ".") {
            host.settings().cloudLayer.clear();
        } else if (!name.empty()) {
            if (host.document().findLayerByName(name) == nullptr) {
                host.prompt(msg("REVCLOUD There is no layer \"{}\". Type the name of a layer:", name));
                return;
            }
            host.settings().cloudLayer = name;
        }
        asked_ = Asked::Points;
        ask(host);
    }

    /// Enter keeps what was offered, or ends the outline.
    void finish(ToolHost& host) override {
        if (asked_ == Asked::Layer) {
            onText(host, std::string{typed_});
        } else if (asked_ == Asked::NewPart && points_.size() >= 2) {
            asked_ = Asked::Side;
            ask(host);
        } else if (asked_ == Asked::Length || asked_ == Asked::Style) {
            asked_ = Asked::Points;
            ask(host);
        } else if (asked_ == Asked::Points && shape_ == Shape::Polygon && points_.size() >= 3) {
            add(host, outlineThrough(points_));
        } else if (asked_ == Asked::Points && shape_ == Shape::Freehand && points_.size() >= 2) {
            auto outline = outlineThrough(points_);
            outline.closed = false;
            add(host, outline);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] bool treatsPairAsRelative() const noexcept override {
        return asked_ == Asked::Points && shape_ == Shape::Rectangle && !points_.empty();
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return asked_ == Asked::NewPart || shape_ == Shape::Polygon ? lastPoint() : std::nullopt;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (asked_ == Asked::Side) {
            const auto parts = partsOf(document);
            const auto* cloud = document.findEntity(cloud_);
            if (parts && cloud != nullptr) {
                out.leaving = PreviewLeaving{cloud_, {joined(kept(*parts, target))}};
            }
            return out;
        }
        if (points_.empty()) {
            return out;
        }
        geo::Polyline outline;
        if (asked_ == Asked::NewPart || shape_ != Shape::Rectangle) {
            auto points = points_;
            if (!geo::areClose(points.back(), target)) {
                points.push_back(target);
            }
            outline = outlineThrough(points);
            outline.closed = outline.closed && asked_ != Asked::NewPart && shape_ == Shape::Polygon;
        } else {
            outline = document.ucs().rectangle(points_.front(), target);
        }
        auto cloud = cloudAlong(outline, inward_);
        if (!cloud.vertices.empty()) {
            out.shapes.push_back(PreviewShape{std::move(cloud), PreviewStyle::Rubber});
            if (shape_ != Shape::Freehand) {
                out.shapes.push_back(PreviewShape{std::move(outline), PreviewStyle::Guide});
            }
        }
        return out;
    }

private:
    enum class Shape { Rectangle, Polygon, Freehand };
    enum class Asked {
        Points, Object, Length, Style, Layer,
        Cloud,   ///< to change
        NewPart, ///< of its outline
        Side     ///< that goes away
    };

    [[nodiscard]] geo::Polyline cloudAlong(const geo::Polyline& outline, bool inward) const {
        auto cloud = geo::makeRevisionCloud(outline, arcLength_, inward);
        if (pen_) {
            for (std::size_t i = 0; i < cloud.segmentCount(); ++i) {
                const auto& next = cloud.vertices[(i + 1) % cloud.vertices.size()];
                cloud.vertices[i].endWidth = 0.1 * cloud.vertices[i].position.distanceTo(next.position);
            }
        }
        return cloud;
    }

    void add(ToolHost& host, const geo::Polyline& outline) {
        auto cloud = cloudAlong(outline, inward_);
        if (!cloud.vertices.empty()) {
            const auto* layer = host.settings().cloudLayer.empty() ? nullptr : host.document().findLayerByName(host.settings().cloudLayer);
            AddEntitiesCommand::NewEntitySpec spec{std::move(cloud)};
            if (layer != nullptr) {
                spec.layerId = layer->id;
            }
            host.execute(std::make_unique<AddEntitiesCommand>(std::vector{std::move(spec)}, "REVCLOUD"));
        }
        done(host);
    }

    void done(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }

    /// The new shape takes the place of the object, on its layer.
    void replace(ToolHost& host, const model::Entity& entity, geo::Polyline shape) {
        std::vector specs{AddEntitiesCommand::NewEntitySpec::like(entity, std::move(shape))};
        specs.front().keeps = entity.id;
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::vector{entity.id}, std::move(specs), "REVCLOUD"));
        done(host);
    }

    void replaceObject(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto outline = entity != nullptr ? model::boundaryCurve(entity->geometry) : std::nullopt;
        auto cloud = outline ? cloudAlong(*outline, inward_) : geo::Polyline{};
        if (cloud.vertices.empty()) {
            host.prompt("REVCLOUD Select a line, polyline, arc, circle, ellipse or spline:");
            return;
        }
        replace(host, *entity, std::move(cloud));
    }

    void pickCloud(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto* line = entity != nullptr ? std::get_if<geo::Polyline>(&entity->geometry) : nullptr;
        if (line != nullptr && line->closed) {
            cloud_ = *id;
            asked_ = Asked::NewPart;
        }
        ask(host);
    }

    /// The new part and the two old ones, all from its first point to its last.
    struct Parts {
        std::vector<geo::Vec2> line;
        std::array<geo::Polyline, 2> old;
    };

    [[nodiscard]] std::optional<Parts> partsOf(const model::Document& document) const {
        const auto* entity = document.findEntity(cloud_);
        if (entity == nullptr || points_.size() < 2) {
            return std::nullopt;
        }
        const auto from = model::nearestOn(entity->geometry, points_.front());
        const auto to = model::nearestOn(entity->geometry, points_.back());
        if (!from || !to || geo::areClose(from->point, to->point)) {
            return std::nullopt;
        }
        Parts out{points_, {}};
        out.line.front() = from->point;
        out.line.back() = to->point;
        const auto one = model::breakGeometry(entity->geometry, from->point, to->point);
        const auto other = model::breakGeometry(entity->geometry, to->point, from->point);
        for (std::size_t i = 0; i < 2; ++i) {
            const auto& pieces = i == 0 ? one : other;
            const auto* line = pieces && pieces->size() == 1 ? std::get_if<geo::Polyline>(&pieces->front()) : nullptr;
            if (line == nullptr) {
                return std::nullopt;
            }
            out.old[i] = *line;
        }
        return out;
    }

    struct Kept {
        std::vector<geo::Vec2> line;
        geo::Polyline old;
    };

    [[nodiscard]] static Kept kept(const Parts& parts, const geo::Vec2& leaving) {
        const bool firstLeaves = parts.old[0].distanceToPoint(leaving) < parts.old[1].distanceToPoint(leaving);
        return {parts.line, parts.old[firstLeaves ? 1 : 0]};
    }

    [[nodiscard]] geo::Polyline joined(Kept kept) const {
        if (geo::areClose(kept.old.vertices.front().position, kept.line.front())) {
            std::ranges::reverse(kept.line); // it goes on from the end of the old part
        }
        geo::Polyline outline;
        for (const auto& point : kept.line) {
            outline.vertices.emplace_back(point);
        }
        double area = 0.0;
        const auto walk = [&](const std::vector<geo::PolylineVertex>& vertices) {
            for (std::size_t i = 0; i + 1 < vertices.size(); ++i) {
                area += vertices[i].position.cross(vertices[i + 1].position);
            }
        };
        walk(outline.vertices);
        walk(kept.old.vertices);
        // Arcs along an open line bulge to its right: outwards when it runs counterclockwise.
        auto out = cloudAlong(outline, inward_ != (area < 0.0));
        if (out.vertices.empty()) {
            return kept.old;
        }
        out.vertices.pop_back();
        out.vertices.insert(out.vertices.end(), kept.old.vertices.begin(), kept.old.vertices.end() - 1);
        out.closed = true;
        return out;
    }

    void changeCloud(ToolHost& host, const geo::Vec2& point) {
        const auto parts = partsOf(host.document());
        const auto* entity = host.document().findEntity(cloud_);
        if (!parts || entity == nullptr) {
            host.prompt("REVCLOUD The new part must begin and end in two places of the cloud.");
            points_.clear();
            asked_ = Asked::NewPart;
            ask(host);
            return;
        }
        replace(host, *entity, joined(kept(*parts, point)));
    }

    [[nodiscard]] Message lengthName(const ToolHost& host) const {
        return arcLength_ > geo::kDefaultEps ? Message::verbatim(shownLength(host.document(), arcLength_)) : Message{"auto"};
    }

    void ask(ToolHost& host) const {
        const char* common = "Arc length (A)/Side of arcs (S)";
        const char* more = "Style (T)/Modify (M)/Layer (L)";
        const auto say = [&](const Message& question) {
            host.prompt(msg("REVCLOUD (arc = {}{}) {}", lengthName(host), inward_ ? ", inward" : "", question));
        };
        switch (asked_) {
            case Asked::Length:
                host.prompt(msg("REVCLOUD Enter the arc length (0 = fit to the size) <{}>:", lengthName(host)));
                return;
            case Asked::Style:
                host.prompt(msg("REVCLOUD Style of the arcs [Normal (N)/Calligraphy (C)] <{}>:", pen_ ? "Calligraphy" : "Normal"));
                return;
            case Asked::Layer:
                host.prompt(msg(
                    "REVCLOUD Type the name of the layer for clouds, \".\" = the current one <{}>:",
                    Message::verbatim(host.settings().cloudLayer.empty() ? "." : host.settings().cloudLayer)
                ));
                return;
            case Asked::Cloud: host.prompt("REVCLOUD Select a cloud or a closed polyline to change:"); return;
            case Asked::NewPart:
                host.prompt(
                    points_.empty() ? "REVCLOUD Specify where the new part begins on the cloud:"
                                    : "REVCLOUD Specify the next point of the new part, the last one on the cloud, or [Undo (U)] [Enter = done]:"
                );
                return;
            case Asked::Side: host.prompt("REVCLOUD Click the old part to remove:"); return;
            case Asked::Object:
                say(msg("Select an object or [Rectangular (R)/Polygonal (P)/Freehand (F)/{}/{}]:", common, more));
                return;
            case Asked::Points: break;
        }
        if (points_.empty()) {
            say(msg(
                "{} or [Object (O)/{}{}{}{}/{}]:", shape_ == Shape::Rectangle ? "Specify the first corner" : "Specify the first point",
                shape_ == Shape::Rectangle ? "" : "Rectangular (R)/", shape_ == Shape::Polygon ? "" : "Polygonal (P)/",
                shape_ == Shape::Freehand ? "" : "Freehand (F)/", common, more
            ));
        } else if (shape_ == Shape::Polygon) {
            say(msg("Specify the next point or [Undo (U)/{}] [Enter = close]:", common));
        } else if (shape_ == Shape::Freehand) {
            say("Move the cursor along the cloud. A click closes it [Enter = leave it open]:");
        } else {
            say("Specify the other corner or type [width,height]:");
        }
    }

    double arcLength_{0.0};
    bool inward_{false};
    bool pen_{false};
    Shape shape_{Shape::Rectangle};
    Asked asked_{Asked::Points};
    std::string typed_;
    model::EntityId cloud_{};
};

} // namespace

std::unique_ptr<Tool> makeRevisionCloudTool() {
    return std::make_unique<RevisionCloudTool>();
}

} // namespace pongocad::tools::detail
