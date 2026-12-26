// AIMLEADEREDITADD, AIMLEADEREDITREMOVE: more or fewer arrows of one note.
// MLEADERCOLLECT: one note from many.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Leader.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <limits>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

const geo::Leader* leaderAt(const model::Document& document, model::EntityId id) {
    const auto* entity = document.findEntity(id);
    const auto* leader = entity != nullptr ? std::get_if<geo::Leader>(&entity->geometry) : nullptr;
    return leader != nullptr && leader->points.size() >= 2 ? leader : nullptr;
}

class LeaderLinesTool final : public Tool {
public:
    explicit LeaderLinesTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return leader_ && isAdding(); }

    void start(ToolHost& host) override {
        for (const auto id : host.selection()) {
            if (leaderAt(host.document(), id) != nullptr) {
                leader_ = leader_ ? std::nullopt : std::optional{id};
            }
        }
        host.clearSelection();
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto* leader = leader_ ? leaderAt(host.document(), *leader_) : nullptr;
        if (leader == nullptr) { // none yet, or taken away by undo
            const auto id = host.pickEntity(point);
            leader_ = id && leaderAt(host.document(), *id) != nullptr ? id : std::nullopt;
            if (!leader_) {
                say(host, "This is not a leader.");
            }
        } else if (isAdding()) {
            if (!geo::areClose(point, leader->points.back())) {
                change(host, withArrow(*leader, point));
            }
        } else if (leader->branches.empty()) {
            say(host, "The last line cannot be removed.");
        } else {
            auto lines = leader->lines();
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(nearest(lines, point)));
            change(host, leader->withLines(std::move(lines)));
        }
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* leader = leader_ ? leaderAt(document, *leader_) : nullptr;
        if (leader == nullptr) {
            return out;
        }
        if (isAdding()) {
            if (!geo::areClose(target, leader->points.back())) {
                out.shapes.push_back({withArrow(*leader, target), PreviewStyle::Rubber});
            }
        } else if (!leader->branches.empty()) { // the one that a click would remove
            const auto lines = leader->lines();
            geo::Polyline line;
            for (const auto& p : lines[nearest(lines, target)]) {
                line.vertices.emplace_back(p, 0.0);
            }
            out.shapes.push_back({std::move(line), PreviewStyle::Guide});
        }
        return out;
    }

private:
    [[nodiscard]] bool isAdding() const noexcept { return kind_ == ToolKind::AddLeaderLine; }

    [[nodiscard]] static geo::Leader withArrow(geo::Leader leader, const geo::Vec2& tip) {
        leader.branches.push_back({tip});
        return leader;
    }

    [[nodiscard]] static std::size_t nearest(const std::vector<std::vector<geo::Vec2>>& lines, const geo::Vec2& point) {
        std::size_t best = 0;
        double least = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < lines.size(); ++i) {
            for (std::size_t j = 1; j < lines[i].size(); ++j) {
                const double far = geo::LineSegment{lines[i][j - 1], lines[i][j]}.closestPoint(point).distanceTo(point);
                if (far < least) {
                    least = far;
                    best = i;
                }
            }
        }
        return best;
    }

    void change(ToolHost& host, geo::Leader leader) const {
        const auto before = *host.document().findEntity(*leader_);
        auto after = before;
        after.geometry = std::move(leader);
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{before}, std::vector{std::move(after)}, isAdding() ? "AIMLEADEREDITADD" : "AIMLEADEREDITREMOVE"
        ));
    }

    void say(ToolHost& host, const Message& text) const {
        host.prompt(msg("{} {}", isAdding() ? "AIMLEADEREDITADD" : "AIMLEADEREDITREMOVE", text));
    }

    void ask(ToolHost& host) const {
        say(host, !leader_       ? "Select a leader:"
                  : isAdding()   ? "Specify the location of the next arrowhead [Enter = done]:"
                                 : "Click the line to remove [Enter = done]:");
    }

    ToolKind kind_;
    std::optional<model::EntityId> leader_;
};

class CollectLeadersTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::CollectLeaders; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        std::ranges::copy_if(host.selection(), std::back_inserter(ids_), [&](auto id) { return leaderAt(host.document(), id) != nullptr; });
        host.clearSelection();
        if (ids_.size() < 2) {
            host.prompt("MLEADERCOLLECT Select at least two leaders.");
            markFinished();
            return;
        }
        // The notes one under another, as they were on the drawing.
        std::ranges::stable_sort(ids_, std::ranges::greater{}, [&](auto id) { return leaderAt(host.document(), id)->points.back().y; });
        host.prompt("MLEADERCOLLECT Specify the place of the common text:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto whole = collected(host.document(), point);
        if (!whole) {
            host.prompt("MLEADERCOLLECT Specify the place of the common text:");
            return;
        }
        auto spec = core::commands::AddEntitiesCommand::NewEntitySpec::like(*host.document().findEntity(ids_.front()), *whole);
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(ids_, std::vector{std::move(spec)}, "MLEADERCOLLECT"));
        host.prompt("Command:");
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (auto whole = collected(document, target)) {
            out.shapes.push_back({std::move(*whole), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    /// Straight to every arrowhead: the bends were for the old places of the texts.
    [[nodiscard]] std::optional<geo::Leader> collected(const model::Document& document, const geo::Vec2& end) const {
        std::optional<geo::Leader> out;
        std::vector<std::string> texts;
        std::vector<std::vector<geo::Vec2>> lines;
        for (const auto id : ids_) {
            const auto* leader = leaderAt(document, id);
            if (leader == nullptr) {
                return std::nullopt;
            }
            if (!out) {
                out = *leader;
            }
            if (!leader->text.empty() && !std::ranges::contains(texts, leader->text)) {
                texts.push_back(leader->text);
            }
            for (const auto& line : leader->lines()) {
                if (geo::areClose(line.front(), end)) {
                    return std::nullopt;
                }
                lines.push_back({line.front(), end});
            }
        }
        if (!out) {
            return std::nullopt;
        }
        out->text.clear();
        for (const auto& text : texts) {
            out->text += (out->text.empty() ? "" : "\n") + text;
        }
        // The text goes away from most of the arrows.
        const auto along = geo::Vec2::fromPolar(1.0, out->rotation);
        double towards = 0.0;
        for (const auto& line : lines) {
            towards += (end - line.front()).normalized().dot(along);
        }
        const auto agrees = [&](const auto& line) { return (end - line.front()).dot(along) * towards >= 0.0; };
        std::ranges::stable_partition(lines, agrees);
        out->points = lines.front();
        out->branches.clear();
        for (const auto& line : lines | std::views::drop(1)) {
            out->branches.push_back({line.front()});
        }
        return out;
    }

    std::vector<model::EntityId> ids_;
};

} // namespace

std::unique_ptr<Tool> makeLeaderLinesTool(ToolKind kind) {
    if (kind == ToolKind::CollectLeaders) {
        return std::make_unique<CollectLeadersTool>();
    }
    return std::make_unique<LeaderLinesTool>(kind);
}

} // namespace pongocad::tools::detail
