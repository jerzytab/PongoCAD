// SETBYLAYER, SCALETEXT, JUSTIFYTEXT and MLEADERALIGN: they begin with
// selected objects and change those they are for.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Leader.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

template <typename Kind>
const Kind* find(const ToolHost& host, model::EntityId id) {
    const auto* entity = host.document().findEntity(id);
    return entity != nullptr ? std::get_if<Kind>(&entity->geometry) : nullptr;
}

template <typename Kind>
std::vector<model::EntityId> selected(const ToolHost& host) {
    std::vector<model::EntityId> out;
    std::ranges::copy_if(host.selection(), std::back_inserter(out), [&](auto id) { return find<Kind>(host, id) != nullptr; });
    return out;
}

/// `change` gets a copy of each object.
void changeAll(ToolHost& host, std::span<const model::EntityId> ids, const char* name, const auto& change) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        if (const auto* entity = host.document().findEntity(id)) {
            before.push_back(*entity);
            change(after.emplace_back(*entity));
        }
    }
    if (!after.empty()) {
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), name));
    }
}

class SelectedObjectsTool : public Tool {
public:
    [[nodiscard]] bool requiresSelection() const noexcept final { return true; }
    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

protected:
    void end(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }

    std::vector<model::EntityId> ids_;
};

class SetByLayerTool final : public SelectedObjectsTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::SetByLayer; }

    void start(ToolHost& host) override {
        ids_.assign(host.selection().begin(), host.selection().end());
        changeAll(host, ids_, "SETBYLAYER", [](model::Entity& entity) {
            entity.color = model::ColorRgb::fromByLayer();
            entity.linetype = model::LinetypeId::byLayer();
            entity.lineweight = model::Lineweight::byLayer();
        });
        host.prompt(msg("SETBYLAYER Objects changed: {}", ids_.size()));
        host.clearSelection();
        end(host);
    }
};

class ScaleTextTool final : public SelectedObjectsTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ScaleText; }

    void start(ToolHost& host) override {
        ids_ = selected<geo::Text>(host);
        host.clearSelection();
        if (ids_.empty()) {
            host.prompt("SCALETEXT There are no texts among the selected objects.");
            markFinished();
            return;
        }
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "M") {
            doing_ = Doing::Match;
        } else if (keyword == "F") {
            doing_ = Doing::Factor;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (doing_ == Doing::Match) {
            return false;
        }
        if (value <= geo::kDefaultEps) {
            host.prompt("SCALETEXT It has to be above zero.");
            ask(host);
            return true;
        }
        resize(host, value);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto id = doing_ == Doing::Match ? host.pickEntity(point) : std::nullopt;
        const auto* text = id ? find<geo::Text>(host, *id) : nullptr;
        if (text == nullptr) {
            ask(host);
            return;
        }
        const double height = text->height;
        doing_ = Doing::Height;
        resize(host, height);
    }

private:
    enum class Doing { Height, Factor, Match };

    void resize(ToolHost& host, double value) {
        changeAll(host, ids_, "SCALETEXT", [&](model::Entity& entity) {
            const auto& text = std::get<geo::Text>(entity.geometry);
            const double factor = doing_ == Doing::Factor ? value : value / text.height;
            entity.geometry = model::scaleGeometry(entity.geometry, text.position, factor);
        });
        end(host);
    }

    void ask(ToolHost& host) const {
        switch (doing_) {
            case Doing::Height: {
                const auto* first = find<geo::Text>(host, ids_.front());
                host.prompt(msg(
                    "SCALETEXT Enter the new height or [Match a text (M)/Factor (F)] (it is {}):",
                    shownLength(host.document(), first != nullptr ? first->height : 0.0)
                ));
                break;
            }
            case Doing::Factor: host.prompt("SCALETEXT Enter how many times larger, e.g. 2 or 0.5:"); break;
            case Doing::Match: host.prompt("SCALETEXT Click a text with the right height:"); break;
        }
    }

    Doing doing_{Doing::Height};
};

struct Justification {
    std::string_view keyword;
    geo::TextAlignH h;
    geo::TextAlignV v;
};

constexpr std::array kJustifications{
    Justification{"L", geo::TextAlignH::Left, geo::TextAlignV::Baseline},
    Justification{"C", geo::TextAlignH::Center, geo::TextAlignV::Baseline},
    Justification{"R", geo::TextAlignH::Right, geo::TextAlignV::Baseline},
    Justification{"TL", geo::TextAlignH::Left, geo::TextAlignV::Top},
    Justification{"TC", geo::TextAlignH::Center, geo::TextAlignV::Top},
    Justification{"TR", geo::TextAlignH::Right, geo::TextAlignV::Top},
    Justification{"ML", geo::TextAlignH::Left, geo::TextAlignV::Middle},
    Justification{"MC", geo::TextAlignH::Center, geo::TextAlignV::Middle},
    Justification{"MR", geo::TextAlignH::Right, geo::TextAlignV::Middle},
    Justification{"BL", geo::TextAlignH::Left, geo::TextAlignV::Bottom},
    Justification{"BC", geo::TextAlignH::Center, geo::TextAlignV::Bottom},
    Justification{"BR", geo::TextAlignH::Right, geo::TextAlignV::Bottom},
};

/// Another point of the text becomes the one it hangs on; the letters stay.
class JustifyTextTool final : public SelectedObjectsTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::JustifyText; }

    void start(ToolHost& host) override {
        ids_ = selected<geo::Text>(host);
        host.clearSelection();
        if (ids_.empty()) {
            host.prompt("JUSTIFYTEXT There are no texts among the selected objects.");
            markFinished();
            return;
        }
        host.prompt(
            "JUSTIFYTEXT Choose the point the text hangs on [Left (L)/Center (C)/Right (R)/Top left (TL)/Top center (TC)/Top right (TR)/Middle left (ML)/Middle center (MC)/Middle right (MR)/Bottom left (BL)/Bottom center (BC)/Bottom right (BR)]:"
        );
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto* chosen = std::ranges::find(kJustifications, keyword, &Justification::keyword);
        if (chosen == kJustifications.end()) {
            return false;
        }
        changeAll(host, ids_, "JUSTIFYTEXT", [&](model::Entity& entity) {
            auto& text = std::get<geo::Text>(entity.geometry);
            const auto before = text.frameCenter();
            text.alignH = chosen->h;
            text.alignV = chosen->v;
            text.position += before - text.frameCenter();
        });
        end(host);
        return true;
    }
};

/// Puts the ends of leaders, where the texts are, on one line.
class AlignLeadersTool final : public SelectedObjectsTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::AlignLeaders; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return base_.has_value(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return base_; }

    void start(ToolHost& host) override {
        ids_ = selected<geo::Leader>(host);
        host.clearSelection();
        if (ids_.empty()) {
            host.prompt("MLEADERALIGN There are no leaders among the selected objects.");
            markFinished();
            return;
        }
        host.prompt("MLEADERALIGN Select the leader that stays in place:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!base_) {
            const auto id = host.pickEntity(point);
            const auto* leader = id ? find<geo::Leader>(host, *id) : nullptr;
            if (leader == nullptr || leader->points.empty()) {
                host.prompt("MLEADERALIGN This is not a leader. Select the one that stays in place:");
                return;
            }
            base_ = leader->points.back();
            host.prompt("MLEADERALIGN Specify the direction of the line of texts:");
            return;
        }
        if (geo::areClose(*base_, point)) {
            return;
        }
        changeAll(host, ids_, "MLEADERALIGN", [&](model::Entity& entity) {
            entity.geometry = aligned(std::get<geo::Leader>(entity.geometry), point);
        });
        end(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!base_ || geo::areClose(*base_, target)) {
            return out;
        }
        addGuide(out, *base_, target);
        for (const auto id : ids_ | std::views::take(kMaxGhosts)) {
            const auto* entity = document.findEntity(id);
            if (const auto* leader = entity != nullptr ? std::get_if<geo::Leader>(&entity->geometry) : nullptr) {
                out.shapes.push_back({aligned(*leader, target), PreviewStyle::Ghost});
            }
        }
        return out;
    }

private:
    [[nodiscard]] geo::Leader aligned(const geo::Leader& leader, const geo::Vec2& target) const {
        if (leader.points.size() < 2) {
            return leader;
        }
        const auto along = (target - *base_).normalized();
        const auto& end = leader.points.back();
        return leader.withGripMoved(leader.points.size() - 1, *base_ + along * (end - *base_).dot(along));
    }

    std::optional<geo::Vec2> base_;
};

} // namespace

std::unique_ptr<Tool> makeSelectedObjectsTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::SetByLayer: return std::make_unique<SetByLayerTool>();
        case ToolKind::ScaleText: return std::make_unique<ScaleTextTool>();
        case ToolKind::JustifyText: return std::make_unique<JustifyTextTool>();
        default: return std::make_unique<AlignLeadersTool>();
    }
}

} // namespace microcad::tools::detail
