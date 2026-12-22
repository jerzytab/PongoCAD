// OBWIEDNIA: draws the outline of a closed area found around a picked point.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Loops = std::vector<geo::Polyline>;

class BoundaryTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Boundary; }
    /// Snapping would move the point onto the very edge it should stay away from.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        readSettings(host);
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        auto& settings = host.settings();
        if (keyword == "T" || keyword == "TYP") {
            settings.boundaryAsRegion = !settings.boundaryAsRegion;
        } else if (keyword == "W" || keyword == "WYSPY") {
            settings.boundaryIslands = !settings.boundaryIslands;
        } else {
            return false;
        }
        readSettings(host);
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        // Closer to ellipses and splines than the preview, as the result may be measured.
        model::HatchBoundary boundary{host.document(), model::CurveDetail::Fine, false};
        auto loops = boundary.around(point);
        if (!loops) {
            host.prompt("OBWIEDNIA Nie znaleziono zamkniętego obszaru wokół tego punktu.");
        } else {
            const auto shapes = shapesOf(std::move(*loops));
            std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs;
            for (const auto& shape : shapes) {
                specs.push_back({.geometry = shape});
            }
            const auto count = specs.size();
            host.execute(std::make_unique<core::commands::AddEntitiesCommand>(std::move(specs), "OBWIEDNIA"));
            host.prompt(asRegion_ ? std::string{"OBWIEDNIA Utworzono region."}
                                  : std::format("OBWIEDNIA Utworzono polilinii: {}", count));
        }
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        /// The preview follows the mouse, so it gives up where a click would not.
        constexpr std::size_t kHoverObjects = 2'000;
        if (!boundary_ || revision_ != document.revision()) {
            boundary_.emplace(document, model::CurveDetail::Drawing, false);
            revision_ = document.revision();
            area_.reset();
        }
        if (!area_ || !geo::isInsideLoops(*area_, target)) {
            area_ = boundary_->around(target, kHoverObjects);
        }
        ToolPreview out;
        if (area_) {
            for (auto& shape : shapesOf(*area_)) {
                out.shapes.push_back({std::move(shape), PreviewStyle::Rubber});
            }
        }
        return out;
    }

private:
    void readSettings(ToolHost& host) {
        asRegion_ = host.settings().boundaryAsRegion;
        islands_ = host.settings().boundaryIslands;
    }

    void ask(ToolHost& host) const {
        host.prompt(std::format(
            "OBWIEDNIA Wskaż punkt wewnętrzny lub [Typ (T): {}/Wyspy (W): {}, Enter = koniec]:",
            asRegion_ ? "region" : "polilinia", islands_ ? "tak" : "nie"
        ));
    }

    /// One region with holes, or a polyline for every outline.
    [[nodiscard]] std::vector<model::EntityGeometry> shapesOf(Loops loops) const {
        if (!islands_) {
            loops.resize(1);
        }
        if (asRegion_) {
            return {geo::Region{std::move(loops)}};
        }
        return {std::make_move_iterator(loops.begin()), std::make_move_iterator(loops.end())};
    }

    bool asRegion_{false};
    bool islands_{true};

    mutable std::optional<model::HatchBoundary> boundary_;
    mutable std::uint64_t revision_{0};
    mutable std::optional<Loops> area_; ///< remembered while the cursor stays in it
};

} // namespace

std::unique_ptr<Tool> makeBoundaryTool() {
    return std::make_unique<BoundaryTool>();
}

} // namespace microcad::tools::detail
