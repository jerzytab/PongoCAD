// QDIM: a chain of dimensions through the points of all selected objects.

#include "BuiltinTools.hpp"
#include "DimensionPlacing.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// Ends, vertices and centres.
std::vector<geo::Vec2> stationsOf(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return {line->start, line->end};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return {arc->startPoint(), arc->endPoint()};
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return {circle->center};
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return {ellipse->center};
    }
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        return {point->position};
    }
    if (const auto* insert = std::get_if<model::Insert>(&geometry)) {
        return {insert->position};
    }
    std::vector<geo::Vec2> out;
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        std::ranges::transform(polyline->vertices, std::back_inserter(out), &geo::PolylineVertex::position);
    }
    return out;
}

class QuickDimensionTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::QuickDimension; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        baseline_ = host.settings().quickBaseline;
        for (const auto id : host.selection()) {
            if (const auto* entity = host.document().findEntity(id)) {
                std::ranges::copy(stationsOf(entity->geometry), std::back_inserter(points_));
            }
        }
        if (points_.size() < 2) {
            host.prompt("QDIM The selected objects have too few points to dimension.");
            markFinished();
            return;
        }
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword != (baseline_ ? "C" : "B")) {
            return false;
        }
        baseline_ = !baseline_;
        host.settings().quickBaseline = baseline_;
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        auto made = chainAt(host.document(), point);
        if (made.empty()) {
            host.prompt("QDIM There is nothing to measure in that direction. Specify another place:");
            return;
        }
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs;
        for (auto& d : made) {
            specs.push_back({.geometry = std::move(d)});
        }
        host.execute(std::make_unique<core::commands::AddEntitiesCommand>(std::move(specs), "QDIM"));
        host.clearSelection();
        Tool::finish(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        for (auto& d : chainAt(document, target)) {
            out.shapes.push_back({std::move(d), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    void ask(ToolHost& host) const {
        host.prompt(
            baseline_ ? "QDIM Specify the dimension line location or [Continuous (C)]:"
                      : "QDIM Specify the dimension line location or [Baseline (B)]:"
        );
    }

    [[nodiscard]] geo::Angle directionAt(const model::Ucs& ucs, const geo::Vec2& at) const {
        geo::BoundingBox box;
        for (const auto& point : points_) {
            box.expandToInclude(ucs.fromWorld(point));
        }
        return directionTowards(ucs, ucs.toWorld(box.min), ucs.toWorld(box.max), at);
    }

    /// One point for each place along the line, the one nearest to it.
    [[nodiscard]] std::vector<geo::Vec2> stationsAlong(const geo::Vec2& along, const geo::Vec2& at) const {
        const auto distance = [&](const geo::Vec2& p) { return std::abs((p - at).dot(along.perpCcw())); };
        auto sorted = points_;
        std::ranges::sort(sorted, {}, [&](const geo::Vec2& p) { return p.dot(along); });
        std::vector<geo::Vec2> out;
        for (const auto& point : sorted) {
            if (out.empty() || !geo::isClose(point.dot(along), out.back().dot(along), 1e-6)) {
                out.push_back(point);
            } else if (distance(point) < distance(out.back())) {
                out.back() = point;
            }
        }
        return out;
    }

    [[nodiscard]] std::vector<geo::Dimension> chainAt(const model::Document& document, const geo::Vec2& at) const {
        std::vector<geo::Dimension> out;
        if (points_.empty()) {
            return out;
        }
        const auto rotation = directionAt(document.ucs(), at);
        const auto along = geo::Vec2::fromPolar(1.0, rotation);
        const auto stations = stationsAlong(along, at);
        for (std::size_t i = 1; i < stations.size(); ++i) {
            geo::Dimension d;
            d.kind = geo::DimensionKind::Linear;
            d.rotation = rotation;
            d.first = baseline_ ? stations.front() : stations[i - 1];
            d.second = stations[i];
            d.linePoint = at;
            d = measured(document, std::move(d));
            if (baseline_) {
                const double sign = (at - d.first).dot(along.perpCcw()) >= 0.0 ? 1.0 : -1.0;
                d.linePoint += along.perpCcw() * (sign * baselineStep(d) * static_cast<double>(i - 1));
            }
            out.push_back(std::move(d));
        }
        return out;
    }

    std::vector<geo::Vec2> points_;
    bool baseline_{false};
};

} // namespace

std::unique_ptr<Tool> makeQuickDimensionTool() {
    return std::make_unique<QuickDimensionTool>();
}

} // namespace pongocad::tools::detail
