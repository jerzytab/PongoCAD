// TABLE: places the table put together in its window.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Table.hpp>

#include <utility>

namespace microcad::tools::detail {

namespace {

class TableTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Table; }

    void start(ToolHost& host) override {
        if (host.settings().table == nullptr || !host.settings().table->isValid()) {
            host.prompt("TABLE There is no table to insert.");
            markFinished();
            return;
        }
        table_ = *host.settings().table;
        table_.rotation = (table_.rotation + host.document().ucs().angle).normalizedTwoPi();
        host.prompt("TABLE Specify the top left corner:");
    }

    void onPoint(ToolHost& host, const core::geometry::Vec2& point) override {
        table_.position = point;
        host.execute(std::make_unique<core::commands::AddEntityCommand>(table_, "TABLE"));
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const core::geometry::Vec2& target
    ) const override {
        auto shown = table_;
        shown.position = target;
        ToolPreview out;
        out.shapes.push_back(PreviewShape{std::move(shown), PreviewStyle::Rubber});
        return out;
    }

private:
    core::geometry::Table table_{};
};

} // namespace

std::unique_ptr<Tool> makeTableTool() {
    return std::make_unique<TableTool>();
}

} // namespace microcad::tools::detail
