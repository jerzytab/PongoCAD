// DIMCENTER: a cross at the centre of a circle or an arc, and axes that reach
// just past it. They follow it when it changes.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Links.hpp>
#include <microcad/core/model/Ucs.hpp>

#include <algorithm>
#include <memory>
#include <cmath>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

using Specs = std::vector<core::commands::AddEntitiesCommand::NewEntitySpec>;

class CenterMarkTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::CenterMark; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto picked = entity != nullptr ? measurableAt(entity->geometry, point) : Measurable{};
        if (const auto* circle = std::get_if<geo::Circle>(&picked)) {
            mark(host, *id, circle->center, circle->radius);
        } else if (const auto* arc = std::get_if<geo::Arc>(&picked)) {
            mark(host, *id, arc->center, arc->radius);
        }
        ask(host);
    }

private:
    static void ask(ToolHost& host) { host.prompt("DIMCENTER Select a circle or an arc [Enter = done]:"); }

    static void mark(ToolHost& host, model::EntityId id, const geo::Vec2& center, double radius) {
        const auto& document = host.document();
        const auto& style = document.currentDimensionStyle();
        const double size = std::min(style.arrowSize * style.shownScale(model::newAnnotation(document, style.annotative)), 0.5 * radius);
        if (size <= geo::kDefaultEps) {
            return;
        }
        // A round part of a polyline or a block has nothing to hold on to.
        const auto& picked = document.findEntity(id)->geometry;
        const bool follows = std::holds_alternative<geo::Circle>(picked) || std::holds_alternative<geo::Arc>(picked);
        Specs specs;
        const auto add = [&](double from, double to, const geo::Vec2& way) {
            auto& spec = specs.emplace_back();
            spec.geometry = geo::LineSegment{center + way * from, center + way * to};
            if (follows) {
                model::Links links;
                links.centred = model::Centred{id, radius, std::abs(from), std::abs(to)};
                spec.links = std::make_shared<const model::Links>(std::move(links));
            }
        };
        const auto x = geo::Vec2::fromPolar(1.0, document.ucs().angle);
        for (const auto& way : {x, x.perpCcw()}) {
            add(-size, size, way);
            for (const double side : {-1.0, 1.0}) {
                add(side * 1.5 * size, side * (radius + size), way);
            }
        }
        host.execute(std::make_unique<core::commands::AddEntitiesCommand>(std::move(specs), "DIMCENTER"));
    }
};

} // namespace

std::unique_ptr<Tool> makeCenterMarkTool() {
    return std::make_unique<CenterMarkTool>();
}

} // namespace microcad::tools::detail
