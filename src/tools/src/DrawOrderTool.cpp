// PORZĄDEKRYS: which objects cover which. NAWIERZCH, NASPÓD, NADOBIEKT and
// PODOBIEKT are the same with the option already chosen.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/DrawOrder.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace model = core::model;
using model::DrawMove;

class DrawOrderTool final : public Tool {
public:
    explicit DrawOrderTool(ToolKind kind) : kind_{kind} {
        switch (kind) {
            case ToolKind::BringToFront: move_ = DrawMove::Front; break;
            case ToolKind::SendToBack: move_ = DrawMove::Back; break;
            case ToolKind::BringAbove: move_ = DrawMove::Above; break;
            case ToolKind::SendBelow: move_ = DrawMove::Below; break;
            default: break;
        }
    }

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return asked_ && !isFinished(); }

    /// Called once more when the references are selected.
    void start(ToolHost& host) override {
        const auto selection = host.selection();
        if (!asked_) {
            ids_.assign(selection.begin(), selection.end());
            if (move_) {
                choose(host, *move_);
            } else {
                host.prompt("PORZĄDEKRYS Podaj opcję [Nad obiekt (N)/Pod obiekt (P)/Wierzch (W)/Spód (S)] <Spód>:");
            }
            return;
        }
        std::vector<model::EntityId> references{selection.begin(), selection.end()};
        std::erase_if(references, [&](auto id) { return std::ranges::contains(ids_, id); });
        if (references.empty()) {
            host.clearSelection();
            host.prompt("PORZĄDEKRYS To są obiekty przesuwane. Wybierz inne jako odniesienie [Enter = gotowe]:");
            return;
        }
        apply(host, references);
    }

    void onPoint(ToolHost& /*host*/, const core::geometry::Vec2& /*point*/) override {}

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_) {
            return false;
        }
        if (keyword == "N" || keyword == "NAD") {
            choose(host, DrawMove::Above);
        } else if (keyword == "P" || keyword == "POD") {
            choose(host, DrawMove::Below);
        } else if (keyword == "W" || keyword == "WIERZCH") {
            choose(host, DrawMove::Front);
        } else if (keyword == "S" || keyword == "SPÓD") {
            choose(host, DrawMove::Back);
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (asked_) {
            Tool::finish(host);
        } else {
            choose(host, DrawMove::Back);
        }
    }

private:
    void choose(ToolHost& host, DrawMove move) {
        move_ = move;
        if (move == DrawMove::Front || move == DrawMove::Back) {
            apply(host, {});
            return;
        }
        asked_ = true;
        host.clearSelection();
        host.prompt(std::format(
            "PORZĄDEKRYS Wybierz obiekty odniesienia, {} którymi mają się znaleźć [Enter = gotowe]:",
            move == DrawMove::Above ? "nad" : "pod"
        ));
    }

    void apply(ToolHost& host, const std::vector<model::EntityId>& references) {
        auto places = model::placesAfterMove(host.document(), ids_, *move_, references);
        markFinished();
        host.clearSelection();
        if (places.empty()) {
            host.prompt("PORZĄDEKRYS Obiekty już są w tym miejscu.");
            return;
        }
        host.execute(std::make_unique<core::commands::SetDrawOrderCommand>(std::move(places)));
        host.prompt(std::format("PORZĄDEKRYS Przesunięto obiektów: {}", ids_.size()));
    }

    ToolKind kind_;
    std::optional<DrawMove> move_{};
    bool asked_{false}; ///< for the references
    std::vector<model::EntityId> ids_{};
};

} // namespace

std::unique_ptr<Tool> makeDrawOrderTool(ToolKind kind) {
    return std::make_unique<DrawOrderTool>(kind);
}

} // namespace microcad::tools::detail
