// UCS: moves the origin and turns the X axis of the coordinates of the model.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Ucs.hpp>

#include <memory>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class UcsTool final : public Tool {
public:
    explicit UcsTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ != Stage::Object; }
    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Turn ? NumberKind::Turn : NumberKind::Length;
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        if (!host.document().currentSpace().isModel()) {
            host.prompt("UCS The coordinate system can be changed only in the model.");
            markFinished();
            return;
        }
        switch (kind_) {
            case ToolKind::UcsWorld: change(host, {}); break;
            case ToolKind::UcsPrevious: goBack(host); break;
            case ToolKind::UcsObject: ask(host, Stage::Object); break;
            case ToolKind::UcsRotate: ask(host, Stage::Turn); break;
            case ToolKind::UcsView: lieLevel(host); break;
            case ToolKind::UcsAxisX:
            case ToolKind::UcsAxisY:
                points_.assign(1, host.document().ucs().origin);
                ask(host, Stage::Axis);
                break;
            default: ask(host, Stage::Origin); break;
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Origin:
                if (kind_ == ToolKind::UcsOrigin) {
                    change(host, {point, host.document().ucs().angle});
                    return;
                }
                points_.assign(1, point);
                ask(host, Stage::Axis);
                return;
            case Stage::Axis:
                if (!geo::areClose(points_.front(), point)) {
                    const auto shown = point - points_.front();
                    change(host, {points_.front(), (showsY() ? shown.perpCw() : shown).angle().normalizedTwoPi()});
                }
                return;
            case Stage::Object:
                takeObject(host, point);
                return;
            case Stage::Turn:
                // Two points show the direction of the X axis as well.
                if (points_.empty()) {
                    points_.push_back(point);
                    host.prompt("UCS Specify the second point on the X axis:");
                } else if (!geo::areClose(points_.front(), point)) {
                    change(host, {host.document().ucs().origin, (point - points_.front()).angle().normalizedTwoPi()});
                }
                return;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ == Stage::Turn && points_.empty()) {
            const auto now = host.document().ucs();
            change(host, {now.origin, (now.angle + geo::Angle::fromDegrees(value)).normalizedTwoPi()});
            return true;
        }
        if (points_.empty() || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_.front(), cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Origin || kind_ != ToolKind::Ucs) {
            return false;
        }
        if (keyword == "O") {
            ask(host, Stage::Object);
        } else if (keyword == "R") {
            ask(host, Stage::Turn);
        } else if (keyword == "V") {
            lieLevel(host);
        } else if (keyword == "P") {
            goBack(host);
        } else if (keyword == "W") {
            change(host, {});
        } else {
            return false;
        }
        return true;
    }

    /// Enter takes the value offered.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::Origin && kind_ == ToolKind::Ucs) {
            change(host, {});
        } else if (stage_ == Stage::Axis) {
            change(host, {points_.front(), host.document().ucs().angle});
        } else if (stage_ == Stage::Turn && points_.empty()) {
            onNumber(host, model::turnSign(host.document().units()) * kUsualTurn, {});
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty() || geo::areClose(points_.front(), target)) {
            return out;
        }
        const auto& base = points_.front();
        out.shapes.push_back({geo::LineSegment{base, target}, PreviewStyle::Rubber});
        out.shapes.push_back({geo::LineSegment{base, base + (showsY() ? (target - base).perpCw() : (target - base).perpCcw())}, PreviewStyle::Guide});
        addPolarFields(out, document, base, target);
        return out;
    }

private:
    enum class Stage { Origin, Axis, Object, Turn };
    static constexpr double kUsualTurn = 90.0;

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Origin:
                host.prompt(
                    kind_ == ToolKind::UcsOrigin
                        ? "UCS Specify the new origin:"
                        : "UCS Specify the origin or [Object (O)/Rotate (R)/View (V)/Previous (P)/World (W)] <World>:"
                );
                break;
            case Stage::Axis:
                host.prompt(
                    showsY() ? "UCS Specify a point on the Y axis [Enter = keep the direction]:"
                             : "UCS Specify a point on the X axis [Enter = keep the direction]:"
                );
                break;
            case Stage::Object:
                host.prompt("UCS Select the object to lie on:");
                break;
            case Stage::Turn: {
                const auto& units = host.document().units();
                host.prompt(msg(
                    "UCS Enter the rotation angle or show the X axis with two points <{}>:",
                    model::formatTurn(units, model::turnSign(units) * geo::Angle::fromDegrees(kUsualTurn).radians())
                ));
                break;
            }
        }
    }

    [[nodiscard]] bool showsY() const noexcept { return kind_ == ToolKind::UcsAxisY; }

    void lieLevel(ToolHost& host) {
        change(host, {host.document().ucs().origin, host.levelDirection().normalizedTwoPi()});
    }

    void takeObject(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntityOnAnyLayer(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto found = entity != nullptr ? model::ucsOf(entity->geometry, point) : std::nullopt;
        if (found) {
            change(host, *found);
            return;
        }
        host.prompt(entity == nullptr ? "UCS No object was selected." : "UCS This object does not show a direction.");
        ask(host, Stage::Object);
    }

    void change(ToolHost& host, const model::Ucs& next) {
        const auto& state = host.document().ucsState();
        if (!(state.current == next)) {
            host.execute(std::make_unique<core::commands::SetUcsCommand>(state.changedTo(next)));
        }
        tell(host);
    }

    void goBack(ToolHost& host) {
        auto state = host.document().ucsState();
        if (state.previous.empty()) {
            host.prompt("UCS There is no previous coordinate system.");
            markFinished();
            return;
        }
        state.current = state.previous.back();
        state.previous.pop_back();
        host.execute(std::make_unique<core::commands::SetUcsCommand>(std::move(state)));
        tell(host);
    }

    void tell(ToolHost& host) {
        const auto& document = host.document();
        if (const auto now = document.ucs(); now.isWorld()) {
            host.prompt("UCS The world coordinate system is current.");
        } else {
            host.prompt(msg(
                "UCS Origin: {}, {}; X axis: {} (in the world system)", shownLength(document, now.origin.x),
                shownLength(document, now.origin.y), model::formatDirection(document.units(), now.angle.radians())
            ));
        }
        markFinished();
    }

    ToolKind kind_;
    Stage stage_{Stage::Origin};
};

} // namespace

std::unique_ptr<Tool> makeUcsTool(ToolKind kind) {
    return std::make_unique<UcsTool>(kind);
}

} // namespace microcad::tools::detail
