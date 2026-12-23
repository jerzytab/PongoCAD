// Draws a gate or a wicket of the Library between two posts and cuts the fence
// on which they stand.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Openings.hpp>
#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Measure.hpp>

#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;
using core::commands::Opening;

class OpeningTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Opening; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.size() == 1 ? lastPoint() : std::nullopt;
    }

    void start(ToolHost& host) override {
        source_ = host.settings().insertSource;
        sign_ = source_ ? core::commands::signBlock(*source_->drawing) : nullptr;
        if (!sign_) {
            markFinished();
            return;
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.size() == 2) {
            place(host, {points_[0], points_[1], point});
            return;
        }
        auto post = point;
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        if (points_.empty()) {
            fence_ = entity != nullptr && model::curveLength(entity->geometry) ? id : std::nullopt;
        }
        if (const auto* fence = fence_ ? host.document().findEntity(*fence_) : nullptr) {
            if (points_.empty() || id == fence_) {
                post = fence->closestPoint(point);
            } else if (fence->distanceToPoint(point) > geo::kDefaultEps) {
                fence_.reset(); // the other post is elsewhere
            }
        }
        if (!points_.empty() && geo::areClose(points_.front(), post)) {
            host.prompt("ZNAK Drugi słupek musi być w innym miejscu.");
        } else {
            points_.push_back(post);
        }
        ask(host);
    }

    /// The width, along the fence towards the cursor.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (points_.size() != 1 || value <= geo::kDefaultEps) {
            return false;
        }
        const auto* fence = fence_ ? host.document().findEntity(*fence_) : nullptr;
        onPoint(host, pointTowards(points_.front(), fence != nullptr ? fence->closestPoint(cursor) : cursor, value));
        return true;
    }

    void finish(ToolHost& host) override {
        if (points_.empty()) {
            Tool::finish(host);
        } else {
            ask(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const bool sideNext = points_.size() == 2;
        const auto second = sideNext ? points_[1] : target;
        // Before the side is known: to the left.
        const auto side = sideNext ? target : points_[0] + (second - points_[0]).perpCcw();
        if (auto insert = core::commands::openingInsert(*sign_, {points_[0], second, side}, source_->scale, "?")) {
            out.shapes.push_back({std::move(*insert), PreviewStyle::Rubber});
        }
        if (!sideNext) {
            addPolarFields(out, document, points_[0], target);
        }
        return out;
    }

private:
    void place(ToolHost& host, const Opening& opening) {
        points_.clear();
        auto objects = core::commands::openingAt(*source_->drawing, opening, source_->scale, host.document());
        if (!objects) {
            host.prompt(msg("ZNAK {}", Message::ofProgram(objects.error())));
            ask(host);
            return;
        }
        auto all = std::make_unique<core::commands::CompositeCommand>("ZNAK");
        const auto* fence = fence_ ? host.document().findEntity(*fence_) : nullptr;
        auto left = fence != nullptr ? core::commands::withGap(fence->geometry, opening.first, opening.second)
                                     : std::vector<model::EntityGeometry>{};
        if (!left.empty()) {
            std::vector<AddEntitiesCommand::NewEntitySpec> specs;
            for (auto& piece : left) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*fence, std::move(piece)));
            }
            specs.front().keeps = fence->id;
            all->add(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::vector{fence->id}, std::move(specs), "ZNAK"));
        }
        const bool cut = !all->empty();
        all->add(std::make_unique<core::commands::PasteCommand>(
            std::make_shared<const model::Document>(std::move(*objects)), geo::Vec2{}, "ZNAK"
        ));
        host.execute(std::move(all));
        host.prompt(cut ? "ZNAK Ogrodzenie przerwano między słupkami." : "ZNAK Słupki nie stoją na jednej linii, więc nic nie przerwano.");
        fence_.reset();
        ask(host);
    }

    void ask(ToolHost& host) const {
        host.prompt(
            points_.empty()       ? msg("ZNAK \"{}\": wskaż na ogrodzeniu pierwszy słupek <koniec>:", sign_->name)
            : points_.size() == 1 ? "ZNAK Wskaż drugi słupek lub podaj szerokość:"
                                  : "ZNAK Wskaż stronę, na którą się otwiera:"
        );
    }

    std::optional<InsertSource> source_;
    model::BlockPtr sign_;
    std::optional<model::EntityId> fence_;
};

} // namespace

std::unique_ptr<Tool> makeOpeningTool() {
    return std::make_unique<OpeningTool>();
}

} // namespace microcad::tools::detail
