// ALIGN: moves, turns and, when wanted, scales objects so that two of their
// points go to two other ones.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// points_: a point of the objects, where it goes, then the same once more.
class AlignObjectsTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::AlignObjects; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return points_.size() < 4; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.size() % 2 == 1 ? lastPoint() : std::nullopt;
    }

    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.size() == 4) {
            ask(host);
            return;
        }
        if (points_.size() >= 2 && geo::areClose(points_[points_.size() - 2], point)) {
            host.prompt("ALIGN The second point has to be another one than the first.");
        } else {
            points_.push_back(point);
        }
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (points_.size() != 4 || (keyword != "Y" && keyword != "N")) {
            return false;
        }
        align(host, keyword == "Y");
        return true;
    }

    void finish(ToolHost& host) override {
        if (points_.size() == 2 || points_.size() == 4) {
            align(host, false);
        } else if (points_.empty()) {
            Tool::finish(host);
        } else {
            ask(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> selection, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        auto points = points_;
        if (points.size() % 2 == 1) {
            points.push_back(target);
        }
        for (std::size_t i = 0; i + 1 < points.size(); i += 2) {
            addGuide(out, points[i], points[i + 1]);
        }
        if (points.size() == 4 && geo::areClose(points[1], points[3])) {
            points.resize(2);
        }
        if (points.size() >= 2) {
            addChanged(out, document, selection, [&](const model::Entity& e) { return aligned(e.geometry, points, false); });
        }
        return out;
    }

private:
    [[nodiscard]] static model::EntityGeometry aligned(
        const model::EntityGeometry& geometry, const std::vector<geo::Vec2>& points, bool scaled
    ) {
        auto out = model::translateGeometry(geometry, points[1] - points[0]);
        if (points.size() < 4) {
            return out;
        }
        const auto from = points[2] - points[0];
        const auto to = points[3] - points[1];
        out = model::rotateGeometry(out, points[1], to.angle() - from.angle());
        return scaled ? model::scaleGeometry(out, points[1], to.length() / from.length()) : out;
    }

    void align(ToolHost& host, bool scaled) {
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto id : host.selection()) {
            if (const auto* entity = host.document().findEntity(id)) {
                before.push_back(*entity);
                after.push_back(*entity);
                after.back().geometry = aligned(entity->geometry, points_, scaled);
            }
        }
        if (!after.empty()) {
            host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "ALIGN"));
        }
        host.prompt("Command:");
        markFinished();
    }

    void ask(ToolHost& host) const {
        switch (points_.size()) {
            case 0: host.prompt("ALIGN Specify the first point of the objects:"); break;
            case 1: host.prompt("ALIGN Specify where it goes:"); break;
            case 2: host.prompt("ALIGN Specify the second point of the objects or press Enter to move only:"); break;
            case 3: host.prompt("ALIGN Specify the point towards which it goes:"); break;
            default: host.prompt("ALIGN Scale the objects so that the second point fits as well? [Yes (Y)/No (N)] <No>:"); break;
        }
    }
};

} // namespace

std::unique_ptr<Tool> makeAlignObjectsTool() {
    return std::make_unique<AlignObjectsTool>();
}

} // namespace pongocad::tools::detail
