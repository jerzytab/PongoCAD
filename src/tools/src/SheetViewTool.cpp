// RZUTNIA: a window in a layout that shows the model at a scale.

#include "BuiltinTools.hpp"

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <format>

namespace opencad2d::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class SheetViewTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::SheetView; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return true; }

    void start(ToolHost& host) override {
        if (host.document().findLayout(host.document().currentSpace()) == nullptr) {
            host.prompt("RZUTNIA Rzutnie wstawia się w układzie. Otwórz zakładkę układu lub dodaj nową przyciskiem +.");
            markFinished();
            return;
        }
        host.prompt("RZUTNIA Określ pierwszy narożnik lub [Cały arkusz (C)]:");
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto* layout = host.document().findLayout(host.document().currentSpace());
        if (!points_.empty() || layout == nullptr || (keyword != "C" && keyword != "CAŁY")) {
            return false;
        }
        add(host, layout->printable());
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("RZUTNIA Określ przeciwległy narożnik:");
            return;
        }
        const auto frame = geo::BoundingBox::fromTwoPoints(points_.front(), point);
        if (geo::isZero(frame.width()) || geo::isZero(frame.height())) {
            host.prompt("RZUTNIA Rzutnia musi mieć szerokość i wysokość. Określ przeciwległy narożnik:");
            return;
        }
        add(host, frame);
    }



    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            out.shapes.push_back(PreviewShape{geo::Polyline::makeRectangle(points_.front(), target), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    void add(ToolHost& host, const geo::BoundingBox& frame) {
        model::SheetView view;
        view.center = frame.center();
        view.width = frame.width();
        view.height = frame.height();
        view = view.showing(host.document().computeExtents(model::SpaceId::model()));
        host.execute(std::make_unique<core::commands::AddEntityCommand>(view, "RZUTNIA"));
        host.prompt(std::format(
            "RZUTNIA Skala {}. Kliknij dwukrotnie w rzutni, aby przesunąć lub powiększyć widok.",
            model::scaleText(view.scale)
        ));
        markFinished();
    }


};

} // namespace

std::unique_ptr<Tool> makeSheetViewTool() {
    return std::make_unique<SheetViewTool>();
}

} // namespace opencad2d::tools::detail
