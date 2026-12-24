// MLINE: parallel lines drawn as one object.
// MLEDIT: how they meet, their gaps and vertices.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/MultilineEdit.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntityCommand;
using core::commands::ModifyEntitiesCommand;
using core::commands::SetMultilineStylesCommand;
using model::MultilineAlign;

const model::Multiline* multilineAt(const model::Document& document, std::optional<model::EntityId> id) {
    const auto* entity = id ? document.findEntity(*id) : nullptr;
    return entity != nullptr ? std::get_if<model::Multiline>(&entity->geometry) : nullptr;
}

class MultilineTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Multiline; }
    [[nodiscard]] bool wantsText() const noexcept override { return asked_ == Asked::Style; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return asked_ == Asked::Point; }

    void start(ToolHost& host) override {
        scale_ = host.settings().multilineScale;
        align_ = host.settings().multilineAlign;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (asked_ != Asked::Point || (!points_.empty() && geo::areClose(points_.back(), point))) {
            return;
        }
        points_.push_back(point);
        ask(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (asked_ == Asked::Scale) {
            if (geo::isZero(value)) {
                return false;
            }
            scale_ = host.settings().multilineScale = value;
            asked_ = Asked::Point;
            ask(host);
            return true;
        }
        if (asked_ != Asked::Point || points_.empty() || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_.back(), cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_ == Asked::Align) {
            if (keyword != "T" && keyword != "Z" && keyword != "B") {
                return false;
            }
            align_ = keyword == "T" ? MultilineAlign::Top : keyword == "Z" ? MultilineAlign::Zero : MultilineAlign::Bottom;
            host.settings().multilineAlign = align_;
            asked_ = Asked::Point;
        } else if (points_.empty() && (keyword == "J" || keyword == "S" || keyword == "ST")) {
            asked_ = keyword == "J" ? Asked::Align : keyword == "S" ? Asked::Scale : Asked::Style;
        } else if (keyword == "U" && !points_.empty()) {
            points_.pop_back();
        } else if (keyword == "C" && points_.size() >= 3) {
            place(host, true);
            return true;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        const std::string_view name = line.substr(std::min(line.find_first_not_of(' '), line.size()));
        const auto& styles = host.document().multilineStyles();
        if (!name.empty()) {
            const auto* style = host.document().findMultilineStyle(name);
            if (style == nullptr) {
                host.prompt(msg("MLINE There is no style “{}”. Type the name of a multiline style <{}>:", Message::verbatim(std::string{name}),
                                Message::verbatim(host.document().currentMultilineStyle().name)));
                return;
            }
            auto changed = styles;
            changed.current = static_cast<std::size_t>(style - styles.styles.data());
            if (changed != styles) {
                host.execute(std::make_unique<SetMultilineStylesCommand>(std::move(changed), "MLINE"));
            }
        }
        asked_ = Asked::Point;
        ask(host);
    }

    void finish(ToolHost& host) override {
        if (asked_ != Asked::Point) {
            asked_ = Asked::Point;
            ask(host);
        } else if (points_.size() < 2) {
            Tool::finish(host);
        } else {
            place(host, false);
        }
    }

    /// Esc keeps what was drawn so far, as in PLINE.
    void cancel(ToolHost& host) override {
        asked_ = Asked::Point;
        if (points_.size() >= 2) {
            finish(host);
        } else {
            Tool::cancel(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        auto line = drawn(document, false);
        if (asked_ == Asked::Point && !geo::areClose(points_.back(), target)) {
            line.points.push_back(target);
        }
        if (line.isValid()) {
            out.shapes.push_back({std::move(line), PreviewStyle::Rubber});
        }
        if (asked_ == Asked::Point) {
            addPolarFields(out, document, points_.back(), target);
        }
        return out;
    }

private:
    enum class Asked { Point, Align, Scale, Style };

    [[nodiscard]] model::Multiline drawn(const model::Document& document, bool closed) const {
        model::Multiline out;
        out.points = points_;
        out.closed = closed;
        out.scale = scale_;
        out.align = align_;
        out.style = document.currentMultilineStyle();
        return out;
    }

    void place(ToolHost& host, bool closed) {
        host.execute(std::make_unique<AddEntityCommand>(drawn(host.document(), closed), "MLINE"));
        host.prompt("Command:");
        markFinished();
    }

    void ask(ToolHost& host) const {
        const auto scale = Message::verbatim(std::format("{:g}", scale_));
        const auto style = Message::verbatim(host.document().currentMultilineStyle().name);
        switch (asked_) {
            case Asked::Align: host.prompt("MLINE Which line runs through the points [Top line (T)/Zero, the middle (Z)/Bottom line (B)]:"); return;
            case Asked::Scale: host.prompt(msg("MLINE Type the scale of the multiline <{}>:", scale)); return;
            case Asked::Style: host.prompt(msg("MLINE Type the name of a multiline style <{}>:", style)); return;
            case Asked::Point: break;
        }
        if (!points_.empty()) {
            host.prompt(
                points_.size() < 3 ? "MLINE Specify the next point or [Undo (U)/Finish (Enter)]:"
                                   : "MLINE Specify the next point or [Undo (U)/Close (C)/Finish (Enter)]:"
            );
            return;
        }
        const Message align = align_ == MultilineAlign::Top ? "top line" : align_ == MultilineAlign::Zero ? "middle line" : "bottom line";
        host.prompt(msg(
            "MLINE Justification: {}, scale: {}, style: {}. Specify the start point or [Justification (J)/Scale (S)/Style (ST)]:", align, scale, style
        ));
    }

    Asked asked_{Asked::Point};
    double scale_{1.0};
    MultilineAlign align_{MultilineAlign::Top};
};

class MultilineEditTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MultilineEdit; }
    /// Places of gaps and vertices may be exact ones.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !joint() && edit_ != MultilineEdit::DeleteVertex; }

    void start(ToolHost& host) override {
        edit_ = host.settings().multilineEdit;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (first_ && multilineAt(host.document(), first_) == nullptr) { // taken away by undo
            first_.reset();
        }
        if (first_ && !joint()) { // the other end of a gap
            const auto& line = *multilineAt(host.document(), first_);
            change(host, *first_, edit_ == MultilineEdit::Weld ? model::weldedBetween(line, firstAt_, point)
                                                               : model::cutBetween(line, firstAt_, point, edit_ == MultilineEdit::CutAll));
            first_.reset();
        } else {
            pick(host, point);
        }
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* line = multilineAt(document, first_);
        if (line != nullptr && !joint()) {
            const geo::LineSegment gap{firstAt_, target};
            if (gap.length() > geo::kDefaultEps) {
                out.shapes.push_back({gap, PreviewStyle::Guide});
            }
        }
        return out;
    }

private:
    [[nodiscard]] std::optional<model::MultilineJoint> joint() const noexcept {
        using enum MultilineEdit;
        switch (edit_) {
            case ClosedCross: return model::MultilineJoint::ClosedCross;
            case OpenCross: return model::MultilineJoint::OpenCross;
            case MergedCross: return model::MultilineJoint::MergedCross;
            case ClosedTee: return model::MultilineJoint::ClosedTee;
            case OpenTee: return model::MultilineJoint::OpenTee;
            case MergedTee: return model::MultilineJoint::MergedTee;
            case Corner: return model::MultilineJoint::Corner;
            default: return std::nullopt;
        }
    }

    void pick(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* line = multilineAt(host.document(), id);
        if (line == nullptr) {
            host.prompt("MLEDIT This is not a multiline.");
            return;
        }
        if (edit_ == MultilineEdit::AddVertex || edit_ == MultilineEdit::DeleteVertex) {
            const bool adding = edit_ == MultilineEdit::AddVertex;
            if (auto changed = adding ? model::withVertexAt(*line, point) : model::withoutVertexAt(*line, point)) {
                change(host, *id, std::move(*changed));
            } else {
                host.prompt(adding ? "MLEDIT There is a vertex already." : "MLEDIT Too few vertices would stay.");
            }
            return;
        }
        if (!first_) {
            first_ = id;
            firstAt_ = point;
            return;
        }
        if (id == first_) {
            host.prompt("MLEDIT Another multiline has to be selected.");
            return;
        }
        auto both = model::joined(*multilineAt(host.document(), first_), firstAt_, *line, point, *joint());
        if (!both) {
            host.prompt("MLEDIT These multilines do not meet there, or a closed one would have to end.");
        } else {
            const std::vector before{*host.document().findEntity(*first_), *host.document().findEntity(*id)};
            auto after = before;
            after.front().geometry = std::move(both->first);
            after.back().geometry = std::move(both->second);
            host.execute(std::make_unique<ModifyEntitiesCommand>(before, std::move(after), "MLEDIT"));
        }
        first_.reset();
    }

    static void change(ToolHost& host, model::EntityId id, model::Multiline line) {
        const std::vector before{*host.document().findEntity(id)};
        auto after = before;
        after.front().geometry = std::move(line);
        host.execute(std::make_unique<ModifyEntitiesCommand>(before, std::move(after), "MLEDIT"));
    }

    void ask(ToolHost& host) const {
        const bool weld = edit_ == MultilineEdit::Weld;
        if (joint()) {
            host.prompt(first_ ? "MLEDIT Select the second multiline:" : "MLEDIT Select the first multiline [Enter = done]:");
        } else if (edit_ == MultilineEdit::AddVertex) {
            host.prompt("MLEDIT Click where to add a vertex [Enter = done]:");
        } else if (edit_ == MultilineEdit::DeleteVertex) {
            host.prompt("MLEDIT Click by the vertex to remove [Enter = done]:");
        } else if (first_) {
            host.prompt(weld ? "MLEDIT Click where to stop joining:" : "MLEDIT Click where the gap ends:");
        } else {
            host.prompt(
                weld ? "MLEDIT Click the multiline where to start joining [Enter = done]:"
                     : "MLEDIT Click the multiline where the gap starts [Enter = done]:"
            );
        }
    }

    MultilineEdit edit_{MultilineEdit::ClosedCross};
    std::optional<model::EntityId> first_;
    geo::Vec2 firstAt_{};
};

} // namespace

std::unique_ptr<Tool> makeMultilineTool(ToolKind kind) {
    if (kind == ToolKind::MultilineEdit) {
        return std::make_unique<MultilineEditTool>();
    }
    return std::make_unique<MultilineTool>();
}

} // namespace microcad::tools::detail
