// SKARPA: strokes between the top and the foot of a slope. A dike or a
// causeway is two slopes, one on each side.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/commands/Slopes.hpp>
#include <microcad/core/geometry/Slope.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/SlopeStrokes.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::SlopeSide;

class SlopeTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Slope; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return draws_; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        source_ = host.settings().insertSource;
        if (source_) {
            name_ = std::format("SKARPA \"{}\":", core::commands::signBlock(*source_->drawing)->name);
        }
        draws_ = source_.has_value(); // signs of the Library are drawn; the command joins what there is
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (draws_) {
            if (points_.empty() || !geo::areClose(points_.back(), point)) {
                points_.push_back(point);
            }
            ask(host);
            return;
        }
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        if (entity == nullptr) {
            host.prompt(std::format("{} Nie wskazano obiektu.", name_));
        } else if (!model::slopeEdgeOf(entity->geometry)) {
            host.prompt(std::format("{} Ten obiekt nie może być krawędzią skarpy.", name_));
        } else if (top_ && *id == topId_) {
            host.prompt(std::format("{} To jest już górna krawędź.", name_));
        } else {
            if (!top_) {
                topId_ = *id;
            }
            take(host, {entity->geometry});
            return;
        }
        ask(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!draws_ || !last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (draws_ && points_.size() > 2 && (keyword == "Z" || keyword == "ZAMKNIJ")) {
            takeDrawn(host, true);
        } else if (!draws_ && (keyword == "R" || keyword == "RYSUJ")) {
            draws_ = true;
            ask(host);
        } else if (draws_ && points_.empty() && (keyword == "O" || keyword == "OBIEKT")) {
            draws_ = false;
            ask(host);
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (points_.size() > 1) {
            takeDrawn(host, false);
        } else if (points_.size() == 1) {
            ask(host);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (top_) {
            out.shapes.push_back({top_->line, PreviewStyle::Ghost});
        }
        if (points_.empty()) {
            return out;
        }
        auto drawn = points_;
        drawn.push_back(target);
        for (std::size_t i = 1; i < drawn.size(); ++i) {
            out.shapes.push_back({geo::LineSegment{drawn[i - 1], drawn[i]}, PreviewStyle::Rubber});
        }
        if (const auto edge = top_ ? model::slopeEdgeOf(top_->line) : std::nullopt) {
            const auto strokes = geo::slopeStrokes(*edge, {std::move(drawn), false});
            for (std::size_t i = 0; i < std::min(strokes.size(), kMaxGhosts); ++i) {
                out.shapes.push_back({strokes[i], PreviewStyle::Ghost});
            }
        }
        addPolarFields(out, document, points_.back(), target);
        return out;
    }

private:
    void takeDrawn(ToolHost& host, bool closed) {
        geo::Polyline line;
        line.closed = closed;
        for (const auto& point : points_) {
            line.vertices.emplace_back(point, 0.0);
        }
        points_.clear();
        topId_ = {};
        take(host, {std::move(line), true});
    }

    void take(ToolHost& host, SlopeSide side) {
        if (!top_) {
            top_ = std::move(side);
            ask(host);
            return;
        }
        const auto* sign = source_ ? source_->drawing.get() : nullptr;
        auto objects = core::commands::slopeBetween(*top_, side, sign, source_ ? source_->scale : 1.0, host.document());
        if (!objects) {
            host.prompt(std::format("{} {}", name_, objects.error())); // the foot may be shown again
            ask(host);
            return;
        }
        host.execute(std::make_unique<core::commands::PasteCommand>(
            std::make_shared<const model::Document>(std::move(*objects)), geo::Vec2{}, "SKARPA"
        ));
        top_.reset(); // the other side of a dike, or the next slope
        ask(host);
    }

    void ask(ToolHost& host) const {
        const char* edge = top_ ? "dolną" : "górną";
        if (!draws_) {
            host.prompt(std::format("{} Wybierz {} krawędź lub [Rysuj (R)]{}:", name_, edge, top_ ? "" : " <koniec>"));
        } else if (points_.empty()) {
            host.prompt(std::format(
                "{} Określ punkt początkowy {} krawędzi lub [Obiekt (O)]{}:", name_, top_ ? "dolnej" : "górnej", top_ ? "" : " <koniec>"
            ));
        } else {
            host.prompt(std::format(
                "{} Określ następny punkt{}{}:", name_, points_.size() > 2 ? " lub [Zamknij (Z)]" : "",
                points_.size() > 1 ? " <koniec krawędzi>" : ""
            ));
        }
    }

    std::string name_{"SKARPA"};
    std::optional<InsertSource> source_;
    std::optional<SlopeSide> top_;
    model::EntityId topId_{};
    bool draws_{false};
};

} // namespace

std::unique_ptr<Tool> makeSlopeTool() {
    return std::make_unique<SlopeTool>();
}

} // namespace microcad::tools::detail
