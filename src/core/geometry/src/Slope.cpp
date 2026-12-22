#include <microcad/core/geometry/Slope.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace microcad::core::geometry {

namespace {

double cross(const Vec2& a, const Vec2& b) noexcept {
    return a.x * b.y - a.y * b.x;
}

std::vector<LineSegment> piecesOf(const SlopeEdge& edge) {
    std::vector<LineSegment> out;
    const auto& p = edge.points;
    const std::size_t count = edge.closed ? p.size() : p.size() - 1;
    for (std::size_t i = 0; i < count; ++i) {
        if (const LineSegment piece{p[i], p[(i + 1) % p.size()]}; piece.start.distanceTo(piece.end) > 0.0) {
            out.push_back(piece);
        }
    }
    return out;
}

/// Places on an edge by their distance from its beginning.
class Walk {
public:
    Walk(const std::vector<LineSegment>& pieces, bool closed) : pieces_{pieces}, closed_{closed} {
        for (const auto& piece : pieces_) {
            from_.push_back(length_);
            length_ += piece.start.distanceTo(piece.end);
        }
    }

    [[nodiscard]] double length() const noexcept { return length_; }

    [[nodiscard]] Vec2 at(double along) const {
        along = closed_ ? along - std::floor(along / length_) * length_ : std::clamp(along, 0.0, length_);
        const auto next = std::ranges::upper_bound(from_, along);
        const auto i = static_cast<std::size_t>(std::max<std::ptrdiff_t>(next - from_.begin() - 1, 0));
        const auto& piece = pieces_[i];
        return lerp(piece.start, piece.end, std::min((along - from_[i]) / piece.start.distanceTo(piece.end), 1.0));
    }

    /// The way the edge runs at a place, evened out over `reach` both ways, so
    /// that strokes fan out around a corner. Not a unit vector.
    [[nodiscard]] Vec2 direction(double along, double reach) const {
        if (!closed_) {
            reach = std::min({reach, along, length_ - along});
        }
        reach = std::max(std::min(reach, length_ / 4.0), length_ * 1e-6);
        return at(along + reach) - at(along - reach);
    }

private:
    const std::vector<LineSegment>& pieces_;
    std::vector<double> from_;
    double length_{0.0};
    bool closed_;
};

Vec2 nearestOn(const std::vector<LineSegment>& pieces, const Vec2& point) {
    auto best = pieces.front().start;
    for (const auto& [a, b] : pieces) {
        const auto along = b - a;
        const double part = std::clamp((point - a).dot(along) / along.lengthSquared(), 0.0, 1.0);
        if (const auto there = a + along * part; there.distanceTo(point) < best.distanceTo(point)) {
            best = there;
        }
    }
    return best;
}

/// How far along `ray`, in its lengths, it first meets the pieces beyond `least`.
std::optional<double> firstHit(const std::vector<LineSegment>& pieces, const Vec2& from, const Vec2& ray, double least) {
    std::optional<double> best;
    for (const auto& [a, b] : pieces) {
        const auto along = b - a;
        const double across = cross(ray, along);
        if (std::abs(across) <= 1e-12 * ray.length() * along.length()) {
            continue;
        }
        const double far = cross(a - from, along) / across;
        const double part = cross(a - from, ray) / across;
        if (far > least && part >= -1e-9 && part <= 1.0 + 1e-9 && (!best || far < *best)) {
            best = far;
        }
    }
    return best;
}

bool isCrossing(const LineSegment& a, const LineSegment& b) {
    const auto u = a.end - a.start;
    const auto v = b.end - b.start;
    const double across = cross(u, v);
    if (across == 0.0) {
        return false;
    }
    const double s = cross(b.start - a.start, v) / across;
    const double t = cross(b.start - a.start, u) / across;
    constexpr double kEnd = 1e-6; // meeting at the foot is no crossing
    return s > kEnd && s < 1.0 - kEnd && t > kEnd && t < 1.0 - kEnd;
}

} // namespace

std::vector<LineSegment> slopeStrokes(const SlopeEdge& top, const SlopeEdge& foot) {
    if (top.points.size() < 2 || foot.points.size() < 2) {
        return {};
    }
    const auto upper = piecesOf(top);
    auto lower = piecesOf(foot);
    if (upper.empty() || lower.empty()) {
        return {};
    }
    const Walk walk{upper, top.closed};
    const double length = walk.length();

    constexpr int kSamples = 200;
    double width = 0.0;
    double side = 0.0; // positive when the foot is to the left of the top
    for (int i = 0; i < kSamples; ++i) {
        const double along = length * (i + 0.5) / kSamples;
        const auto point = walk.at(along);
        const auto away = nearestOn(lower, point) - point;
        width += away.length() / kSamples;
        side += cross(walk.direction(along, 0.0), away);
    }
    if (width <= length * 1e-6 || length / width * 2.0 > static_cast<double>(kMostSlopeStrokes)) {
        return {};
    }

    // Open edges: the sides of the slope, from the ends of the top to those of the foot.
    const double tiny = width * 1e-3;
    std::optional<LineSegment> firstSide;
    std::optional<LineSegment> lastSide;
    if (!top.closed && !foot.closed) {
        const auto& a = top.points.front();
        const auto& b = top.points.back();
        auto c = foot.points.front();
        auto d = foot.points.back();
        if (a.distanceTo(c) + b.distanceTo(d) > a.distanceTo(d) + b.distanceTo(c)) {
            std::swap(c, d);
        }
        if (a.distanceTo(c) > tiny) {
            firstSide = LineSegment{a, c};
            lower.push_back(*firstSide);
        }
        if (b.distanceTo(d) > tiny) {
            lastSide = LineSegment{b, d};
            lower.push_back(*lastSide);
        }
    }

    // An even number of spaces: a long stroke at both ends, and round a closed top.
    const int count = std::max(2, 2 * static_cast<int>(std::lround(length / width)));
    std::vector<LineSegment> out;
    std::vector<LineSegment> whole; // to the foot, for finding those that cross
    const auto add = [&](const LineSegment& stroke, bool isLong) {
        if (stroke.start.distanceTo(stroke.end) <= tiny) {
            return;
        }
        // Only a sharp bend of the top makes strokes cross, and then those close by.
        constexpr std::size_t kNear = 40;
        const auto recent = whole.size() > kNear ? whole.end() - kNear : whole.begin();
        if (std::any_of(recent, whole.end(), [&](const LineSegment& other) { return isCrossing(stroke, other); })) {
            return;
        }
        whole.push_back(stroke);
        out.push_back(isLong ? stroke : LineSegment{stroke.start, midpoint(stroke.start, stroke.end)});
    };
    for (int i = 0; i <= count; ++i) {
        if (i == 0 && !top.closed) {
            if (firstSide) {
                add(*firstSide, true);
            }
            continue;
        }
        if (i == count) {
            if (lastSide) {
                add(*lastSide, true);
            }
            break;
        }
        const double along = length * i / count;
        const auto from = walk.at(along);
        const auto way = walk.direction(along, width).normalized();
        const auto ray = side >= 0.0 ? way.perpCcw() : way.perpCcw() * -1.0;
        const auto nearest = nearestOn(lower, from);
        const double least = nearest.distanceTo(from);
        if (least <= tiny) {
            continue;
        }
        // Straight down the slope; beside a foot that ends or turns away, the shortest way.
        constexpr double kTooFar = 2.5;
        const auto far = firstHit(lower, from, ray, tiny);
        const auto end = far && *far <= kTooFar * least ? from + ray * *far : nearest;
        if (const auto again = firstHit(upper, from, end - from, 1e-6); again && *again < 1.0 - 1e-6) {
            continue; // it would leave the slope over its top
        }
        add({from, end}, i % 2 == 0);
    }
    return out;
}

} // namespace microcad::core::geometry
