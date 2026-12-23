#include <microcad/core/model/BlockParameters.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

namespace microcad::core::model {

namespace {

using geometry::Vec2;
using Kind = BlockParameterKind;

constexpr double kFullTurn = 2.0 * std::numbers::pi;

Vec2 along(const BlockParameter& length) noexcept {
    return (length.end - length.start).normalized();
}

/// The angle nearest to `middle` that points the same way.
double near(double angle, double middle) noexcept {
    return angle - kFullTurn * std::round((angle - middle) / kFullTurn);
}

double allowedLength(const BlockParameter& p, double wanted) noexcept {
    const double own = p.drawn();
    if (!std::isfinite(wanted) || wanted <= geometry::kDefaultEps) {
        wanted = 0.0; // the least there is
    }
    if (!p.sizes.empty()) {
        double best = own;
        for (const double size : p.sizes) {
            if (size > geometry::kDefaultEps && std::abs(size - wanted) < std::abs(best - wanted)) {
                best = size;
            }
        }
        return best;
    }
    const double low = std::max(p.least, 0.0);
    const double high = p.most > 0.0 ? std::max(p.most, low) : 1e12;
    if (p.step <= geometry::kDefaultEps) {
        const double result = std::clamp(wanted, low, high);
        return result > geometry::kDefaultEps ? result : own;
    }
    // Whole steps from the length drawn, within the limits.
    constexpr double kSlack = 1e-9;
    const double first = std::ceil((std::max(low, p.step * kSlack) - own) / p.step - kSlack);
    const double last = std::floor((high - own) / p.step + kSlack);
    if (first > last) {
        return own;
    }
    const double result = own + std::clamp(std::round((wanted - own) / p.step), first, last) * p.step;
    return result > geometry::kDefaultEps ? result : own;
}

double allowedAngle(const BlockParameter& p, double wanted) noexcept {
    if (!std::isfinite(wanted)) {
        return 0.0;
    }
    if (!p.sizes.empty()) {
        double best = 0.0;
        for (const double size : p.sizes) {
            if (std::abs(near(wanted - size, 0.0)) < std::abs(near(wanted - best, 0.0))) {
                best = size;
            }
        }
        return near(best, std::numbers::pi);
    }
    const bool limited = p.most > p.least;
    double angle = near(wanted, limited ? (p.least + p.most) / 2.0 : 0.0);
    if (limited) {
        angle = std::clamp(angle, p.least, p.most);
    }
    if (p.step > geometry::kDefaultEps) {
        constexpr double kSlack = 1e-9;
        double steps = std::round(angle / p.step);
        if (limited) {
            const double first = std::ceil(p.least / p.step - kSlack);
            const double last = std::floor(p.most / p.step + kSlack);
            steps = first <= last ? std::clamp(steps, first, last) : 0.0;
        }
        angle = steps * p.step;
    }
    if (!limited) { // from 0 up to a full turn
        angle = std::fmod(angle, kFullTurn);
        angle = angle < -geometry::kDefaultEps ? angle + kFullTurn : angle;
        if (angle > kFullTurn - geometry::kDefaultEps) {
            angle = 0.0;
        }
    }
    return std::abs(angle) < 1e-12 ? 0.0 : angle;
}

/// Where a part of the block is taken: a turn or a mirroring, and a shift.
struct Carry {
    Vec2 x{1.0, 0.0};
    Vec2 y{0.0, 1.0};
    Vec2 shift{};

    [[nodiscard]] Vec2 direction(const Vec2& v) const noexcept { return x * v.x + y * v.y; }
    [[nodiscard]] Vec2 operator()(const Vec2& p) const noexcept { return direction(p) + shift; }
    /// Lengths are kept, so the transposed matrix goes back.
    [[nodiscard]] Vec2 back(const Vec2& p) const noexcept {
        const auto v = p - shift;
        return {v.dot(x), v.dot(y)};
    }
    /// This one and then `next`.
    [[nodiscard]] Carry then(const Carry& next) const noexcept { return {next.direction(x), next.direction(y), next(shift)}; }

    static Carry turn(const Vec2& centre, double angle) noexcept {
        const auto a = geometry::Angle::fromRadians(angle);
        Carry out{Vec2{1.0, 0.0}.rotated(a), Vec2{0.0, 1.0}.rotated(a), {}};
        out.shift = centre - out.direction(centre);
        return out;
    }
    static Carry flip(const Vec2& a, const Vec2& b) noexcept {
        const auto axis = (b - a).normalized();
        const auto mirrored = [&](const Vec2& v) { return axis * (2.0 * v.dot(axis)) - v; };
        Carry out{mirrored({1.0, 0.0}), mirrored({0.0, 1.0}), {}};
        out.shift = a - out.direction(a);
        return out;
    }
};

bool isActive(const BlockParameter& p, const BlockValue& value) noexcept {
    return !(value == p.drawnValue());
}

/// How far an action of a length or a place takes things.
Vec2 deltaOf(const BlockParameter& p, const BlockAction& action, const BlockValue& value) noexcept {
    const auto change = p.kind == Kind::Place ? Vec2{value.x, value.y}
        : action.atStart                      ? p.startAt(value.x) - p.start
                                              : p.endAt(value.x) - p.end;
    return (action.angle != 0.0 ? change.rotated(geometry::Angle::fromRadians(action.angle)) : change) * action.factor;
}

/// How a scale changes things: `from` gets to `to`, distances from it grow.
struct Growth {
    Vec2 from{};
    Vec2 to{};
    double factor{1.0};

    [[nodiscard]] Vec2 operator()(const Vec2& p) const noexcept { return to + (p - from) * factor; }
};

Growth growthOf(const BlockParameter& p, const BlockAction& action, const BlockValue& value) noexcept {
    const double drawn = p.drawn();
    const double factor = drawn > geometry::kDefaultEps ? value.x / drawn : 1.0;
    return action.base ? Growth{*action.base, *action.base, factor} : Growth{p.start, p.startAt(value.x), factor};
}

bool movesThings(const BlockParameter& p) noexcept {
    return p.kind == Kind::Length || p.kind == Kind::Place;
}

/// Where the parameters and the lists are taken by the others: whatever lies
/// in their frames goes along, just like the objects.
struct Carries {
    std::vector<Carry> parameters;
    std::vector<Carry> choices;
    Carry looks;
    Carry alignment;
    /// The ends of turns and mirror axes at the time each has its effect;
    /// a later one takes them further.
    std::vector<std::pair<Vec2, Vec2>> pivots;
};

Carries carriesOf(const BlockBehavior& behavior, const std::vector<BlockValue>& values) {
    const auto& all = behavior.parameters;
    Carries out{std::vector<Carry>(all.size()), std::vector<Carry>(behavior.choices.size()), {}, {}, std::vector<std::pair<Vec2, Vec2>>(all.size())};
    const auto pass = [&](std::size_t from, const auto& effect) {
        const auto taken = [&](const BlockAction& action, const auto&... points) { return (action.frame.contains(points) && ...); };
        for (const auto& action : all[from].actions) {
            if (action.kind == BlockActionKind::Array) {
                continue;
            }
            for (std::size_t i = 0; i < all.size(); ++i) {
                const auto& other = all[i];
                if (i != from && (other.kind == Kind::Place ? taken(action, other.start) : taken(action, other.start, other.end))) {
                    out.parameters[i] = out.parameters[i].then(effect(action, other.start));
                }
            }
            for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
                if (taken(action, behavior.choices[i].position)) {
                    out.choices[i] = out.choices[i].then(effect(action, behavior.choices[i].position));
                }
            }
            if (taken(action, behavior.looks.position)) {
                out.looks = out.looks.then(effect(action, behavior.looks.position));
            }
            if (behavior.alignment && taken(action, behavior.alignment->point)) {
                out.alignment = out.alignment.then(effect(action, behavior.alignment->point));
            }
        }
    };
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (movesThings(all[i]) && isActive(all[i], values[i])) {
            pass(i, [&](const BlockAction& action, const Vec2& at) {
                // Only the place of a parameter is scaled, its own length is not.
                const bool scales = action.kind == BlockActionKind::Scale;
                return Carry{{1.0, 0.0}, {0.0, 1.0}, scales ? growthOf(all[i], action, values[i])(at) - at : deltaOf(all[i], action, values[i])};
            });
        }
    }
    for (const auto kind : {Kind::Turn, Kind::Flip}) {
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (all[i].kind == kind && isActive(all[i], values[i])) {
                const auto start = out.parameters[i](all[i].start);
                const auto end = out.parameters[i](all[i].end);
                const auto carry = kind == Kind::Turn ? Carry::turn(start, values[i].x) : Carry::flip(start, end);
                out.pivots[i] = {start, end};
                pass(i, [&](const BlockAction&, const Vec2&) { return carry; });
            }
        }
    }
    return out;
}

/// The objects one object becomes.
class Worker {
public:
    Worker(const BlockBehavior& behavior, const std::vector<BlockValue>& values)
        : all_{behavior.parameters}, values_{values}, carries_{carriesOf(behavior, values)} {}

    [[nodiscard]] std::vector<Entity> operator()(const Entity& drawn) const {
        std::vector<StretchMove> stretches;
        std::vector<Growth> growths;
        Vec2 moved{};
        std::size_t copies = 1;
        Vec2 spacing{};
        const auto box = drawn.boundingBox();
        const auto takes = [&](const BlockAction& action) {
            return isGeometryInsideWindow(drawn.geometry, action.frame) && !action.spares(box);
        };
        for (std::size_t i = 0; i < all_.size(); ++i) {
            if (!movesThings(all_[i]) || !isActive(all_[i], values_[i])) {
                continue;
            }
            // The arc of a door ends where the frame is stretched, but it only grows.
            const bool grows = std::ranges::any_of(all_[i].actions, [&](const auto& a) { return a.kind == BlockActionKind::Scale && takes(a); });
            for (const auto& action : all_[i].actions) {
                if (action.kind == BlockActionKind::Stretch) {
                    if (!grows && !action.spares(box)) {
                        stretches.push_back({action.frame, deltaOf(all_[i], action, values_[i])});
                    }
                } else if (!takes(action)) {
                    continue;
                } else if (action.kind == BlockActionKind::Move) {
                    moved += deltaOf(all_[i], action, values_[i]);
                } else if (action.kind == BlockActionKind::Scale) {
                    if (all_[i].kind == Kind::Length) {
                        growths.push_back(growthOf(all_[i], action, values_[i]));
                    }
                } else if (all_[i].kind == Kind::Length && action.spacing > geometry::kDefaultEps) {
                    constexpr double kMostCopies = 10'000.0;
                    copies = static_cast<std::size_t>(std::clamp(std::floor(values_[i].x / action.spacing + 1e-9), 1.0, kMostCopies));
                    spacing = along(all_[i]) * action.spacing;
                }
            }
        }
        auto first = drawn;
        if (auto stretched = stretchGeometry(first.geometry, std::span<const StretchMove>{stretches})) {
            first.geometry = std::move(*stretched);
        }
        for (const auto& growth : growths) {
            first.geometry = translateGeometry(scaleGeometry(first.geometry, growth.from, growth.factor), growth.to - growth.from);
        }
        if (!geometry::areClose(moved, {})) {
            first.geometry = translateGeometry(first.geometry, moved);
        }
        std::vector<Entity> out(copies, first);
        for (std::size_t i = 1; i < copies; ++i) {
            out[i].geometry = translateGeometry(first.geometry, spacing * static_cast<double>(i));
        }
        for (const auto kind : {Kind::Turn, Kind::Flip}) {
            for (std::size_t i = 0; i < all_.size(); ++i) {
                if (all_[i].kind != kind || !isActive(all_[i], values_[i]) || std::ranges::none_of(all_[i].actions, takes)) {
                    continue;
                }
                const auto& [start, end] = carries_.pivots[i];
                for (auto& entity : out) {
                    entity.geometry = kind == Kind::Turn
                        ? rotateGeometry(entity.geometry, start, geometry::Angle::fromRadians(values_[i].x))
                        : mirrorGeometry(entity.geometry, start, end);
                }
            }
        }
        return out;
    }

private:
    const std::vector<BlockParameter>& all_;
    const std::vector<BlockValue>& values_;
    Carries carries_;
};

} // namespace

geometry::BoundingBox BlockAction::everything() noexcept {
    constexpr double kFar = std::numeric_limits<double>::infinity();
    return {{-kFar, -kFar}, {kFar, kFar}};
}

bool BlockAction::takesEverything() const noexcept {
    return std::isinf(frame.min.x) && frame.min.x < 0.0;
}

bool BlockAction::spares(const geometry::BoundingBox& box) const noexcept {
    constexpr double kSame = 1e-6;
    return std::ranges::any_of(spared, [&](const auto& own) {
        return own.min.distanceTo(box.min) < kSame && own.max.distanceTo(box.max) < kSame;
    });
}

BlockValue BlockParameter::drawnValue() const noexcept {
    return {kind == BlockParameterKind::Length ? drawn() : 0.0, 0.0};
}

double BlockParameter::allowed(double wanted) const noexcept {
    return kind == BlockParameterKind::Turn ? allowedAngle(*this, wanted) : allowedLength(*this, wanted);
}

BlockValue BlockParameter::allowed(const BlockValue& wanted) const noexcept {
    switch (kind) {
        case BlockParameterKind::Length:
        case BlockParameterKind::Turn: return {allowed(wanted.x), 0.0};
        case BlockParameterKind::Flip: return {wanted.x != 0.0 ? 1.0 : 0.0, 0.0};
        case BlockParameterKind::Place: break;
    }
    return std::isfinite(wanted.x) && std::isfinite(wanted.y) ? wanted : BlockValue{};
}

Vec2 BlockParameter::startAt(double length) const noexcept {
    return bothWays ? start - along(*this) * ((length - drawn()) / 2.0) : start;
}

Vec2 BlockParameter::endAt(double length) const noexcept {
    return end + along(*this) * ((length - drawn()) / (bothWays ? 2.0 : 1.0));
}

void BlockParameter::settle() noexcept {
    for (auto& action : actions) {
        const auto middle = action.takesEverything() ? end : action.frame.center();
        action.atStart = kind == BlockParameterKind::Length && bothWays && middle.distanceTo(start) < middle.distanceTo(end);
    }
}

bool BlockBehavior::has(std::string_view name) const noexcept {
    return std::ranges::contains(parameters, name, &BlockParameter::name) || std::ranges::contains(choices, name, &BlockChoice::name)
        || (!looks.empty() && looks.name == name);
}

std::uint32_t BlockLooks::bits() const noexcept {
    std::uint32_t out = 0;
    for (const auto& look : all) {
        out |= look.bit;
    }
    return out;
}

std::uint32_t BlockLooks::freeBit() const noexcept {
    const auto taken = ~bits();
    return taken & (~taken + 1U); // the lowest one
}

void BlockBehavior::tidy() {
    for (auto& choice : choices) {
        for (std::size_t i = choice.parameters.size(); i-- > 0;) {
            const auto it = std::ranges::find(parameters, choice.parameters[i], &BlockParameter::name);
            if (it != parameters.end() && it->kind == BlockParameterKind::Length) {
                continue;
            }
            const auto place = static_cast<std::ptrdiff_t>(i);
            choice.parameters.erase(choice.parameters.begin() + place);
            for (auto& row : choice.rows) {
                if (i < row.values.size()) {
                    row.values.erase(row.values.begin() + place);
                }
            }
        }
        std::erase_if(choice.rows, [&](const auto& row) { return row.values.size() != choice.parameters.size(); });
    }
    std::erase_if(choices, [](const BlockChoice& choice) { return choice.parameters.empty() || choice.rows.empty(); });
}

BlockBehavior BlockBehavior::workingIn(std::uint32_t look) const {
    auto out = *this;
    for (auto& parameter : out.parameters) {
        std::erase_if(parameter.actions, [&](const BlockAction& action) { return ((parameter.offIn | action.offIn) & look) != 0; });
    }
    return out;
}

void BlockBehavior::changeLooks(std::uint32_t kept, std::uint32_t added, std::uint32_t like) noexcept {
    const auto change = [&](std::uint32_t& off) { off = (off & kept) | ((off & like) != 0 ? added : 0U); };
    for (auto& parameter : parameters) {
        change(parameter.offIn);
        for (auto& action : parameter.actions) {
            change(action.offIn);
        }
    }
    for (auto& choice : choices) {
        change(choice.offIn);
    }
    if (alignment) {
        change(alignment->offIn);
    }
}

std::uint32_t lookBit(const BlockDefinition& block) noexcept {
    const auto& all = block.traits.behavior.looks.all;
    return block.look < all.size() ? all[block.look].bit : 0U;
}

BlockPtr definitionOf(const BlockPtr& block) {
    return block && block->original ? block->original : block;
}

BlockValue parameterValue(const BlockDefinition& block, std::size_t at) noexcept {
    const auto& known = block.traits.behavior.parameters;
    return at < block.values.size() ? block.values[at] : at < known.size() ? known[at].drawnValue() : BlockValue{};
}

double lengthOf(const BlockDefinition& block, std::size_t at) noexcept {
    return parameterValue(block, at).x;
}

std::vector<BlockValue> parameterValues(const BlockDefinition& block) {
    std::vector<BlockValue> out;
    for (std::size_t i = 0; i < block.traits.behavior.parameters.size(); ++i) {
        out.push_back(parameterValue(block, i));
    }
    return out;
}

namespace {

BlockPtr variantOf(const BlockPtr& block, std::vector<BlockValue> values, std::size_t look) {
    const auto definition = definitionOf(block);
    if (!definition) {
        return definition;
    }
    const auto& behavior = definition->traits.behavior;
    const auto& known = behavior.parameters;
    look = look < behavior.looks.all.size() ? look : 0;
    bool changed = look != 0;
    for (std::size_t i = 0; i < known.size(); ++i) {
        const auto own = known[i].drawnValue();
        if (i >= values.size()) {
            values.push_back(own);
        }
        values[i] = known[i].allowed(values[i]);
        if (geometry::isZero(values[i].x - own.x) && geometry::isZero(values[i].y - own.y)) {
            values[i] = own;
        } else {
            changed = true;
        }
    }
    values.resize(known.size());
    if (!changed) {
        return definition;
    }
    if (definition != block && block->values == values && block->look == look) {
        return block;
    }
    std::vector<Entity> entities;
    const auto bit = behavior.looks.empty() ? 0U : behavior.looks.all[look].bit;
    const auto working = behavior.workingIn(bit);
    const Worker work{working, values};
    for (const auto& entity : definition->entities) {
        if ((entity.hiddenIn & bit) == 0) {
            auto seen = entity;
            seen.hiddenIn = 0;
            std::ranges::move(work(seen), std::back_inserter(entities));
        }
    }
    auto made = std::make_shared<BlockDefinition>(*makeBlock(definition->name, definition->base, std::move(entities), definition->traits));
    made->original = definition;
    made->values = std::move(values);
    made->look = look;
    return made;
}

} // namespace

BlockPtr withValues(const BlockPtr& block, std::vector<BlockValue> values) {
    return variantOf(block, std::move(values), block ? block->look : 0);
}

BlockPtr withLook(const BlockPtr& block, std::size_t look) {
    return variantOf(block, block ? parameterValues(*block) : std::vector<BlockValue>{}, look);
}

BlockPtr withLengths(const BlockPtr& block, const std::vector<double>& lengths) {
    const auto definition = definitionOf(block);
    if (!definition) {
        return definition;
    }
    std::vector<BlockValue> values;
    for (std::size_t i = 0; i < definition->traits.behavior.parameters.size(); ++i) {
        const auto own = definition->traits.behavior.parameters[i].drawnValue();
        values.push_back(i < lengths.size() && lengths[i] > 0.0 ? BlockValue{lengths[i], 0.0} : own);
    }
    return withValues(block, std::move(values));
}

BlockPtr withValuesOf(const BlockPtr& block, const BlockDefinition& before) {
    if (!block || !before.original) {
        return block;
    }
    const auto definition = definitionOf(block);
    std::vector<BlockValue> values;
    for (const auto& parameter : definition->traits.behavior.parameters) {
        const auto& names = before.traits.behavior.parameters;
        const auto same = std::ranges::find(names, parameter.name, &BlockParameter::name);
        const auto at = static_cast<std::size_t>(same - names.begin());
        // Those left as drawn take the new drawing.
        const bool own = same != names.end() && same->kind == parameter.kind && isActive(*same, parameterValue(before, at));
        values.push_back(own ? parameterValue(before, at) : parameter.drawnValue());
    }
    const auto& looks = definition->traits.behavior.looks.all;
    const auto& known = before.traits.behavior.looks.all;
    const auto look = before.look < known.size() ? std::ranges::find(looks, known[before.look].name, &BlockLooks::Look::name) : looks.end();
    // The first look is that of the drawing, whichever it is.
    return variantOf(definition, std::move(values), look != looks.end() && before.look != 0 ? static_cast<std::size_t>(look - looks.begin()) : 0);
}

std::optional<std::size_t> chosenRow(const BlockDefinition& block, const BlockChoice& choice) noexcept {
    const auto& known = block.traits.behavior.parameters;
    for (std::size_t r = 0; r < choice.rows.size(); ++r) {
        bool same = !choice.parameters.empty();
        for (std::size_t i = 0; same && i < choice.parameters.size(); ++i) {
            const auto it = std::ranges::find(known, choice.parameters[i], &BlockParameter::name);
            same = it != known.end() && i < choice.rows[r].values.size()
                && std::abs(lengthOf(block, static_cast<std::size_t>(it - known.begin())) - choice.rows[r].values[i]) < 1e-6;
        }
        if (same) {
            return r;
        }
    }
    return std::nullopt;
}

BlockPtr withRow(const BlockPtr& block, const BlockChoice& choice, std::size_t row) {
    if (!block || row >= choice.rows.size()) {
        return block;
    }
    auto values = parameterValues(*block);
    const auto& known = block->traits.behavior.parameters;
    for (std::size_t i = 0; i < choice.parameters.size() && i < choice.rows[row].values.size(); ++i) {
        const auto it = std::ranges::find(known, choice.parameters[i], &BlockParameter::name);
        if (it != known.end()) {
            values[static_cast<std::size_t>(it - known.begin())] = {choice.rows[row].values[i], 0.0};
        }
    }
    return withValues(block, std::move(values));
}

std::vector<ShownParameter> shownParameters(const BlockBehavior& behavior, const std::vector<BlockValue>& values) {
    const auto carries = carriesOf(behavior, values);
    std::vector<ShownParameter> out;
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        const auto& carry = carries.parameters[i];
        const auto& value = values[i];
        switch (p.kind) {
            case Kind::Length: out.push_back({carry(p.startAt(value.x)), carry(p.endAt(value.x))}); break;
            case Kind::Turn:
                out.push_back({carry(p.start), carry(p.start + (p.end - p.start).rotated(geometry::Angle::fromRadians(value.x)))});
                break;
            case Kind::Flip: out.push_back({carry(p.start), carry(p.end), value.x != 0.0}); break;
            case Kind::Place: {
                const auto now = carry(p.start + Vec2{value.x, value.y});
                out.push_back({now, now});
                break;
            }
        }
    }
    return out;
}

std::optional<std::vector<BlockValue>> valuesShownAs(const BlockBehavior& behavior, const std::vector<ShownParameter>& shown) {
    const auto& all = behavior.parameters;
    if (shown.size() != all.size()) {
        return std::nullopt;
    }
    std::vector<BlockValue> values;
    for (std::size_t i = 0; i < all.size(); ++i) {
        values.push_back(all[i].drawnValue());
        if (all[i].kind == Kind::Length) {
            const double length = shown[i].start.distanceTo(shown[i].end);
            values[i].x = geometry::isZero(length - values[i].x) ? values[i].x : length;
        } else if (all[i].kind == Kind::Flip) {
            values[i].x = shown[i].flipped ? 1.0 : 0.0;
        }
    }
    // The rest is seen through what takes it along, one after another.
    for (const auto kind : {Kind::Turn, Kind::Place}) {
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (all[i].kind != kind) {
                continue;
            }
            const auto carry = carriesOf(behavior, values).parameters[i];
            if (kind == Kind::Place) {
                const auto by = carry.back(shown[i].start) - all[i].start;
                values[i] = geometry::areClose(by, {}) ? BlockValue{} : BlockValue{by.x, by.y};
            } else {
                const auto arm = carry.back(shown[i].end) - carry.back(shown[i].start);
                const double angle = all[i].allowed((arm.angle() - (all[i].end - all[i].start).angle()).radians());
                values[i].x = geometry::isZero(near(angle, 0.0)) ? 0.0 : angle;
            }
        }
    }
    const auto check = shownParameters(behavior, values);
    for (std::size_t i = 0; i < all.size(); ++i) {
        const double slack = 1e-6 * std::max(1.0, all[i].drawn());
        if (check[i].start.distanceTo(shown[i].start) > slack || check[i].end.distanceTo(shown[i].end) > slack) {
            return std::nullopt;
        }
    }
    return values;
}

std::vector<BlockGrip> blockGrips(const Insert& insert) {
    std::vector<BlockGrip> out;
    if (!insert.block || insert.block->traits.behavior.empty()) {
        return out;
    }
    const auto look = lookBit(*insert.block);
    const auto behavior = insert.block->traits.behavior.workingIn(look);
    const auto values = parameterValues(*insert.block);
    const auto carries = carriesOf(behavior, values);
    const auto add = [&](BlockGrip::Kind kind, std::size_t at, bool atStart, const Carry& carry, const Vec2& position, const Vec2& towards) {
        const auto place = insert.toDrawing(carry(position));
        out.push_back({kind, at, atStart, place, (insert.toDrawing(carry(position + towards)) - place).normalized()});
    };
    // Of grips in one place the last is taken, and the block moves by its position too.
    if (const auto& line = behavior.alignment; line && (line->offIn & look) == 0) {
        add(BlockGrip::Kind::Align, 0, false, carries.alignment, line->point, line->direction);
    }
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        const auto& carry = carries.parameters[i];
        if ((p.offIn & look) != 0) {
            continue;
        }
        switch (p.kind) {
            case Kind::Length:
                add(BlockGrip::Kind::Length, i, false, carry, p.endAt(values[i].x), along(p));
                if (p.bothWays) {
                    add(BlockGrip::Kind::Length, i, true, carry, p.startAt(values[i].x), along(p) * -1.0);
                }
                break;
            case Kind::Turn: {
                const auto arm = (p.end - p.start).rotated(geometry::Angle::fromRadians(values[i].x));
                add(BlockGrip::Kind::Turn, i, false, carry, p.start + arm, arm.normalized());
                break;
            }
            case Kind::Flip: {
                const auto across = along(p).perpCcw() * (values[i].x != 0.0 ? -1.0 : 1.0);
                add(BlockGrip::Kind::Flip, i, false, carry, p.start, across);
                break;
            }
            case Kind::Place:
                add(BlockGrip::Kind::Place, i, false, carry, p.start + Vec2{values[i].x, values[i].y}, {1.0, 0.0});
                break;
        }
    }
    for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
        if ((behavior.choices[i].offIn & look) == 0) {
            add(BlockGrip::Kind::Choice, i, false, carries.choices[i], behavior.choices[i].position, {0.0, -1.0});
        }
    }
    if (!behavior.looks.empty()) {
        add(BlockGrip::Kind::Look, 0, false, carries.looks, behavior.looks.position, {0.0, -1.0});
    }
    return out;
}

Insert withGripPulled(const Insert& insert, std::size_t grip, const Vec2& to) {
    const auto grips = blockGrips(insert);
    if (grip >= grips.size() || grips[grip].kind == BlockGrip::Kind::Choice || grips[grip].kind == BlockGrip::Kind::Look) {
        return insert;
    }
    if (grips[grip].kind == BlockGrip::Kind::Align) {
        auto out = insert;
        out.position += to - grips[grip].position;
        return out;
    }
    const auto at = grips[grip].at;
    const auto& p = insert.block->traits.behavior.parameters[at];
    auto values = parameterValues(*insert.block);
    const auto reached = carriesOf(insert.block->traits.behavior.workingIn(lookBit(*insert.block)), values).parameters[at].back(insert.toBlock(to));
    switch (p.kind) {
        case Kind::Length: {
            const auto from = p.bothWays ? geometry::midpoint(p.start, p.end) : p.start;
            const auto direction = along(p) * (grips[grip].atStart ? -1.0 : 1.0);
            values[at] = {(reached - from).dot(direction) * (p.bothWays ? 2.0 : 1.0), 0.0};
            break;
        }
        case Kind::Turn:
            if (geometry::areClose(reached, p.start)) {
                return insert;
            }
            values[at] = {((reached - p.start).angle() - (p.end - p.start).angle()).radians(), 0.0};
            break;
        case Kind::Flip:
            values[at] = {values[at].x != 0.0 ? 0.0 : 1.0, 0.0};
            break;
        case Kind::Place:
            values[at] = {reached.x - p.start.x, reached.y - p.start.y};
            break;
    }
    auto out = insert;
    out.block = withValues(insert.block, std::move(values));
    return out;
}

} // namespace microcad::core::model
