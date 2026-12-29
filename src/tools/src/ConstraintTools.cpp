// GEOMCONSTRAINT, DIMCONSTRAINT, AUTOCONSTRAIN and DELCONSTRAINT: what holds
// between the objects of the drawing or of the block being edited, and the
// dimensions they fit themselves to.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Units.hpp>

#include <algorithm>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace pongocad::tools {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Tie = model::ConstraintKind;
using Measure = model::MeasureKind;
using Spot = model::ConstraintSpot;

constexpr double kDegree = std::numbers::pi / 180.0;

/// Whether a dimension can have the value; tells why not.
bool canBe(ToolHost& host, double value, bool isAngle) {
    if (value > geo::kDefaultEps && (!isAngle || value < 180.0)) {
        return true;
    }
    host.prompt(isAngle ? "DIMCONSTRAINT The angle has to be between 0 and 180 degrees:" : "DIMCONSTRAINT The value has to be greater than zero:");
    return false;
}

std::string trimmed(std::string_view line) {
    const auto first = line.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string{} : std::string{line.substr(first, line.find_last_not_of(" \t") - first + 1)};
}

/// A length or an angle in degrees as the drawing writes them.
std::optional<double> numberIn(const ToolHost& host, const std::string& typed, bool isAngle) {
    const auto& units = host.document().units();
    const auto number = isAngle ? model::parseSpan(units, typed) : model::parseLength(units, typed);
    return number ? std::optional{*number} : std::nullopt;
}

/// Picks points and lines of objects, and shows which one a click would take.
class PlaceTool : public Tool {
public:
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        for (const auto& place : places_) {
            show(out, document, place);
        }
        const model::Entity* best = nullptr;
        double least = pickReach();
        const geo::Vec2 reach{pickReach(), pickReach()};
        for (const auto* entity : isPicking() ? document.queryEntities({target - reach, target + reach}) : std::vector<const model::Entity*>{}) {
            if (const double away = entity->distanceToPoint(target); away <= least) {
                least = away;
                best = entity;
            }
        }
        if (best != nullptr) {
            for (const auto& place : wanted(*best, target)) {
                show(out, document, place);
            }
        }
        return out;
    }

protected:
    /// What a click there means; nothing when the object does not suit.
    [[nodiscard]] virtual std::vector<model::ConstraintPlace> wanted(const model::Entity& entity, const geo::Vec2& point) const = 0;
    [[nodiscard]] virtual bool isPicking() const noexcept = 0;

    [[nodiscard]] static std::vector<model::ConstraintPlace> listed(const std::optional<model::ConstraintPlace>& place) {
        return place ? std::vector{*place} : std::vector<model::ConstraintPlace>{};
    }
    /// Whether the click is at the point rather than elsewhere on its object.
    [[nodiscard]] bool isAt(const model::Entity& entity, const std::optional<model::ConstraintPlace>& place, const geo::Vec2& point) const {
        constexpr double kNear = 3.0;
        return place && model::pointAt(entity, *place)->distanceTo(point) <= std::max(pickReach() * kNear, geo::kDefaultEps);
    }
    [[nodiscard]] std::vector<model::ConstraintPlace> picked(ToolHost& host, const geo::Vec2& point, std::string_view command) const {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        if (entity == nullptr) {
            host.prompt(msg("{} No object was selected. Click directly on an object:", command));
            return {};
        }
        auto places = wanted(*entity, point);
        if (places.empty()) {
            host.prompt(msg("{} This object does not suit. Click another one:", command));
        }
        return places;
    }

    std::vector<model::ConstraintPlace> places_;

private:
    void show(ToolPreview& out, const model::Document& document, const model::ConstraintPlace& place) const {
        const auto* entity = document.findEntity(place.object);
        if (entity == nullptr) {
            return;
        }
        if (const auto point = model::pointAt(*entity, place)) {
            out.shapes.push_back({geo::Circle{*point, std::max(pickReach(), geo::kDefaultEps)}, PreviewStyle::Rubber});
        } else if (model::isLine(*entity, place)) {
            const auto from = model::pointAt(*entity, {place.object, place.part, Spot::Start});
            const auto to = model::pointAt(*entity, {place.object, place.part, Spot::End});
            out.shapes.push_back({geo::LineSegment{*from, *to}, PreviewStyle::Rubber});
        } else {
            out.shapes.push_back({entity->geometry, PreviewStyle::Rubber});
        }
    }
};

class ConstraintTool final : public PlaceTool {
public:
    explicit ConstraintTool(std::optional<Tie> what) : what_{what} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Constraint; }

    void start(ToolHost& host) override {
        if (what_) {
            ask(host);
        } else {
            host.prompt(
                "GEOMCONSTRAINT Choose what should always hold [Coincident (C)/coLlinear (L)/pArallel (A)/Perpendicular (P)/Horizontal (H)/Vertical (V)/Tangent (T)/coNcentric (N)/Equal (E)/Fixed (F)]:"
            );
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (!what_) {
            constexpr std::pair<std::string_view, Tie> kAll[] = {
                {"C", Tie::Coincident}, {"L", Tie::Collinear}, {"A", Tie::Parallel}, {"P", Tie::Perpendicular}, {"H", Tie::Horizontal},
                {"V", Tie::Vertical}, {"T", Tie::Tangent}, {"N", Tie::Concentric}, {"E", Tie::Equal}, {"F", Tie::Fixed}
            };
            const auto* it = std::ranges::find(kAll, keyword, &std::pair<std::string_view, Tie>::first);
            if (it == std::end(kAll)) {
                return false;
            }
            what_ = it->second;
        } else if (isLevel() && places_.empty() && keyword == "P") {
            byPoints_ = !byPoints_;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!what_) {
            start(host);
            return;
        }
        const auto more = picked(host, point, "GEOMCONSTRAINT");
        if (more.empty()) {
            return;
        }
        places_.push_back(more.front());
        const bool isOne = *what_ == Tie::Fixed || (isLevel() && !byPoints_);
        if (places_.size() < 2 && !isOne) {
            ask(host);
            return;
        }
        const model::BlockConstraint made{*what_, std::exchange(places_, {})};
        auto behavior = host.document().ties();
        const auto isSame = [&](const auto& other) { return other.kind == made.kind && std::ranges::is_permutation(other.places, made.places); };
        if (!model::canHold(made, model::lookupIn(host.document()))) {
            host.prompt("GEOMCONSTRAINT These two cannot be tied this way.");
        } else if (std::ranges::any_of(behavior.constraints, isSame)) {
            host.prompt("GEOMCONSTRAINT This constraint is there already.");
        } else {
            behavior.constraints.push_back(made);
            auto change = core::commands::tieBlock(host.document(), std::move(behavior), {}, {made.places.front().object}, "GEOMCONSTRAINT");
            if (change) {
                host.execute(std::move(*change));
            } else {
                host.prompt(msg("GEOMCONSTRAINT {}", Message::ofProgram(change.error())));
            }
        }
        ask(host);
    }

protected:
    [[nodiscard]] bool isPicking() const noexcept override { return what_.has_value(); }

    [[nodiscard]] std::vector<model::ConstraintPlace> wanted(const model::Entity& entity, const geo::Vec2& point) const override {
        const auto nearest = model::pointNear(entity, point);
        const auto curve = model::curveNear(entity, point);
        const bool line = curve && model::isLine(entity, *curve);
        switch (*what_) {
            case Tie::Fixed: return listed(nearest);
            case Tie::Coincident: return listed(!places_.empty() && curve && !isAt(entity, nearest, point) ? curve : nearest);
            case Tie::Horizontal:
            case Tie::Vertical: return byPoints_ ? listed(nearest) : line ? listed(curve) : listed({});
            case Tie::Collinear:
            case Tie::Parallel:
            case Tie::Perpendicular: return line ? listed(curve) : listed({});
            case Tie::Concentric: return curve && !line ? listed(curve) : listed({});
            case Tie::Tangent:
            case Tie::Equal: return listed(curve);
        }
        return {};
    }

private:
    [[nodiscard]] bool isLevel() const noexcept { return what_ == Tie::Horizontal || what_ == Tie::Vertical; }

    void ask(ToolHost& host) const {
        const bool second = !places_.empty();
        switch (*what_) {
            case Tie::Coincident:
                host.prompt(
                    second ? "GEOMCONSTRAINT Click the second object: near its end for this point, elsewhere for the whole line or circle:"
                           : "GEOMCONSTRAINT Click an object near the end or the centre that should lie on another one [Enter = done]:"
                );
                break;
            case Tie::Fixed: host.prompt("GEOMCONSTRAINT Click an object near the point that should stay in place [Enter = done]:"); break;
            case Tie::Horizontal:
            case Tie::Vertical:
                if (!byPoints_) {
                    host.prompt(
                        what_ == Tie::Horizontal ? "GEOMCONSTRAINT Click a line that should be horizontal or [two Points (P)] [Enter = done]:"
                                                 : "GEOMCONSTRAINT Click a line that should be vertical or [two Points (P)] [Enter = done]:"
                    );
                } else {
                    host.prompt(
                        second ? "GEOMCONSTRAINT Click an object near the second point:"
                               : "GEOMCONSTRAINT Click an object near the first point or [a line (P)] [Enter = done]:"
                    );
                }
                break;
            default:
                host.prompt(
                    second ? "GEOMCONSTRAINT Click the second object, which fits itself to the first:"
                           : "GEOMCONSTRAINT Click the first object, which stays as it is [Enter = done]:"
                );
                break;
        }
    }

    std::optional<Tie> what_;
    bool byPoints_{false};
};

class MeasureTool final : public PlaceTool {
public:
    explicit MeasureTool(std::optional<Measure> what) : what_{what.value_or(Measure::Distance)} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::DimensionalConstraint; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ != Stage::Places; }
    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return what_ == Measure::Angle ? NumberKind::Turn : NumberKind::Length;
    }

    void start(ToolHost& host) override { ask(host); }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        constexpr std::pair<std::string_view, Measure> kAll[] = {
            {"A", Measure::Distance}, {"H", Measure::Horizontal}, {"V", Measure::Vertical},
            {"N", Measure::Angle}, {"R", Measure::Radius}, {"D", Measure::Diameter}
        };
        const auto* it = std::ranges::find(kAll, keyword, &std::pair<std::string_view, Measure>::first);
        if (stage_ != Stage::Places || !places_.empty() || it == std::end(kAll)) {
            return false;
        }
        what_ = it->second;
        ask(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ != Stage::Places) {
            return;
        }
        for (const auto& place : picked(host, point, "DIMCONSTRAINT")) {
            places_.push_back(place);
        }
        const bool isOne = what_ == Measure::Radius || what_ == Measure::Diameter;
        if (places_.empty() || (places_.size() < 2 && !isOne)) {
            if (!places_.empty()) {
                ask(host);
            }
            return;
        }
        made_ = {};
        made_.kind = what_ == Measure::Angle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
        made_.measure = model::BlockMeasure{what_, std::exchange(places_, {})};
        const auto find = model::lookupIn(host.document());
        model::BlockBehavior alone;
        alone.parameters = {made_};
        if (!model::canMeasure(*made_.measure, find)) {
            host.prompt("DIMCONSTRAINT There is nothing to measure between these two.");
            ask(host);
            return;
        }
        model::measureAll(alone, find);
        made_ = alone.parameters.front();
        value_ = made_.drawnValue().x;
        if (value_ <= geo::kDefaultEps) {
            host.prompt("DIMCONSTRAINT There is nothing to measure between these two.");
            ask(host);
            return;
        }
        if (!changed(host, value_ * 1.01) && !changed(host, value_ * 0.99)) {
            host.prompt("DIMCONSTRAINT This dimension already follows from the other ones.");
            ask(host);
            return;
        }
        stage_ = Stage::Value;
        askForValue(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ != Stage::Value) {
            return false;
        }
        const bool isAngle = what_ == Measure::Angle;
        if (!canBe(host, value, isAngle)) {
            return true;
        }
        const double wanted = isAngle ? value * kDegree : value;
        if (auto change = changed(host, wanted); !change) {
            host.prompt(msg("DIMCONSTRAINT {}", Message::ofProgram(change.error())));
            askForValue(host);
            return true;
        }
        value_ = wanted;
        askForName(host);
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        const auto typed = trimmed(line);
        if (stage_ == Stage::Value) {
            onValue(host, typed);
            return;
        }
        auto name = typed.empty() ? freeName(host) : typed;
        if (host.document().ties().has(name)) {
            host.prompt(msg("DIMCONSTRAINT “{}” is used already. Type another name:", name));
            return;
        }
        made_.name = std::move(name);
        if (auto change = changed(host, value_)) {
            host.execute(std::move(*change));
            host.prompt(
                host.document().blockBehavior() != nullptr
                    ? msg("DIMCONSTRAINT Dimension “{}” added: inserts of the block can have values of their own.", made_.name)
                    : msg("DIMCONSTRAINT Dimension “{}” added. Double-click it to change its value.", made_.name)
            );
        } else {
            host.prompt(msg("DIMCONSTRAINT {}", Message::ofProgram(change.error())));
        }
        markFinished();
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Value) {
            askForName(host);
        } else if (stage_ == Stage::Name) {
            onText(host, {});
        } else {
            Tool::finish(host);
        }
    }

protected:
    [[nodiscard]] bool isPicking() const noexcept override { return stage_ == Stage::Places; }

    [[nodiscard]] std::vector<model::ConstraintPlace> wanted(const model::Entity& entity, const geo::Vec2& point) const override {
        const auto nearest = model::pointNear(entity, point);
        const auto curve = model::curveNear(entity, point);
        const bool line = curve && model::isLine(entity, *curve);
        switch (what_) {
            case Measure::Radius:
            case Measure::Diameter: return curve && !line ? listed(curve) : listed({});
            case Measure::Angle: return line ? listed(curve) : listed({});
            case Measure::Distance:
            case Measure::Horizontal:
            case Measure::Vertical: break;
        }
        // Who clicks a line in its middle for the first time means all of it.
        const bool middle = places_.empty() && nearest && nearest->spot == Spot::Middle;
        if (!line || (!middle && isAt(entity, nearest, point))) {
            return listed(nearest);
        }
        if (places_.empty()) { // the whole line
            return {{entity.id, curve->part, Spot::Start}, {entity.id, curve->part, Spot::End}};
        }
        return listed(what_ == Measure::Distance ? curve : nearest);
    }

private:
    enum class Stage { Places, Value, Name };

    /// A number as it is written in the drawing, or a formula.
    void onValue(ToolHost& host, const std::string& typed) {
        const auto number = numberIn(host, typed, what_ == Measure::Angle);
        if (typed.empty()) {
            askForName(host);
        } else if (number) {
            (void)onNumber(host, *number, {});
        } else {
            made_.formula = typed;
            if (auto change = changed(host, value_)) {
                askForName(host);
            } else {
                made_.formula.clear();
                host.prompt(msg("DIMCONSTRAINT {}", Message::ofProgram(change.error())));
                askForValue(host);
            }
        }
    }

    /// The change that adds the dimension at that value.
    [[nodiscard]] std::expected<std::unique_ptr<core::commands::Command>, std::string> changed(const ToolHost& host, double value) const {
        auto behavior = host.document().ties();
        behavior.parameters.push_back(made_);
        std::vector<model::BlockValue> values;
        for (const auto& p : behavior.parameters) {
            values.push_back(p.drawnValue());
        }
        values.back().x = value;
        return core::commands::tieBlock(host.document(), std::move(behavior), std::move(values), {}, "DIMCONSTRAINT");
    }

    [[nodiscard]] std::string freeName(const ToolHost& host) const {
        for (std::size_t i = 1;; ++i) {
            auto name = (what_ == Measure::Angle        ? msg("Angle {}", i)
                         : what_ == Measure::Radius     ? msg("Radius {}", i)
                         : what_ == Measure::Diameter   ? msg("Diameter {}", i)
                         : what_ == Measure::Horizontal ? msg("Width {}", i)
                         : what_ == Measure::Vertical   ? msg("Height {}", i)
                                                        : msg("Length {}", i))
                            .shown();
            if (!host.document().ties().has(name)) {
                return name;
            }
        }
    }

    void ask(ToolHost& host) const {
        if (!places_.empty()) {
            host.prompt(
                what_ == Measure::Angle      ? "DIMCONSTRAINT Click the second line:"
                : what_ == Measure::Distance ? "DIMCONSTRAINT Click an object near the second point, or a line to measure the distance from it:"
                                             : "DIMCONSTRAINT Click an object near the second point:"
            );
            return;
        }
        switch (what_) {
            case Measure::Angle: host.prompt("DIMCONSTRAINT Click the first line of the angle:"); break;
            case Measure::Radius:
            case Measure::Diameter: host.prompt("DIMCONSTRAINT Click a circle or an arc:"); break;
            case Measure::Distance:
            case Measure::Horizontal:
            case Measure::Vertical:
                host.prompt(
                    "DIMCONSTRAINT Click a line, or an object near the first point, or [Aligned (A)/Horizontal (H)/Vertical (V)/aNgle (N)/Radius (R)/Diameter (D)]:"
                );
                break;
        }
    }

    void askForValue(ToolHost& host) const {
        host.prompt(msg("DIMCONSTRAINT Type the value or a formula, e.g. Width / 10 <{:.6g}>:", what_ == Measure::Angle ? value_ / kDegree : value_));
    }

    void askForName(ToolHost& host) {
        stage_ = Stage::Name;
        host.prompt(msg("DIMCONSTRAINT Type the name of the dimension <{}>:", freeName(host)));
    }

    Measure what_;
    Stage stage_{Stage::Places};
    model::BlockParameter made_{};
    double value_{0.0};
};

/// Gives a dimension that is there another value or formula.
class MeasureValueTool final : public Tool {
public:
    explicit MeasureValueTool(std::string name) : name_{std::move(name)} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::DimensionalConstraint; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    [[nodiscard]] bool wantsText() const noexcept override { return true; }
    [[nodiscard]] NumberKind numberKind() const noexcept override { return isAngle_ ? NumberKind::Turn : NumberKind::Length; }
    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

    void start(ToolHost& host) override {
        const auto& all = host.document().ties().parameters;
        const auto it = std::ranges::find(all, name_, &model::BlockParameter::name);
        if (it == all.end() || !it->measure) {
            markFinished();
            return;
        }
        isAngle_ = it->kind == model::BlockParameterKind::Turn;
        const double value = it->drawnValue().x;
        now_ = it->formula.empty() ? std::format("{:.6g}", isAngle_ ? value / kDegree : value) : it->formula;
        ask(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (canBe(host, value, isAngle_)) {
            change(host, {}, isAngle_ ? value * kDegree : value);
        }
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        const auto typed = trimmed(line);
        if (typed.empty()) {
            markFinished();
        } else if (const auto number = numberIn(host, typed, isAngle_)) {
            (void)onNumber(host, *number, {});
        } else {
            change(host, typed, std::nullopt);
        }
    }

private:
    void ask(ToolHost& host) const { host.prompt(msg("DIMCONSTRAINT Type a new value or a formula of “{}” <{}>:", name_, now_)); }

    void change(ToolHost& host, std::string formula, std::optional<double> value) {
        auto behavior = host.document().ties();
        std::vector<model::BlockValue> values;
        for (auto& p : behavior.parameters) {
            values.push_back(p.drawnValue());
            if (p.name == name_) {
                p.formula = formula;
                values.back().x = value.value_or(values.back().x);
            }
        }
        if (auto made = core::commands::tieBlock(host.document(), std::move(behavior), std::move(values), {}, "DIMCONSTRAINT")) {
            host.execute(std::move(*made));
            markFinished();
        } else {
            host.prompt(msg("DIMCONSTRAINT {}", Message::ofProgram(made.error())));
            ask(host);
        }
    }

    std::string name_;
    std::string now_{};
    bool isAngle_{false};
};

/// AUTOCONSTRAIN and DELCONSTRAINT.
class SelectedTiesTool final : public Tool {
public:
    explicit SelectedTiesTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

    void start(ToolHost& host) override {
        const bool adds = kind_ == ToolKind::AutoConstrain;
        const std::string_view command = adds ? "AUTOCONSTRAIN" : "DELCONSTRAINT";
        markFinished();
        auto behavior = host.document().ties();
        std::size_t count = 0;
        if (adds) {
            std::vector<model::Entity> entities;
            for (const auto id : host.selection()) {
                entities.push_back(*host.document().findEntity(id));
            }
            const auto found = model::constraintsFound(entities, behavior.constraints);
            count = found.size();
            behavior.constraints.insert(behavior.constraints.end(), found.begin(), found.end());
        } else {
            const auto isSelected = [&](const auto& places) {
                return std::ranges::any_of(places, [&](const auto& place) { return std::ranges::contains(host.selection(), place.object); });
            };
            count += std::erase_if(behavior.constraints, [&](const auto& c) { return isSelected(c.places); });
            count += model::removeParameters(behavior, [&](const auto& p) { return p.measure && isSelected(p.measure->places); });
        }
        if (count == 0) {
            host.prompt(
                adds ? "AUTOCONSTRAIN Nothing new was found: no joined ends, level lines or right angles without a constraint."
                     : "DELCONSTRAINT The selected objects have no constraints."
            );
            return;
        }
        host.execute(core::commands::changeBlock(host.document(), {}, std::move(behavior), std::string{command}));
        host.prompt(adds ? msg("AUTOCONSTRAIN Constraints added: {}.", count) : msg("DELCONSTRAINT Constraints and dimensions removed: {}.", count));
    }

private:
    ToolKind kind_;
};

} // namespace

std::unique_ptr<Tool> makeConstraintTool(std::optional<Tie> what) {
    return std::make_unique<ConstraintTool>(what);
}

std::unique_ptr<Tool> makeMeasureTool(std::optional<Measure> what) {
    return std::make_unique<MeasureTool>(what);
}

std::unique_ptr<Tool> makeMeasureValueTool(std::string name) {
    return std::make_unique<MeasureValueTool>(std::move(name));
}

namespace detail {

std::unique_ptr<Tool> makeSelectedTiesTool(ToolKind kind) {
    return std::make_unique<SelectedTiesTool>(kind);
}

} // namespace detail

} // namespace pongocad::tools
