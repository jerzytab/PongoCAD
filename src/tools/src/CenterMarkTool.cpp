// DIMCENTER: a cross at the centre of a circle or an arc, and axes that reach
// just past it.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Ucs.hpp>

#include <algorithm>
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
            mark(host, circle->center, circle->radius);
        } else if (const auto* arc = std::get_if<geo::Arc>(&picked)) {
            mark(host, arc->center, arc->radius);
        }
        ask(host);
    }

private:
    static void ask(ToolHost& host) { host.prompt("DIMCENTER Select a circle or an arc [Enter = done]:"); }

    static void mark(ToolHost& host, const geo::Vec2& center, double radius) {
        const auto& document = host.document();
        const auto& style = document.currentDimensionStyle();
        const double size = std::min(style.arrowSize * style.shownScale(model::newAnnotation(document, style.annotative)), 0.5 * radius);
        if (size <= geo::kDefaultEps) {
            return;
        }
        Specs specs;
        const auto x = geo::Vec2::fromPolar(1.0, document.ucs().angle);
        for (const auto& way : {x, x.perpCcw()}) {
            specs.push_back({.geometry = geo::LineSegment{center - way * size, center + way * size}});
            for (const double side : {-1.0, 1.0}) {
                specs.push_back({.geometry = geo::LineSegment{center + way * (side * 1.5 * size), center + way * (side * (radius + size))}});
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
