// GROUP and UNGROUP: objects that are selected together.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Groups.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace model = core::model;

class GroupTool final : public Tool {
public:
    explicit GroupTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    /// GROUP selects by itself, as a name can be given meanwhile.
    [[nodiscard]] bool requiresSelection() const noexcept override { return kind_ == ToolKind::Ungroup; }
    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return asking_ == Asking::Objects && !isFinished(); }
    [[nodiscard]] bool choosesWhileSelecting() const noexcept override { return kind_ == ToolKind::Group; }
    [[nodiscard]] bool wantsText() const noexcept override { return asking_ == Asking::Name || asking_ == Asking::Description; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& /*host*/, const core::geometry::Vec2& /*point*/) override {}

    void start(ToolHost& host) override {
        if (kind_ == ToolKind::Ungroup) {
            takeApart(host);
        } else if (host.selection().empty()) {
            askForObjects(host);
            return;
        } else {
            join(host);
        }
        markFinished();
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asking_ != Asking::Objects) {
            return false;
        }
        if (keyword == "N") {
            asking_ = Asking::Name;
            host.prompt("GROUP Type the name of the group [Enter = none]:");
        } else if (keyword == "D") {
            asking_ = Asking::Description;
            host.prompt("GROUP Type the description of the group [Enter = none]:");
        } else {
            return false;
        }
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        const auto from = line.find_first_not_of(' ');
        const std::string typed{from == std::string_view::npos ? std::string_view{} : line.substr(from, line.find_last_not_of(' ') - from + 1)};
        if (asking_ == Asking::Description) {
            group_.description = typed;
        } else if (!typed.empty() && !model::isValidBlockName(typed)) {
            host.prompt(msg("GROUP A name cannot have the characters {}", "< > / \\ \" : ; ? * | , = `"));
            return;
        } else if (!typed.empty() && model::isGroupName(host.document(), typed)) {
            host.prompt(msg("GROUP There is a group “{}” already. Type another name:", typed));
            return;
        } else {
            group_.name = typed;
        }
        askForObjects(host);
    }

private:
    enum class Asking { Nothing, Objects, Name, Description };

    void askForObjects(ToolHost& host) {
        asking_ = Asking::Objects;
        host.prompt("GROUP Select objects or [Name (N)/Description (D)] [Enter = done]:");
    }

    void join(ToolHost& host) const {
        const std::vector<model::EntityId> ids{host.selection().begin(), host.selection().end()};
        if (ids.size() < 2) {
            host.prompt("GROUP A group needs at least two objects.");
            return;
        }
        host.execute(core::commands::setGroup(host.document(), ids, std::make_shared<const model::ObjectGroup>(group_)));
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
    Asking asking_{Asking::Nothing};
    model::ObjectGroup group_{};
};

} // namespace

std::unique_ptr<Tool> makeGroupTool(ToolKind kind) {
    return std::make_unique<GroupTool>(kind);
}

} // namespace pongocad::tools::detail
