// BPARAMETER and BACTION: what each insert of a block can have of its own, made
// while the block is edited.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/BlockParameters.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Kind = model::BlockParameterKind;
using Action = model::BlockActionKind;

/// "Length 1", or the first number that is free.
std::string freeName(const model::BlockBehavior& behavior, Kind kind) {
    for (std::size_t i = 1;; ++i) {
        auto name = (kind == Kind::Length ? msg("Length {}", i)
                     : kind == Kind::Turn ? msg("Turn {}", i)
                     : kind == Kind::Flip ? msg("Flip {}", i)
                                          : msg("Move {}", i))
                        .shown();
        if (!behavior.has(name)) {
            return name;
        }
    }
}

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view{} : text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

/// Whether what is off in the looks `offIn` is drawn in the block editor now.
bool isSeen(const model::Document& document, std::uint32_t offIn) {
    return document.othersShown() || (offIn & document.shownLook()) == 0;
}

/// Whether an action of that kind would change any object.
bool takesAny(const model::Document& document, const geo::BoundingBox& frame, Action action) {
    return std::ranges::any_of(document.queryEntities(frame), [&](const auto* e) {
        return action == Action::Stretch ? model::stretchGeometry(e->geometry, frame, {}).has_value()
                                         : model::isGeometryInsideWindow(e->geometry, frame);
    });
}

/// BPARAMETER: one or two points, what it takes, then the name.
class BlockParameterTool final : public Tool {
public:
    /// nullopt: the alignment of the block, which has no name.
    explicit BlockParameterTool(std::optional<Kind> what) : what_{what.value_or(Kind::Turn)}, aligns_{!what} {}

    [[nodiscard]] ToolKind kind() const noexcept override {
        if (aligns_) {
            return ToolKind::BlockAlign;
        }
        switch (what_) {
            case Kind::Turn: return ToolKind::BlockTurn;
            case Kind::Flip: return ToolKind::BlockFlip;
            case Kind::Place: return ToolKind::BlockPlace;
            case Kind::Length: break;
        }
        return ToolKind::BlockLength;
    }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Start || stage_ == Stage::End; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Name; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return stage_ == Stage::End ? lastPoint() : std::nullopt;
    }
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return stage_ == Stage::End; }

    void start(ToolHost& host) override {
        if (host.document().blockBehavior() == nullptr) {
            host.prompt("BPARAMETER Works while a block is edited: open one with BEDIT.");
            markFinished();
            return;
        }
        if (aligns_) {
            host.prompt("BPARAMETER Specify the point of the block that gets onto the line:");
            return;
        }
        switch (what_) {
            case Kind::Length:
                host.prompt("BPARAMETER Specify the point the length starts from or [Turn (T)/Flip (F)/Move (M)/aLign (L)]:");
                break;
            case Kind::Turn: host.prompt("BPARAMETER Specify the centre of the turn:"); break;
            case Kind::Flip: host.prompt("BPARAMETER Specify the first point of the mirror axis:"); break;
            case Kind::Place: host.prompt("BPARAMETER Specify the point to pull the objects by:"); break;
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Start || what_ != Kind::Length) {
            return false;
        }
        if (keyword == "T") {
            what_ = Kind::Turn;
        } else if (keyword == "F") {
            what_ = Kind::Flip;
        } else if (keyword == "M") {
            what_ = Kind::Place;
        } else if (keyword == "L") {
            what_ = Kind::Turn;
            aligns_ = true;
        } else {
            return false;
        }
        start(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Start:
                points_.push_back(point);
                if (what_ == Kind::Place) {
                    points_.push_back(point);
                    askForFrame(host);
                } else {
                    stage_ = Stage::End;
                    askForEnd(host);
                }
                break;
            case Stage::End:
                if (geo::areClose(points_[0], point)) {
                    host.prompt("BPARAMETER The points must be different.");
                    askForEnd(host);
                    return;
                }
                points_.push_back(point);
                if (aligns_) {
                    addAlignment(host);
                } else if (what_ == Kind::Length) {
                    askForName(host);
                } else {
                    askForFrame(host);
                }
                break;
            case Stage::FirstCorner:
                corner_ = point;
                stage_ = Stage::SecondCorner;
                host.prompt("BPARAMETER Specify the opposite corner:");
                break;
            case Stage::SecondCorner:
                frame_ = geo::BoundingBox::fromTwoPoints(corner_, point);
                if (!takesAny(host.document(), frame_, Action::Move)) {
                    host.prompt("BPARAMETER There is no whole object in the frame.");
                    askForFrame(host);
                    return;
                }
                askForName(host);
                break;
            case Stage::Name:
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ != Stage::End || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_[0], cursor, value));
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        auto behavior = *host.document().blockBehavior();
        const auto typed = trimmed(line);
        std::string name = typed.empty() ? freeName(behavior, what_) : std::string{typed};
        if (behavior.has(name)) {
            host.prompt(msg("BPARAMETER There already is “{}”.", name));
            askForName(host);
            return;
        }
        model::BlockParameter parameter{name, points_[0], points_[1]};
        parameter.kind = what_;
        if (what_ != Kind::Length) {
            parameter.actions.push_back({frame_, 1.0, false, Action::Move});
        }
        behavior.parameters.push_back(std::move(parameter));
        host.execute(std::make_unique<core::commands::SetBlockBehaviorCommand>(std::move(behavior), "BPARAMETER"));
        host.prompt(
            what_ == Kind::Length ? msg("BPARAMETER “{}” added. Choose with BACTION what it stretches.", name)
                                  : msg("BPARAMETER “{}” added.", name)
        );
        markFinished();
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Name) {
            onText(host, {});
        } else if (stage_ == Stage::FirstCorner) {
            frame_ = model::BlockAction::everything();
            askForName(host);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            const auto end = points_.size() > 1 ? points_[1] : target;
            out.shapes.push_back({geo::LineSegment{points_[0], end}, PreviewStyle::Rubber});
            if (points_.size() == 1) {
                addPolarFields(out, document, points_[0], target);
            }
        }
        if (stage_ == Stage::SecondCorner) {
            addFrame(out, geo::BoundingBox::fromTwoPoints(corner_, target));
        }
        return out;
    }

private:
    enum class Stage { Start, End, FirstCorner, SecondCorner, Name };

    void addAlignment(ToolHost& host) {
        auto behavior = *host.document().blockBehavior();
        behavior.alignment = model::BlockAlignment{points_[0], (points_[1] - points_[0]).normalized()};
        host.execute(std::make_unique<core::commands::SetBlockBehaviorCommand>(std::move(behavior), "BPARAMETER"));
        host.prompt("BPARAMETER Inserts of the block will turn to the line they are put on.");
        markFinished();
    }

    void askForEnd(ToolHost& host) const {
        host.prompt(
            aligns_ ? "BPARAMETER Specify the direction that will run along the line:"
            : what_ == Kind::Length ? "BPARAMETER Specify the end that will be pulled:"
            : what_ == Kind::Turn ? "BPARAMETER Specify the point it will be turned by:"
                                  : "BPARAMETER Specify the second point of the mirror axis:"
        );
    }
    void askForFrame(ToolHost& host) {
        stage_ = Stage::FirstCorner;
        host.prompt("BPARAMETER Specify the first corner of a frame around the objects it takes [Enter = the whole block]:");
    }
    void askForName(ToolHost& host) {
        stage_ = Stage::Name;
        host.prompt(msg("BPARAMETER Specify the name <{}>:", freeName(*host.document().blockBehavior(), what_)));
    }

    Kind what_;
    bool aligns_;
    Stage stage_{Stage::Start};
    geo::Vec2 corner_{};
    geo::BoundingBox frame_{model::BlockAction::everything()};
};

/// BACTION: the parameter, a frame around what it changes, and how much.
class BlockActionTool final : public Tool {
public:
    explicit BlockActionTool(Action what) : what_{what} {}

    [[nodiscard]] ToolKind kind() const noexcept override {
        switch (what_) {
            case Action::Stretch: break;
            case Action::Move: return ToolKind::BlockMove;
            case Action::Array: return ToolKind::BlockArray;
            case Action::Scale: return ToolKind::BlockScale;
        }
        return ToolKind::BlockStretch;
    }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Base; }

    void start(ToolHost& host) override {
        const auto* behavior = host.document().blockBehavior();
        if (behavior == nullptr) {
            host.prompt("BACTION Works while a block is edited: open one with BEDIT.");
            markFinished();
        } else if (behavior->parameters.empty()) {
            host.prompt("BACTION The block has no parameter yet: add one with BPARAMETER.");
            markFinished();
        } else if (behavior->parameters.size() == 1) {
            choose(host, 0);
        } else {
            host.prompt("BACTION Click the parameter that causes the change:");
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::FirstCorner || parameter(host.document()).kind != Kind::Length) {
            return false;
        }
        if (keyword == "S") {
            what_ = Action::Stretch;
        } else if (keyword == "M") {
            what_ = Action::Move;
        } else if (keyword == "A") {
            what_ = Action::Array;
        } else if (keyword == "C") {
            what_ = Action::Scale;
        } else {
            return false;
        }
        askForFrame(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Parameter:
                choose(host, nearest(host.document(), point));
                break;
            case Stage::FirstCorner:
                points_.push_back(point);
                stage_ = Stage::SecondCorner;
                host.prompt("BACTION Specify the opposite corner:");
                break;
            case Stage::SecondCorner:
                frame_ = geo::BoundingBox::fromTwoPoints(points_.front(), point);
                if (!takesAny(host.document(), frame_, what_)) {
                    points_.clear();
                    host.prompt(
                        what_ == Action::Stretch ? "BACTION There is no point of an object in the frame."
                                                 : "BACTION There is no whole object in the frame."
                    );
                    askForFrame(host);
                    return;
                }
                if (parameter(host.document()).kind != Kind::Length) {
                    add(host, 1.0);
                } else if (what_ == Action::Scale) {
                    stage_ = Stage::Base;
                    host.prompt("BACTION Specify the point that stays in place [Enter = the start of the length]:");
                } else if (what_ == Action::Array) {
                    stage_ = Stage::Amount;
                    host.prompt(msg("BACTION Specify the distance between the copies <{}>:", shownLength(host.document(), parameter(host.document()).drawn())));
                } else {
                    stage_ = Stage::Amount;
                    host.prompt("BACTION Specify the share of the change they move by, 0.5 keeps the middle <1>:");
                }
                break;
            case Stage::Base:
                base_ = point;
                add(host, 1.0);
                break;
            case Stage::Amount:
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ != Stage::Amount) {
            return false;
        }
        if (what_ == Action::Array ? value <= geo::kDefaultEps : geo::isZero(value)) {
            host.prompt(what_ == Action::Array ? "BACTION The distance has to be greater than zero:" : "BACTION The share cannot be zero:");
            return true;
        }
        add(host, value);
        return true;
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override { return NumberKind::Length; }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Base) {
            add(host, 1.0);
        } else if (stage_ == Stage::Amount) {
            add(host, what_ == Action::Array ? parameter(host.document()).drawn() : 1.0);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* behavior = document.blockBehavior();
        if (behavior == nullptr || behavior->parameters.empty()) {
            return out;
        }
        const auto& all = behavior->parameters;
        const auto at = stage_ == Stage::Parameter ? nearest(document, target) : at_;
        if (at < all.size()) {
            out.shapes.push_back({geo::LineSegment{all[at].start, all[at].end}, PreviewStyle::Rubber});
        }
        if (stage_ == Stage::SecondCorner) {
            addFrame(out, geo::BoundingBox::fromTwoPoints(points_.front(), target));
        } else if (stage_ == Stage::Amount || stage_ == Stage::Base) {
            addFrame(out, frame_);
        }
        return out;
    }

private:
    enum class Stage { Parameter, FirstCorner, SecondCorner, Base, Amount };

    static std::size_t nearest(const model::Document& document, const geo::Vec2& point) {
        const auto& all = document.blockBehavior()->parameters;
        std::size_t best = 0;
        double distance = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (!isSeen(document, all[i].offIn)) {
                continue;
            }
            const double d = geo::LineSegment{all[i].start, all[i].end}.distanceToPoint(point);
            if (d < distance) {
                distance = d;
                best = i;
            }
        }
        return best;
    }

    /// The chosen one; an empty one when it was undone meanwhile.
    [[nodiscard]] const model::BlockParameter& parameter(const model::Document& document) const {
        static const model::BlockParameter kNone;
        const auto* behavior = document.blockBehavior();
        return behavior != nullptr && at_ < behavior->parameters.size() ? behavior->parameters[at_] : kNone;
    }

    void choose(ToolHost& host, std::size_t at) {
        at_ = at;
        const auto kind = parameter(host.document()).kind;
        if (kind == Kind::Turn || kind == Kind::Flip || (kind == Kind::Place && (what_ == Action::Array || what_ == Action::Scale))) {
            what_ = Action::Move;
        }
        askForFrame(host);
    }

    void askForFrame(ToolHost& host) {
        stage_ = Stage::FirstCorner;
        const auto& chosen = parameter(host.document());
        if (chosen.kind != Kind::Length) {
            host.prompt(msg("BACTION “{}”: specify the first corner of a frame around the objects it takes:", chosen.name));
        } else if (what_ == Action::Stretch) {
            host.prompt(msg(
                "BACTION “{}”: specify the first corner of a frame around the points that move or [Move (M)/Array (A)/sCale (C)] whole objects:",
                chosen.name
            ));
        } else if (what_ == Action::Move) {
            host.prompt(msg(
                "BACTION “{}”: specify the first corner of a frame around the objects that move or [Stretch (S)/Array (A)/sCale (C)]:", chosen.name
            ));
        } else if (what_ == Action::Scale) {
            host.prompt(msg(
                "BACTION “{}”: specify the first corner of a frame around the objects that grow or [Stretch (S)/Move (M)/Array (A)]:", chosen.name
            ));
        } else {
            host.prompt(msg(
                "BACTION “{}”: specify the first corner of a frame around the objects to repeat or [Stretch (S)/Move (M)/sCale (C)]:", chosen.name
            ));
        }
    }

    void add(ToolHost& host, double amount) {
        auto behavior = *host.document().blockBehavior();
        if (at_ >= behavior.parameters.size()) { // undone meanwhile
            Tool::finish(host);
            return;
        }
        auto& chosen = behavior.parameters[at_];
        const bool array = what_ == Action::Array;
        chosen.actions.push_back({frame_, array ? 1.0 : amount, false, what_, array ? amount : 0.0});
        chosen.actions.back().base = base_;
        chosen.settle();
        const auto name = chosen.name;
        host.execute(std::make_unique<core::commands::SetBlockBehaviorCommand>(std::move(behavior), "BACTION"));
        host.prompt(msg("BACTION What is in the frame changes with “{}”.", name));
        markFinished();
    }

    Action what_;
    Stage stage_{Stage::Parameter};
    std::size_t at_{0};
    geo::BoundingBox frame_{};
    std::optional<geo::Vec2> base_; ///< of a scale
};

/// BLISTGRIP: a list, unless there is just one, and the new place of its grip.
class BlockListGripTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::BlockListGrip; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return chosen_.has_value(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return chosen_ ? lastPoint() : std::nullopt; }
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return chosen_.has_value(); }

    void start(ToolHost& host) override {
        const auto* behavior = host.document().blockBehavior();
        const auto lists = behavior != nullptr ? listsOf(host.document()) : std::vector<List>{};
        if (lists.empty()) {
            host.prompt(
                behavior == nullptr ? "BLISTGRIP Works while a block is edited: open one with BEDIT."
                                    : "BLISTGRIP The block shows no list: add one with BLOOKUPTABLE or BVSTATE."
            );
            markFinished();
        } else if (lists.size() == 1) {
            choose(host, lists.front());
        } else {
            host.prompt("BLISTGRIP Click the grip of the list:");
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (host.document().blockBehavior() == nullptr) {
            Tool::finish(host);
            return;
        }
        if (!chosen_) {
            const auto lists = listsOf(host.document());
            if (lists.empty()) { // undone meanwhile
                Tool::finish(host);
                return;
            }
            choose(host, *std::ranges::min_element(lists, {}, [&](const List& list) { return list.position.distanceTo(point); }));
            return;
        }
        auto behavior = *host.document().blockBehavior();
        const auto choice = std::ranges::find(behavior.choices, *chosen_, &model::BlockChoice::name);
        if (choice != behavior.choices.end()) {
            choice->position = point;
        } else if (!behavior.looks.empty() && behavior.looks.name == *chosen_) {
            behavior.looks.position = point;
        } else { // undone meanwhile
            Tool::finish(host);
            return;
        }
        host.execute(std::make_unique<core::commands::SetBlockBehaviorCommand>(std::move(behavior), "BLISTGRIP"));
        host.prompt(msg("BLISTGRIP The grip of “{}” has a new place.", *chosen_));
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (chosen_) {
            out.shapes.push_back({geo::LineSegment{points_.front(), target}, PreviewStyle::Rubber});
        }
        return out;
    }

private:
    struct List {
        std::string name;
        geo::Vec2 position;
    };

    static std::vector<List> listsOf(const model::Document& document) {
        const auto& behavior = *document.blockBehavior();
        std::vector<List> out;
        for (const auto& choice : behavior.choices) {
            if (isSeen(document, choice.offIn)) {
                out.push_back({choice.name, choice.position});
            }
        }
        if (!behavior.looks.empty()) {
            out.push_back({behavior.looks.name, behavior.looks.position});
        }
        return out;
    }

    void choose(ToolHost& host, const List& list) {
        chosen_ = list.name;
        points_.push_back(list.position);
        host.prompt(msg("BLISTGRIP “{}”: specify the new place of the grip:", list.name));
    }

    std::optional<std::string> chosen_;
};

} // namespace

std::unique_ptr<Tool> makeBlockParameterTool(std::optional<Kind> kind) {
    return std::make_unique<BlockParameterTool>(kind);
}

std::unique_ptr<Tool> makeBlockActionTool(Action kind) {
    return std::make_unique<BlockActionTool>(kind);
}

std::unique_ptr<Tool> makeBlockListGripTool() {
    return std::make_unique<BlockListGripTool>();
}

} // namespace microcad::tools::detail
