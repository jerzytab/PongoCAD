#include <pongocad/core/model/Multiline.hpp>

#include <pongocad/core/geometry/Angle.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>

namespace pongocad::core::model {

namespace geo = geometry;
using geo::Vec2;

namespace {

/// How far along an element one unit to the left of a corner the joint is.
double slantOf(const Vec2& joint, const Vec2& direction) {
    const double across = joint.dot(direction.perpCcw());
    return std::abs(across) < 1e-9 ? 0.0 : joint.dot(direction) / across; // it turns back: straight across
}

double slantOf(const MultilineCap& cap) {
    const double angle = std::clamp(cap.angle, MultilineCap::kLeastAngle, MultilineCap::kMostAngle);
    return angle == 90.0 ? 0.0 : 1.0 / std::tan(geo::Angle::fromDegrees(angle).radians());
}

/// What the pieces of one multiline are made with.
class Builder {
public:
    explicit Builder(const Multiline& line) : line_{line}, segments_{line.segments()}, order_{line.fromLeft()} {}

    MultilinePieces build() {
        for (std::size_t i = 0; i < segments_.size(); ++i) {
            addElements(i);
            addFill(i);
        }
        if (line_.style.joints) {
            addJoints();
        }
        if (hasCapAt(true)) {
            addCap(line_.style.start, startsAt(0), true);
        }
        if (hasCapAt(false)) {
            addCap(line_.style.end, endsAt(segments_.size() - 1), false);
        }
        return std::move(out_);
    }

private:
    void addElements(std::size_t index) {
        const auto& segment = segments_[index];
        for (std::size_t e = 0; e < line_.style.elements.size(); ++e) {
            const double offset = line_.offsetOf(e);
            for (const auto& [from, to] : line_.drawnParts(segment, index, e)) {
                out_.lines.push_back({geo::LineSegment{segment.at(from, offset), segment.at(to, offset)}, e});
            }
        }
    }

    void addFill(std::size_t index) {
        if (!line_.style.fill || order_.size() < 2) {
            return;
        }
        const auto& segment = segments_[index];
        const double left = line_.offsetOf(order_.front());
        const double right = line_.offsetOf(order_.back());
        const bool roundStart = index == 0 && line_.style.start.outerArc && hasCapAt(true);
        const bool roundEnd = index + 1 == segments_.size() && line_.style.end.outerArc && hasCapAt(false);
        const auto startOf = [&](double offset, std::size_t element) {
            const double whole = segment.startSlant * offset;
            return segment.at(whole + (index == 0 ? missingAtStart(element) : 0.0), offset);
        };
        const auto endOf = [&](double offset, std::size_t element) {
            const double whole = segment.length + segment.endSlant * offset;
            const auto left = index + 1 == segments_.size() ? leftAtEnd(element) : std::nullopt;
            return segment.at(left ? segment.startSlant * offset + *left : whole, offset);
        };
        geo::Polyline outline; // gaps in the lines leave it whole, as in AutoCAD
        outline.closed = true;
        outline.vertices.emplace_back(startOf(right, order_.back()));
        outline.vertices.emplace_back(endOf(right, order_.back()), roundEnd ? 1.0 : 0.0);
        outline.vertices.emplace_back(endOf(left, order_.front()));
        outline.vertices.emplace_back(startOf(left, order_.front()), roundStart ? 1.0 : 0.0);
        out_.fill.push_back(std::move(outline));
    }

    /// At a joint or a trimmed end the fill ends where the outermost elements do.
    [[nodiscard]] double missingAtStart(std::size_t element) const {
        if (line_.closed || line_.startCap) {
            return 0.0;
        }
        const auto cut = std::ranges::find_if(line_.cuts, [&](const MultilineCut& c) {
            return c.segment == 0 && c.element == element && geo::isZero(c.from) && c.to;
        });
        return cut != line_.cuts.end() ? *cut->to : 0.0;
    }
    /// Measured from where the element starts; nothing when it is whole.
    [[nodiscard]] std::optional<double> leftAtEnd(std::size_t element) const {
        if (line_.closed || line_.endCap) {
            return std::nullopt;
        }
        const auto cut = std::ranges::find_if(line_.cuts, [&](const MultilineCut& c) {
            return c.segment + 1 == segments_.size() && c.element == element && !c.to;
        });
        return cut != line_.cuts.end() ? std::optional{cut->from} : std::nullopt;
    }

    void addJoints() {
        for (std::size_t i = line_.closed ? 0 : 1; i < segments_.size(); ++i) {
            const auto across = startsAt(i);
            addLineAcross(across.front(), across.back());
        }
    }

    /// None where a cut reaches the end.
    [[nodiscard]] bool hasCapAt(bool start) const {
        if (segments_.empty() || line_.closed || !(start ? line_.startCap : line_.endCap)) {
            return false;
        }
        const std::size_t index = start ? 0 : segments_.size() - 1;
        return std::ranges::none_of(line_.cuts, [&](const MultilineCut& cut) {
            const bool outermost = cut.element == order_.front() || cut.element == order_.back();
            return cut.segment == index && outermost && (start ? geo::isZero(cut.from) : !cut.to);
        });
    }

    void addCap(const MultilineCap& cap, const std::vector<Vec2>& ends, bool start) {
        const std::size_t n = ends.size();
        if (n < 2) {
            return;
        }
        if (cap.line) {
            addLineAcross(ends.front(), ends.back());
        }
        for (std::size_t i = 0; i < n / 2; ++i) {
            if (i == 0 ? !cap.outerArc : !cap.innerArcs) {
                continue;
            }
            if (start) {
                addHalfCircle(ends[i], order_[i], ends[n - 1 - i], order_[n - 1 - i]);
            } else {
                addHalfCircle(ends[n - 1 - i], order_[n - 1 - i], ends[i], order_[i]);
            }
        }
    }

    [[nodiscard]] bool lookSame(std::size_t a, std::size_t b) const {
        const auto& one = line_.style.elements[a];
        const auto& other = line_.style.elements[b];
        return one.color == other.color && one.linetype == other.linetype;
    }

    /// What joins two elements looks like the nearer one.
    void addLineAcross(const Vec2& left, const Vec2& right) {
        if (lookSame(order_.front(), order_.back())) {
            out_.lines.push_back({geo::LineSegment{left, right}, order_.front()});
            return;
        }
        const auto middle = (left + right) * 0.5;
        out_.lines.push_back({geo::LineSegment{left, middle}, order_.front()});
        out_.lines.push_back({geo::LineSegment{middle, right}, order_.back()});
    }

    /// Counterclockwise.
    void addHalfCircle(const Vec2& from, std::size_t fromElement, const Vec2& to, std::size_t toElement) {
        const auto add = [&](const Vec2& a, const Vec2& b, double bulge, std::size_t element) {
            if (const auto arc = geo::bulgeToArc(a, b, bulge)) {
                out_.lines.push_back({*arc, element});
            }
        };
        if (lookSame(fromElement, toElement)) {
            add(from, to, 1.0, fromElement);
            return;
        }
        const double quarter = std::numbers::sqrt2 - 1.0;
        const auto center = (from + to) * 0.5;
        const auto middle = center + (from - center).perpCcw();
        add(from, middle, quarter, fromElement);
        add(middle, to, quarter, toElement);
    }

    /// The ends of the elements, from the left.
    [[nodiscard]] std::vector<Vec2> startsAt(std::size_t index) const {
        return across(segments_[index], 0.0, segments_[index].startSlant);
    }
    [[nodiscard]] std::vector<Vec2> endsAt(std::size_t index) const {
        return across(segments_[index], segments_[index].length, segments_[index].endSlant);
    }
    [[nodiscard]] std::vector<Vec2> across(const Multiline::Segment& segment, double along, double slant) const {
        std::vector<Vec2> out;
        for (const auto e : order_) {
            const double offset = line_.offsetOf(e);
            out.push_back(segment.at(along + slant * offset, offset));
        }
        return out;
    }

    const Multiline& line_;
    std::vector<Multiline::Segment> segments_;
    std::vector<std::size_t> order_;
    MultilinePieces out_{};
};

} // namespace

std::size_t Multiline::segmentCount() const noexcept {
    if (points.size() < 2) {
        return 0;
    }
    return closed ? points.size() : points.size() - 1;
}

std::vector<Multiline::Segment> Multiline::segments() const {
    std::vector<Segment> out(segmentCount());
    const std::size_t n = out.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto along = points[(i + 1) % points.size()] - points[i];
        out[i].origin = points[i];
        out[i].length = along.length();
        if (out[i].length > geo::kDefaultEps) {
            out[i].direction = along / out[i].length;
        } else if (i > 0) {
            out[i].direction = out[i - 1].direction;
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t next = (i + 1) % n;
        if (next == 0 && !closed) {
            break;
        }
        const auto joint = (out[i].normal() + out[next].normal()).normalized();
        out[i].endSlant = slantOf(joint, out[i].direction);
        out[next].startSlant = slantOf(joint, out[next].direction);
    }
    if (n > 0 && !closed) {
        out.front().startSlant = startCap ? slantOf(style.start) : 0.0;
        out.back().endSlant = endCap ? slantOf(style.end) : 0.0;
    }
    return out;
}

double Multiline::offsetOf(std::size_t element) const noexcept {
    const auto [least, most] = std::ranges::minmax(style.elements, {}, &MultilineElement::offset);
    const double base = align == MultilineAlign::Zero ? 0.0 : align == MultilineAlign::Top ? most.offset : least.offset;
    return scale * (style.elements[element].offset - base);
}

std::vector<std::size_t> Multiline::fromLeft() const {
    std::vector<std::size_t> out(style.elements.size());
    std::iota(out.begin(), out.end(), std::size_t{0});
    std::ranges::stable_sort(out, std::ranges::greater{}, [&](std::size_t e) { return scale * style.elements[e].offset; });
    return out;
}

double Multiline::width() const {
    const auto order = fromLeft();
    return order.empty() ? 0.0 : offsetOf(order.front()) - offsetOf(order.back());
}

std::vector<std::pair<double, double>> Multiline::drawnParts(
    const Segment& segment, std::size_t index, std::size_t element
) const {
    const double offset = offsetOf(element);
    const double start = segment.startSlant * offset;
    const double end = segment.length + segment.endSlant * offset;
    std::vector<std::pair<double, double>> parts{{start, end}};
    for (const auto& cut : cuts) {
        if (cut.segment != index || cut.element != element) {
            continue;
        }
        const double from = start + cut.from;
        const double to = cut.to ? start + *cut.to : std::numeric_limits<double>::infinity();
        std::vector<std::pair<double, double>> left;
        for (const auto& [a, b] : parts) {
            if (from > a) {
                left.emplace_back(a, std::min(b, from));
            }
            if (to < b) {
                left.emplace_back(std::max(a, to), b);
            }
        }
        parts = std::move(left);
    }
    std::erase_if(parts, [](const auto& part) { return std::abs(part.second - part.first) <= geo::kDefaultEps; });
    return parts;
}

MultilinePieces Multiline::pieces() const {
    return isValid() ? Builder{*this}.build() : MultilinePieces{};
}

Multiline Multiline::withGripMoved(std::size_t grip, const Vec2& to) const {
    auto out = *this;
    if (grip < out.points.size()) {
        out.points[grip] = to;
    }
    return out;
}

geo::BoundingBox Multiline::boundingBox() const {
    geo::BoundingBox box;
    for (const auto made = pieces(); const auto& piece : made.lines) {
        std::visit([&](const auto& shape) { box.expandToInclude(shape.boundingBox()); }, piece.shape);
    }
    // The points are grips, which may lie beside what is drawn.
    for (const auto& point : points) {
        box.expandToInclude(point);
    }
    return box;
}

Vec2 Multiline::closestPoint(const Vec2& point) const {
    auto best = points.empty() ? Vec2{} : points.front();
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto made = pieces(); const auto& piece : made.lines) {
        const auto found = std::visit([&](const auto& shape) { return shape.closestPoint(point); }, piece.shape);
        if (const double distance = found.distanceTo(point); distance < nearest) {
            nearest = distance;
            best = found;
        }
    }
    return best;
}

double Multiline::distanceToPoint(const Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

} // namespace pongocad::core::model
