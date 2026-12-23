// KOPIUJSCHOWEK, WYTNIJ, KOPIUJBAZ and WKLEJ. The clipboard itself belongs to
// the host.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Paste.hpp>

#include <format>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class CopyClipTool final : public Tool {
public:
    explicit CopyClipTool(ToolKind kind) noexcept : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        if (kind_ == ToolKind::CopyBase) {
            host.prompt("COPYBASE Specify the base point:");
        } else {
            copy(host, std::nullopt);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override { copy(host, point); }

private:
    void copy(ToolHost& host, std::optional<geo::Vec2> base) {
        markFinished();
        const auto selection = host.selection();
        std::vector<model::EntityId> ids;
        for (const auto id : selection) {
            const auto* entity = host.document().findEntity(id);
            if (entity != nullptr && !std::holds_alternative<model::SheetView>(entity->geometry)) {
                ids.push_back(id);
            }
        }
        const auto count = ids.size();
        const std::string_view name = kind_ == ToolKind::CutClip ? "WYTNIJ" : "KOPIUJ";
        if (count == 0) {
            host.prompt(msg("{} Viewports cannot be copied to the clipboard.", name));
            return;
        }
        auto objects = core::commands::copyOfObjects(host.document(), ids);
        const auto from = base.value_or(core::commands::objectBounds(objects).min);
        if (!host.copyToClipboard(objects, from)) {
            host.prompt(msg("{} The objects could not be put on the clipboard.", name));
            return;
        }
        if (kind_ == ToolKind::CutClip) {
            host.execute(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(ids), "WYTNIJ"));
            host.clearSelection();
        }
        host.prompt(msg("{} Objects on the clipboard: {}", name, count));
    }

    ToolKind kind_;
};

/// Places ToolSettings::pasted.
class PasteTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Paste; }

    void start(ToolHost& host) override {
        objects_ = host.settings().pasted;
        base_ = host.settings().pastedBase;
        if (!objects_ || objects_->entityCount() == 0) {
            host.prompt("PASTECLIP There are no MicroCAD objects on the clipboard.");
            markFinished();
            return;
        }
        // Drawings in other units: the objects keep their real size.
        if (const double factor = model::insertScale(objects_->units(), host.document().units());
            !geo::isClose(factor, 1.0, 1e-12)) {
            const auto unit = [](const model::Document& d) {
                return model::insertUnits()[static_cast<std::size_t>(d.units().insertUnit)].name;
            };
            host.prompt(msg("PASTECLIP Units converted: {} to {} (× {:.6g})", unit(*objects_), unit(host.document()), factor));
            objects_ = std::make_shared<const model::Document>(core::commands::scaledObjects(*objects_, factor));
            base_ = base_ * factor;
        }
        host.prompt("PASTECLIP Specify the insertion point:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        host.execute(std::make_unique<core::commands::PasteCommand>(objects_, point - base_));
        host.prompt(msg("PASTECLIP Objects pasted: {}", objects_->entityCount()));
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!objects_) {
            return out;
        }
        for (const auto& entity : objects_->entities()) {
            if (out.shapes.size() >= kMaxGhosts) {
                break;
            }
            out.shapes.push_back(
                PreviewShape{model::translateGeometry(entity.geometry, target - base_), PreviewStyle::Ghost}
            );
        }
        return out;
    }

private:
    std::shared_ptr<const model::Document> objects_{};
    geo::Vec2 base_{};
};

} // namespace

std::unique_ptr<Tool> makeClipboardTool(ToolKind kind) {
    if (kind == ToolKind::Paste) {
        return std::make_unique<PasteTool>();
    }
    return std::make_unique<CopyClipTool>(kind);
}

} // namespace microcad::tools::detail
