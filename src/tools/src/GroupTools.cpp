// GROUP and UNGROUP: objects that are selected together.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Groups.hpp>

#include <algorithm>
#include <set>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace model = core::model;

class GroupTool final : public Tool {
public:
    explicit GroupTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& /*host*/, const core::geometry::Vec2& /*point*/) override {}

    void start(ToolHost& host) override {
        if (kind_ == ToolKind::Group) {
            join(host);
        } else {
            takeApart(host);
        }
        markFinished();
    }

private:
    static void join(ToolHost& host) {
        const std::vector<model::EntityId> ids{host.selection().begin(), host.selection().end()};
        if (ids.size() < 2) {
            host.prompt("GROUP A group needs at least two objects.");
            return;
        }
        host.execute(core::commands::setGroup(host.document(), ids, std::make_shared<const model::ObjectGroup>()));
        host.prompt(msg("GROUP Objects in the group: {}. A click on one selects all of them.", ids.size()));
    }

    static void takeApart(ToolHost& host) {
        std::vector<model::EntityId> ids;
        std::set<const model::ObjectGroup*> groups;
        for (const auto id : model::withTheirGroups(host.document(), host.selection())) {
            if (const auto* entity = host.document().findEntity(id); entity != nullptr && entity->group) {
                ids.push_back(id);
                groups.insert(entity->group.get());
            }
        }
        if (ids.empty()) {
            host.prompt("UNGROUP There are no groups among the selected objects.");
            return;
        }
        host.execute(core::commands::setGroup(host.document(), ids, nullptr));
        host.prompt(msg("UNGROUP Groups taken apart: {}", groups.size()));
        host.clearSelection();
    }

    ToolKind kind_;
};

} // namespace

std::unique_ptr<Tool> makeGroupTool(ToolKind kind) {
    return std::make_unique<GroupTool>(kind);
}

} // namespace microcad::tools::detail
