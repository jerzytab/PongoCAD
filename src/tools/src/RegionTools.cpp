// REGION makes regions of outlines; SUMA, RÓŻNICA and ILOCZYN join them, take
// one from another and leave the common part.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Regions.hpp>

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Spec = core::commands::AddEntitiesCommand::NewEntitySpec;

class MakeRegionTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MakeRegion; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        const auto& document = host.document();
        auto found = model::makeRegions(document, host.selection());
        markFinished();
        if (found.made.empty()) {
            host.prompt("REGION Wybrane obiekty nie zamykają żadnego obszaru.");
            return;
        }
        std::vector<Spec> specs;
        for (auto& [region, like, replacesOne] : found.made) {
            specs.push_back(Spec::like(*document.findEntity(like), std::move(region)));
            if (replacesOne) {
                specs.back().keeps = like;
            }
        }
        const auto count = specs.size();
        host.clearSelection();
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(
            std::move(found.used), std::move(specs), "REGION"
        ));
        host.prompt(std::format("REGION Utworzono regionów: {}", count));
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

class CombineRegionsTool final : public Tool {
public:
    explicit CombineRegionsTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        // Undo may have taken some away since.
        std::erase_if(first_, [&](auto id) { return host.document().findEntity(id) == nullptr; });
        auto& chosen = first_.empty() ? first_ : second_;
        for (const auto id : host.selection()) {
            if (!std::ranges::contains(first_, id) && model::asRegion(host.document().findEntity(id)->geometry)) {
                chosen.push_back(id);
            }
        }
        if (kind_ != ToolKind::SubtractRegions) {
            if (first_.size() < 2) {
                refuse(host, "Wybierz co najmniej dwa regiony lub zamknięte krzywe.");
            } else {
                apply(host);
            }
        } else if (first_.empty()) {
            refuse(host, "Wybierz regiony lub zamknięte krzywe, od których chcesz odjąć inne.");
        } else if (second_.empty()) {
            host.prompt(std::format(
                "RÓŻNICA {} [Enter odejmuje]:",
                std::exchange(asked_, true) ? "Wśród wybranych nic nie da się odjąć. Wybierz inne regiony lub zamknięte krzywe"
                                            : "Wybierz regiony lub zamknięte krzywe do odjęcia (kliknij lub zaznacz oknem)"
            ));
            host.clearSelection();
        } else {
            apply(host);
        }
    }

    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return asked_ && !isFinished(); }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

private:
    [[nodiscard]] const char* name() const noexcept {
        return kind_ == ToolKind::UniteRegions ? "SUMA" : kind_ == ToolKind::SubtractRegions ? "RÓŻNICA" : "ILOCZYN";
    }

    void refuse(ToolHost& host, std::string_view why) {
        host.prompt(std::format("{} {}", name(), why));
        markFinished();
    }

    [[nodiscard]] static geo::Region joined(
        const model::Document& document, const std::vector<model::EntityId>& ids, geo::RegionOperation operation
    ) {
        geo::Region out = *model::asRegion(document.findEntity(ids.front())->geometry);
        for (std::size_t i = 1; i < ids.size(); ++i) {
            out = geo::combined(out.loops, model::asRegion(document.findEntity(ids[i])->geometry)->loops, operation);
        }
        return out;
    }

    void apply(ToolHost& host) {
        const auto& document = host.document();
        using enum geo::RegionOperation;
        auto result = joined(document, first_, kind_ == ToolKind::IntersectRegions ? Intersect : Union);
        if (kind_ == ToolKind::SubtractRegions) {
            result = geo::combined(result.loops, joined(document, second_, Union).loops, Subtract);
        }
        if (result.loops.empty()) {
            refuse(host, kind_ == ToolKind::IntersectRegions ? "Obszary nie mają części wspólnej; nic nie zmieniono."
                                                             : "Nic by nie zostało; nic nie zmieniono.");
            return;
        }
        // Looks like the first object and takes its place.
        const double area = result.area();
        std::vector<Spec> specs{Spec::like(*document.findEntity(first_.front()), std::move(result))};
        specs.front().keeps = first_.front();
        auto used = first_;
        used.insert(used.end(), second_.begin(), second_.end());
        host.clearSelection();
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::move(used), std::move(specs), name()));
        host.prompt(std::format("{} Pole wynikowego regionu: {}", name(), fixed(area, 4)));
        markFinished();
    }

    ToolKind kind_;
    std::vector<model::EntityId> first_{};
    std::vector<model::EntityId> second_{}; ///< taken away
    bool asked_{false}; ///< for what to take away
};

} // namespace

std::unique_ptr<Tool> makeRegionTool(ToolKind kind) {
    if (kind == ToolKind::MakeRegion) {
        return std::make_unique<MakeRegionTool>();
    }
    return std::make_unique<CombineRegionsTool>(kind);
}

} // namespace microcad::tools::detail
