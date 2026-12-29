// HIDEOBJECTS, ISOLATEOBJECTS and UNISOLATEOBJECTS: objects out of sight for a while.

#include "BuiltinTools.hpp"

#include <algorithm>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace model = core::model;

class ObjectVisibilityTool final : public Tool {
public:
    explicit ObjectVisibilityTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return kind_ != ToolKind::ShowObjects; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& /*host*/, const core::geometry::Vec2& /*point*/) override {}

    void start(ToolHost& host) override {
        switch (kind_) {
            case ToolKind::HideObjects: hide(host); break;
            case ToolKind::IsolateObjects: isolate(host); break;
            default: showAll(host); break;
        }
        markFinished();
    }

private:
    static void hide(ToolHost& host) {
        const std::vector<model::EntityId> ids{host.selection().begin(), host.selection().end()};
        host.clearSelection();
        host.hideObjects(ids);
        host.prompt(msg("HIDEOBJECTS Hidden objects: {}. UNISOLATEOBJECTS shows them again.", ids.size()));
    }

    static void isolate(ToolHost& host) {
        const auto& document = host.document();
        std::vector<model::EntityId> others;
        for (const auto& entity : document.entities()) {
            if (entity.space == document.currentSpace() && !document.isOutOfReach(entity)
                && !std::ranges::contains(host.selection(), entity.id)) {
                others.push_back(entity.id);
            }
        }
        host.hideObjects(others);
        host.prompt(msg("ISOLATEOBJECTS Hidden objects: {}. UNISOLATEOBJECTS shows them again.", others.size()));
    }

    static void showAll(ToolHost& host) {
        const auto count = host.document().hiddenObjects().size();
        if (count == 0) {
            host.prompt("UNISOLATEOBJECTS No objects are hidden.");
            return;
        }
        host.showHiddenObjects();
        host.prompt(msg("UNISOLATEOBJECTS Objects shown again: {}", count));
    }

    ToolKind kind_;
};

} // namespace

std::unique_ptr<Tool> makeObjectVisibilityTool(ToolKind kind) {
    return std::make_unique<ObjectVisibilityTool>(kind);
}

} // namespace pongocad::tools::detail
