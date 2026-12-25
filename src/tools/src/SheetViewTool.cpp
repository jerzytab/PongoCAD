// MVIEW: windows in a layout that show the model at a scale.
// VPORTS: the same on a layout; in the model, parts of the screen with views of their own.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <format>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using model::ViewArrangement;

class SheetViewTool final : public Tool {
public:
    explicit SheetViewTool(ToolKind kind) noexcept
        : kind_{kind},
          count_{kind == ToolKind::TwoSheetViews ? 2U : kind == ToolKind::ThreeSheetViews ? 3U : kind == ToolKind::FourSheetViews ? 4U : 1U} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !choosing_ && !choosingCount_; }

    void start(ToolHost& host) override {
        inModel_ = host.document().currentSpace().isModel() && kind_ != ToolKind::SheetView;
        if (inModel_) {
            if (count_ == 1) {
                askCount(host);
            } else {
                askArrangement(host);
            }
            return;
        }
        if (host.document().findLayout(host.document().currentSpace()) == nullptr) {
            host.prompt("MVIEW Viewports are placed on a layout. Open a layout tab or add one with the + button.");
            markFinished();
            return;
        }
        if (count_ == 1) {
            host.prompt("MVIEW Specify the first corner or [Fit sheet (F)/Two (T)/Three (R)/Four (O)]:");
        } else {
            askArrangement(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (choosingCount_) {
            const auto count = std::string_view{"NTRO"}.find(keyword); // one, two, three, four
            if (keyword.size() != 1 || count == std::string_view::npos) {
                return false;
            }
            chooseCount(host, count + 1);
            return true;
        }
        if (choosing_) {
            const auto chosen = std::ranges::find(kArrangements, keyword, &Arrangement::key);
            if (chosen == std::end(kArrangements) || (chosen->forThree && count_ != 3)) {
                return false;
            }
            arrange(host, chosen->kind);
            return true;
        }
        const auto* layout = host.document().findLayout(host.document().currentSpace());
        if (!points_.empty() || layout == nullptr) {
            return false;
        }
        if (keyword == "F") {
            add(host, layout->printable());
            return true;
        }
        if (count_ != 1 || (keyword != "T" && keyword != "R" && keyword != "O")) {
            return false;
        }
        count_ = keyword == "T" ? 2U : keyword == "R" ? 3U : 4U;
        askArrangement(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!acquiresPoints()) {
            return;
        }
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("MVIEW Specify the opposite corner:");
            return;
        }
        const auto frame = geo::BoundingBox::fromTwoPoints(points_.front(), point);
        if (geo::isZero(frame.width()) || geo::isZero(frame.height())) {
            host.prompt("MVIEW The viewport needs a width and a height. Specify the opposite corner:");
            return;
        }
        add(host, frame);
    }

    void finish(ToolHost& host) override {
        if (choosingCount_) {
            chooseCount(host, 2);
        } else if (choosing_) {
            arrange(host, count_ == 2 ? ViewArrangement::Columns : ViewArrangement::LargeLeft);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            for (const auto& frame : frames(geo::BoundingBox::fromTwoPoints(points_.front(), target))) {
                out.shapes.push_back(PreviewShape{geo::Polyline::makeRectangle(frame.min, frame.max), PreviewStyle::Rubber});
            }
        }
        return out;
    }

private:
    struct Arrangement {
        std::string_view key;
        ViewArrangement kind;
        bool forThree;
    };
    static constexpr Arrangement kArrangements[] = {
        {"S", ViewArrangement::Columns, false},   {"A", ViewArrangement::Rows, false},     {"L", ViewArrangement::LargeLeft, true},
        {"R", ViewArrangement::LargeRight, true}, {"T", ViewArrangement::LargeTop, true}, {"B", ViewArrangement::LargeBottom, true},
    };

    void askCount(ToolHost& host) {
        choosingCount_ = true;
        host.prompt("VPORTS How many parts to show the model in [One (N)/Two (T)/Three (R)/Four (O)] <Two>:");
    }

    void chooseCount(ToolHost& host, std::size_t count) {
        choosingCount_ = false;
        count_ = count;
        askArrangement(host);
    }

    void askArrangement(ToolHost& host) {
        if (count_ == 4 || count_ == 1) {
            arrange(host, ViewArrangement::Grid);
            return;
        }
        choosing_ = true;
        if (count_ == 2) {
            host.prompt("MVIEW How to place them [Side by side (S)/One above the other (A)] <Side by side>:");
        } else {
            host.prompt("MVIEW Where the large one is [Left (L)/Right (R)/Top (T)/Bottom (B)/All side by side (S)/All one above another (A)] <Left>:");
        }
    }

    void arrange(ToolHost& host, ViewArrangement arrangement) {
        arrangement_ = arrangement;
        choosing_ = false;
        if (inModel_) {
            host.divideModel(count_, arrangement_);
            if (count_ == 1) {
                host.prompt("VPORTS The model is shown in one part.");
            } else {
                host.prompt(msg("VPORTS Parts showing the model: {}. Click in one to work there; a command begun in another goes on.", count_));
            }
            markFinished();
            return;
        }
        host.prompt("MVIEW Specify the first corner of the area for them or [Fit sheet (F)]:");
    }

    [[nodiscard]] std::vector<geo::BoundingBox> frames(const geo::BoundingBox& whole) const {
        return count_ == 1 ? std::vector{whole} : model::dividedFrame(whole, count_, arrangement_);
    }

    void add(ToolHost& host, const geo::BoundingBox& whole) {
        const auto extents = host.document().computeExtents(model::SpaceId::model());
        auto change = std::make_unique<core::commands::CompositeCommand>("MVIEW");
        double scale = 1.0;
        for (const auto& frame : frames(whole)) {
            model::SheetView view;
            view.center = frame.center();
            view.width = frame.width();
            view.height = frame.height();
            view = view.showing(extents);
            scale = view.scale;
            change->add(std::make_unique<core::commands::AddEntityCommand>(view, "MVIEW"));
        }
        host.execute(std::move(change));
        if (count_ == 1) {
            host.prompt(msg("MVIEW Scale {}. Double-click in the viewport to pan or zoom the view.", model::scaleText(scale)));
        } else {
            host.prompt(msg("MVIEW Viewports added: {}. Double-click in one to pan or zoom its view.", count_));
        }
        markFinished();
    }

    ToolKind kind_;
    std::size_t count_;
    ViewArrangement arrangement_{ViewArrangement::Grid};
    bool choosing_{false}; ///< the arrangement
    bool choosingCount_{false};
    bool inModel_{false};
};

} // namespace

std::unique_ptr<Tool> makeSheetViewTool(ToolKind kind) {
    return std::make_unique<SheetViewTool>(kind);
}

} // namespace microcad::tools::detail
