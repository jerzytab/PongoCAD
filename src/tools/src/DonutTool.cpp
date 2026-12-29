// DONUT: rings and discs, as closed polylines with a width.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <optional>
#include <utility>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class DonutTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Donut; }

    void start(ToolHost& host) override {
        inside_ = host.settings().donutInside;
        outside_ = host.settings().donutOutside;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (step_ == Step::Center) {
            host.execute(std::make_unique<core::commands::AddEntityCommand>(ringAt(point), "DONUT"));
            ask(host);
        } else if (!from_) { // a diameter may be shown by two points
            from_ = point;
            host.prompt("DONUT Specify the second point:");
        } else {
            take(host, from_->distanceTo(point));
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        return step_ != Step::Center && take(host, value);
    }

    /// Enter keeps the diameter asked for.
    void finish(ToolHost& host) override {
        if (step_ == Step::Center) {
            Tool::finish(host);
        } else {
            take(host, step_ == Step::Inside ? inside_ : outside_);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return from_; }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (step_ == Step::Center) {
            out.shapes.push_back({ringAt(target), PreviewStyle::Rubber});
        } else if (from_) {
            out.shapes.push_back({geo::LineSegment{*from_, target}, PreviewStyle::Guide});
        }
        return out;
    }

private:
    enum class Step { Inside, Outside, Center };

    bool take(ToolHost& host, double diameter) {
        const bool fits = step_ == Step::Inside ? diameter >= 0.0 : diameter > geo::kDefaultEps;
        if (!fits) {
            return false;
        }
        from_.reset();
        if (step_ == Step::Inside) {
            inside_ = diameter;
            step_ = Step::Outside;
        } else if (geo::isClose(diameter, inside_)) {
            host.prompt("DONUT The diameters have to differ. Specify the outside diameter:");
            return true;
        } else {
            outside_ = diameter;
            if (inside_ > outside_) {
                std::swap(inside_, outside_);
            }
            host.settings().donutInside = inside_;
            host.settings().donutOutside = outside_;
            step_ = Step::Center;
        }
        ask(host);
        return true;
    }

    void ask(ToolHost& host) const {
        const auto length = [&](double value) { return Message::verbatim(shownLength(host.document(), value)); };
        switch (step_) {
            case Step::Inside:
                host.prompt(msg("DONUT Specify the inside diameter (0 = a full disc) <{}>:", length(inside_)));
                break;
            case Step::Outside: host.prompt(msg("DONUT Specify the outside diameter <{}>:", length(outside_))); break;
            case Step::Center: host.prompt("DONUT Specify the center [Enter = done]:"); break;
        }
    }

    [[nodiscard]] geo::Polyline ringAt(const geo::Vec2& center) const {
        const double radius = (inside_ + outside_) / 4.0; // of the middle line
        const double width = (outside_ - inside_) / 2.0;
        constexpr double kHalfCircle = 1.0;
        geo::Polyline out;
        out.closed = true;
        out.vertices = {
            {center - geo::Vec2{radius, 0.0}, kHalfCircle, width, width}, {center + geo::Vec2{radius, 0.0}, kHalfCircle, width, width}
        };
        return out;
    }

    Step step_{Step::Inside};
    double inside_{0.0};
    double outside_{0.0};
    std::optional<geo::Vec2> from_;
};

} // namespace

std::unique_ptr<Tool> makeDonutTool() {
    return std::make_unique<DonutTool>();
}

} // namespace pongocad::tools::detail
