// MLEADER: an arrow, any number of bends, then the lines of its text.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Leader.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class LeaderTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Leader; }
    [[nodiscard]] bool wantsText() const noexcept override { return typing_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !typing_; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (typing_) {
            return;
        }
        if (!points_.empty() && geo::areClose(points_.back(), point)) {
            host.prompt("MLEADER The points must be different. Specify the next point:");
            return;
        }
        points_.push_back(point);
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (typing_ || points_.empty() || keyword != "U") {
            return false;
        }
        points_.pop_back();
        ask(host);
        return true;
    }

    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    /// An empty line completes the text.
    void onText(ToolHost& host, std::string_view line) override {
        typed_.clear();
        if (line.find_first_not_of(' ') == std::string_view::npos) {
            complete(host);
            return;
        }
        text_ += text_.empty() ? "" : "\n";
        text_ += line;
    }

    void finish(ToolHost& host) override {
        if (typing_) {
            if (!typed_.empty()) {
                onText(host, std::string{typed_});
            }
            if (!isFinished()) {
                complete(host);
            }
        } else if (points_.size() < 2) {
            Tool::finish(host);
        } else {
            typing_ = true;
            ask(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        auto shown = leader(document);
        if (typing_) {
            shown.text += shown.text.empty() ? "" : "\n";
            shown.text += typed_ + "|";
        } else if (!points_.empty() && !geo::areClose(points_.back(), target)) {
            shown.points.push_back(target);
        }
        if (shown.points.size() > 1) {
            out.shapes.push_back(PreviewShape{std::move(shown), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    void ask(ToolHost& host) const {
        if (typing_) {
            host.prompt("MLEADER Type the text; Enter = next line, an empty line finishes:");
        } else if (points_.empty()) {
            host.prompt("MLEADER Specify the arrowhead location:");
        } else if (points_.size() == 1) {
            host.prompt("MLEADER Specify the next point or [Undo (U)]:");
        } else {
            host.prompt("MLEADER Specify the next point or [Undo (U)] [Enter = text]:");
        }
    }

    [[nodiscard]] geo::Leader leader(const model::Document& document) const {
        geo::Leader out;
        out.points = points_;
        out.text = text_;
        out.rotation = document.ucs().angle;
        out.style = document.currentDimensionStyle();
        out.annotation = core::model::newAnnotation(document, out.style.annotative);
        return out;
    }

    void complete(ToolHost& host) {
        host.execute(std::make_unique<core::commands::AddEntityCommand>(leader(host.document()), "MLEADER"));
        markFinished();
    }

    bool typing_{false};
    std::string text_;
    std::string typed_;
};

} // namespace

std::unique_ptr<Tool> makeLeaderTool() {
    return std::make_unique<LeaderTool>();
}

} // namespace microcad::tools::detail
