#include <microcad/core/model/BlockLengths.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace microcad::core::model {

namespace {

geometry::Vec2 along(const BlockLength& length) noexcept {
    return (length.end - length.start).normalized();
}

} // namespace

double BlockLength::allowed(double wanted) const noexcept {
    const double own = drawn();
    if (!std::isfinite(wanted) || wanted <= geometry::kDefaultEps) {
        wanted = 0.0; // the least there is
    }
    if (!sizes.empty()) {
        double best = own;
        for (const double size : sizes) {
            if (size > geometry::kDefaultEps && std::abs(size - wanted) < std::abs(best - wanted)) {
                best = size;
            }
        }
        return best;
    }
    double low = std::max(least, 0.0);
    double high = most > 0.0 ? std::max(most, low) : 1e12;
    if (step <= geometry::kDefaultEps) {
        const double result = std::clamp(wanted, low, high);
        return result > geometry::kDefaultEps ? result : own;
    }
    // Whole steps from the length drawn, within the limits.
    constexpr double kSlack = 1e-9;
    const double first = std::ceil((std::max(low, step * kSlack) - own) / step - kSlack);
    const double last = std::floor((high - own) / step + kSlack);
    if (first > last) {
        return own;
    }
    const double result = own + std::clamp(std::round((wanted - own) / step), first, last) * step;
    return result > geometry::kDefaultEps ? result : own;
}

geometry::Vec2 BlockLength::startAt(double length) const noexcept {
    return bothWays ? start - along(*this) * ((length - drawn()) / 2.0) : start;
}

geometry::Vec2 BlockLength::endAt(double length) const noexcept {
    return end + along(*this) * ((length - drawn()) / (bothWays ? 2.0 : 1.0));
}

void BlockLength::settle() noexcept {
    for (auto& stretch : stretches) {
        const auto middle = stretch.frame.center();
        stretch.atStart = bothWays && middle.distanceTo(start) < middle.distanceTo(end);
    }
}

BlockPtr definitionOf(const BlockPtr& block) {
    return block && block->original ? block->original : block;
}

double lengthOf(const BlockDefinition& block, std::size_t at) noexcept {
    return at < block.lengths.size() ? block.lengths[at]
        : at < block.traits.lengths.size() ? block.traits.lengths[at].drawn()
                                           : 0.0;
}

BlockPtr withLengths(const BlockPtr& block, std::vector<double> lengths) {
    const auto definition = definitionOf(block);
    if (!definition) {
        return definition;
    }
    const auto& known = definition->traits.lengths;
    std::vector<StretchMove> moves;
    bool changed = false;
    lengths.resize(known.size(), 0.0);
    for (std::size_t i = 0; i < known.size(); ++i) {
        const auto& length = known[i];
        lengths[i] = lengths[i] > 0.0 ? length.allowed(lengths[i]) : length.drawn();
        if (geometry::isZero(lengths[i] - length.drawn())) {
            lengths[i] = length.drawn();
            continue;
        }
        changed = true;
        for (const auto& stretch : length.stretches) {
            const auto delta = stretch.atStart ? length.startAt(lengths[i]) - length.start : length.endAt(lengths[i]) - length.end;
            moves.push_back({stretch.frame, delta * stretch.factor});
        }
    }
    if (!changed) {
        return definition;
    }
    if (definition != block && block->lengths == lengths) {
        return block;
    }
    auto entities = definition->entities;
    for (auto& entity : entities) {
        if (auto stretched = stretchGeometry(entity.geometry, std::span<const StretchMove>{moves})) {
            entity.geometry = std::move(*stretched);
        }
    }
    auto made = std::make_shared<BlockDefinition>(*makeBlock(definition->name, definition->base, std::move(entities), definition->traits));
    made->original = definition;
    made->lengths = std::move(lengths);
    return made;
}

BlockPtr withLengthsOf(const BlockPtr& block, const BlockDefinition& before) {
    if (!block || before.lengths.empty()) {
        return block;
    }
    const auto definition = definitionOf(block);
    std::vector<double> lengths;
    for (const auto& length : definition->traits.lengths) {
        const auto& names = before.traits.lengths;
        const auto same = std::ranges::find(names, length.name, &BlockLength::name);
        const auto at = static_cast<std::size_t>(same - names.begin());
        // Those left as drawn take the new drawing.
        const bool own = same != names.end() && !geometry::isZero(lengthOf(before, at) - same->drawn());
        lengths.push_back(own ? lengthOf(before, at) : 0.0);
    }
    return withLengths(definition, std::move(lengths));
}

std::vector<LengthGrip> lengthGrips(const Insert& insert) {
    std::vector<LengthGrip> out;
    if (!insert.block) {
        return out;
    }
    const auto& lengths = insert.block->traits.lengths;
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        const double now = lengthOf(*insert.block, i);
        const auto end = insert.toDrawing(lengths[i].endAt(now));
        const auto start = insert.toDrawing(lengths[i].startAt(now));
        const auto direction = (end - start).normalized();
        out.push_back({i, false, end, direction});
        if (lengths[i].bothWays) {
            out.push_back({i, true, start, direction * -1.0});
        }
    }
    return out;
}

Insert withLengthPulled(const Insert& insert, std::size_t grip, const geometry::Vec2& to) {
    const auto grips = lengthGrips(insert);
    if (grip >= grips.size()) {
        return insert;
    }
    const auto at = grips[grip].length;
    const auto& length = insert.block->traits.lengths[at];
    const auto from = length.bothWays ? geometry::midpoint(length.start, length.end) : length.start;
    const auto direction = along(length) * (grips[grip].atStart ? -1.0 : 1.0);
    const double reached = (insert.toBlock(to) - from).dot(direction) * (length.bothWays ? 2.0 : 1.0);
    std::vector<double> lengths;
    for (std::size_t i = 0; i < insert.block->traits.lengths.size(); ++i) {
        lengths.push_back(i == at ? length.allowed(reached) : lengthOf(*insert.block, i));
    }
    auto out = insert;
    out.block = withLengths(insert.block, std::move(lengths));
    return out;
}

} // namespace microcad::core::model
