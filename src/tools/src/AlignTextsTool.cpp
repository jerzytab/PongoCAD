// TEXTALIGN: puts texts on one line, also with equal gaps between them.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// A text seen along the line: its place and how far its frame goes from there.
struct Item {
    model::EntityId id{};
    geo::Vec2 position{};
    double along{0.0};
    double before{0.0};
    double after{0.0};
};

std::vector<Item> itemsAlong(const model::Document& document, std::span<const model::EntityId> ids, const geo::Vec2& from, const geo::Vec2& direction) {
    std::vector<Item> out;
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        const auto* text = entity != nullptr ? std::get_if<geo::Text>(&entity->geometry) : nullptr;
        if (text == nullptr) {
            continue;
        }
        Item item{id, text->position, (text->position - from).dot(direction)};
        for (const auto& corner : text->corners()) {
            const double at = (corner - text->position).dot(direction);
            item.before = std::min(item.before, at);
            item.after = std::max(item.after, at);
        }
        out.push_back(item);
    }
    std::ranges::stable_sort(out, {}, &Item::along);
    return out;
}

class AlignTextsTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::AlignTexts; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return step_ == Step::From || step_ == Step::To; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return step_ == Step::To ? std::optional{from_} : std::nullopt;
    }

    void start(ToolHost& host) override {
        spacing_ = host.settings().textSpacing;
        gap_ = host.settings().textGap;
        for (const auto id : host.selection()) {
            if (isText(host.document(), id)) {
                texts_.push_back(id);
            }
        }
        if (texts_.empty()) {
            host.prompt("TEXTALIGN There are no texts among the selected objects.");
            markFinished();
            return;
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (step_) {
            case Step::Base: pickBase(host, point); break;
            case Step::From:
                setFrom(point);
                step_ = Step::To;
                ask(host);
                break;
            case Step::To: align(host, point); break;
            case Step::Gap: ask(host); break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (step_ != Step::Gap || value < 0.0) {
            return false;
        }
        host.settings().textGap = gap_ = value;
        step_ = Step::To;
        ask(host);
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (step_ == Step::Base && keyword == "P") {
            step_ = Step::From;
        } else if (step_ == Step::To && keyword == "K") {
            spacing_ = TextSpacing::Kept;
        } else if (step_ == Step::To && keyword == "E") {
            spacing_ = TextSpacing::Equal;
        } else if (step_ == Step::To && keyword == "G") {
            spacing_ = TextSpacing::Gap;
            step_ = Step::Gap;
        } else {
            return false;
        }
        host.settings().textSpacing = spacing_;
        ask(host);
        return true;
    }

    /// Enter keeps the gap used last.
    void finish(ToolHost& host) override {
        if (step_ == Step::Gap) {
            step_ = Step::To;
            ask(host);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (step_ != Step::To) {
            return out;
        }
        addGuide(out, from_, target);
        const auto moves = movesTowards(document, target);
        addChanged(out, document, texts_, [&](const model::Entity& entity) {
            const auto move = moves.find(entity.id);
            return model::translateGeometry(entity.geometry, move != moves.end() ? move->second : geo::Vec2{});
        });
        return out;
    }

private:
    enum class Step { Base, From, To, Gap };

    static bool isText(const model::Document& document, model::EntityId id) {
        const auto* entity = document.findEntity(id);
        return entity != nullptr && std::holds_alternative<geo::Text>(entity->geometry);
    }

    void setFrom(const geo::Vec2& point) {
        from_ = point;
        points_ = {point}; // for typed distances
    }

    void pickBase(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        if (id && isText(host.document(), *id)) {
            base_ = id;
            if (!std::ranges::contains(texts_, *id)) {
                texts_.push_back(*id);
            }
            setFrom(std::get<geo::Text>(host.document().findEntity(*id)->geometry).position);
            step_ = Step::To;
        }
        ask(host);
    }

    /// How far each text goes. Empty when there is no direction yet.
    [[nodiscard]] std::map<model::EntityId, geo::Vec2> movesTowards(const model::Document& document, const geo::Vec2& to) const {
        std::map<model::EntityId, geo::Vec2> out;
        if (geo::areClose(from_, to)) {
            return out;
        }
        const auto direction = (to - from_).normalized();
        auto items = itemsAlong(document, texts_, from_, direction);
        if (spacing_ == TextSpacing::Equal) {
            spreadEvenly(items, from_.distanceTo(to));
        } else if (spacing_ == TextSpacing::Gap) {
            stack(items);
        }
        for (const auto& item : items) {
            out[item.id] = from_ + direction * item.along - item.position;
        }
        return out;
    }

    /// The first text at the first point, the last one at the second.
    void spreadEvenly(std::vector<Item>& items, double length) const {
        if (const auto base = std::ranges::find(items, base_, [](const Item& i) { return std::optional{i.id}; }); base != items.end()) {
            std::rotate(items.begin(), base, base + 1);
        }
        items.front().along = 0.0;
        if (items.size() < 2) {
            return;
        }
        items.back().along = length;
        double room = length + items.back().before - items.front().after;
        for (std::size_t i = 1; i + 1 < items.size(); ++i) {
            room -= items[i].after - items[i].before;
        }
        const double gap = room / static_cast<double>(items.size() - 1);
        for (std::size_t i = 1; i + 1 < items.size(); ++i) {
            items[i].along = items[i - 1].along + items[i - 1].after + gap - items[i].before;
        }
    }

    /// Both ways from the text pointed at, or on from the first point.
    void stack(std::vector<Item>& items) const {
        const auto base = std::ranges::find(items, base_, [](const Item& i) { return std::optional{i.id}; });
        const auto fixed = base != items.end() ? static_cast<std::size_t>(base - items.begin()) : std::size_t{0};
        items[fixed].along = 0.0;
        for (std::size_t i = fixed + 1; i < items.size(); ++i) {
            items[i].along = items[i - 1].along + items[i - 1].after + gap_ - items[i].before;
        }
        for (std::size_t i = fixed; i-- > 0;) {
            items[i].along = items[i + 1].along + items[i + 1].before - gap_ - items[i].after;
        }
    }

    void align(ToolHost& host, const geo::Vec2& to) {
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto& [id, move] : movesTowards(host.document(), to)) {
            before.push_back(*host.document().findEntity(id));
            after.push_back(before.back());
            after.back().geometry = model::translateGeometry(after.back().geometry, move);
        }
        if (after.empty()) {
            ask(host);
            return;
        }
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "TEXTALIGN"));
        host.prompt("Command:");
        markFinished();
    }

    void ask(ToolHost& host) const {
        switch (step_) {
            case Step::Base: host.prompt("TEXTALIGN Select the text to align to or [Points (P)]:"); break;
            case Step::From: host.prompt("TEXTALIGN Specify the first point of the line:"); break;
            case Step::Gap:
                host.prompt(msg("TEXTALIGN Specify the gap between texts <{}>:", Message::verbatim(shownLength(host.document(), gap_))));
                break;
            case Step::To: askDirection(host); break;
        }
    }

    void askDirection(ToolHost& host) const {
        switch (spacing_) {
            case TextSpacing::Kept:
                host.prompt("TEXTALIGN Only onto the line. Specify its second point or [Equal gaps (E)/Set the gap (G)]:");
                break;
            case TextSpacing::Equal:
                host.prompt("TEXTALIGN Equal gaps between both ends. Specify the second point or [Keep places (K)/Set the gap (G)]:");
                break;
            case TextSpacing::Gap:
                host.prompt(msg(
                    "TEXTALIGN Gap: {}. Specify the second point or [Keep places (K)/Equal gaps (E)/Set the gap (G)]:",
                    Message::verbatim(shownLength(host.document(), gap_))
                ));
                break;
        }
    }

    Step step_{Step::Base};
    TextSpacing spacing_{TextSpacing::Kept};
    double gap_{0.0};
    std::vector<model::EntityId> texts_;
    std::optional<model::EntityId> base_; ///< stays in place
    geo::Vec2 from_{};
};

} // namespace

std::unique_ptr<Tool> makeAlignTextsTool() {
    return std::make_unique<AlignTextsTool>();
}

} // namespace pongocad::tools::detail
