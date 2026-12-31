#include "Binary.hpp"

#include "Rings.hpp"
#include "SamePoint.hpp"


#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

namespace pongocad::io::geo {

namespace {

using core::geometry::Vec2;
using Kind = Feature::Kind;

enum Type : std::uint32_t {
    kPoint = 1, kLine, kArea, kPoints, kLines, kAreas, kCollection, kCircular, kCompound, kCurveArea, kCurves, kSurfaces
};

/// From the first point through the second one to the third one, without the first.
void addArc(std::vector<Vec2>& out, const Vec2& from, const Vec2& through, const Vec2& to) {
    constexpr double kWhole = 2.0 * std::numbers::pi;
    const auto a = through - from;
    const auto b = to - from;
    const double cross = a.cross(b);
    const bool full = isSame(from, to);
    if (!full && std::abs(cross) <= 1e-12 * a.length() * b.length()) {
        out.push_back(to); // they lie on one line
        return;
    }
    const auto center = full ? from + a * 0.5
                             : from + Vec2{b.y * a.dot(a) - a.y * b.dot(b), a.x * b.dot(b) - b.x * a.dot(a)} * (0.5 / cross);
    if (!isOnMap(center)) { // too flat to be counted
        out.push_back(to);
        return;
    }
    const double radius = from.distanceTo(center);
    const double start = std::atan2(from.y - center.y, from.x - center.x);
    const double end = std::atan2(to.y - center.y, to.x - center.x);
    double sweep = full ? kWhole : end - start;
    if (!full && cross > 0.0 && sweep < 0.0) {
        sweep += kWhole;
    } else if (!full && cross < 0.0 && sweep > 0.0) {
        sweep -= kWhole;
    }
    constexpr int kInCircle = 180;
    const int steps = std::max(2, static_cast<int>(std::ceil(std::abs(sweep) / kWhole * kInCircle)));
    for (int i = 1; i < steps; ++i) {
        const double angle = start + sweep * i / steps;
        out.push_back(center + Vec2{std::cos(angle), std::sin(angle)} * radius);
    }
    out.push_back(to);
}

class Reader {
public:
    explicit Reader(std::string_view data) noexcept : data_{data} {}

    /// False when the data end too early or are of an unknown kind.
    [[nodiscard]] bool read(std::vector<Feature>& out) { return shape(out, nullptr, 0); }

private:
    struct Head {
        std::uint32_t type;
        std::size_t numbers; ///< of one point
    };

    [[nodiscard]] std::size_t left() const noexcept { return data_.size() - at_; }

    std::uint64_t whole(std::size_t bytes) noexcept {
        if (left() < bytes) {
            at_ = data_.size();
            broken_ = true;
            return 0;
        }
        std::uint64_t out = 0;
        for (std::size_t i = 0; i < bytes; ++i) {
            out |= std::uint64_t{static_cast<unsigned char>(data_[at_ + (little_ ? i : bytes - 1 - i)])} << (8 * i);
        }
        at_ += bytes;
        return out;
    }

    Head head() noexcept {
        little_ = whole(1) != 0;
        auto type = static_cast<std::uint32_t>(whole(4));
        // Heights and measures are told in one of two ways: PostGIS has bits for them, the standard has thousands.
        std::size_t numbers = 2 + (type >> 31U) + ((type >> 30U) & 1U);
        if ((type & 0x20000000U) != 0) {
            whole(4); // the number of the system
        }
        type &= 0x0fffffffU;
        const auto thousands = type / 1000;
        numbers += thousands == 3 ? 2 : thousands == 1 || thousands == 2 ? 1 : 0;
        broken_ = broken_ || thousands > 3;
        return {type % 1000, numbers};
    }

    Vec2 point(const Head& head) noexcept {
        const Vec2 out{std::bit_cast<double>(whole(8)), std::bit_cast<double>(whole(8))};
        for (std::size_t i = 2; i < head.numbers; ++i) {
            whole(8);
        }
        return out;
    }

    /// How many parts follow; none when they would not fit in the data.
    std::size_t count(std::size_t smallest) noexcept {
        const auto out = static_cast<std::size_t>(whole(4));
        if (out > left() / smallest) {
            broken_ = true;
            return 0;
        }
        return out;
    }

    std::vector<Vec2> points(const Head& head) {
        std::vector<Vec2> out;
        for (std::size_t i = count(8 * head.numbers); i > 0; --i) {
            if (const auto p = point(head); isOnMap(p)) {
                out.push_back(p);
            }
        }
        return out;
    }

    std::vector<Vec2> curve(const Head& head, int depth) {
        if (head.type == kLine) {
            return points(head);
        }
        std::vector<Vec2> out;
        if (head.type == kCircular) {
            const auto given = points(head);
            if (!given.empty()) {
                out.push_back(given.front());
            }
            for (std::size_t i = 2; i < given.size(); i += 2) {
                addArc(out, given[i - 2], given[i - 1], given[i]);
            }
        } else if (head.type == kCompound && depth < kDeepest) {
            for (std::size_t i = count(kSmallestShape); i > 0 && !broken_; --i) {
                const auto next = curve(this->head(), depth + 1);
                out.insert(out.end(), next.begin(), next.end());
            }
        } else {
            broken_ = true;
        }
        return out;
    }

    static void addPart(Feature& to, Kind kind, const std::vector<Vec2>& points) {
        to.kind = kind;
        std::vector<Vec2> part;
        for (const auto& p : points) {
            if (part.empty() || !isSame(p, part.back())) {
                part.push_back(p);
            }
        }
        if (kind == Kind::Areas && part.size() > 1 && isSame(part.front(), part.back())) {
            part.pop_back();
        }
        if (part.size() >= (kind == Kind::Areas ? 3U : 2U)) {
            to.parts.push_back(std::move(part));
        }
    }

    /// `whole`: the shape of many parts that this is one of.
    bool shape(std::vector<Feature>& out, Feature* whole, int depth) {
        const auto head = this->head();
        if (broken_ || depth > kDeepest) {
            return false;
        }
        if (head.type == kCollection) {
            for (std::size_t i = count(kSmallestShape); i > 0; --i) {
                if (!shape(out, nullptr, depth + 1)) {
                    return false;
                }
            }
            return !broken_;
        }
        Feature own;
        auto& to = whole != nullptr ? *whole : own;
        switch (head.type) {
            case kPoint:
                if (const auto p = point(head); isOnMap(p)) {
                    to.parts.push_back({p});
                }
                break;
            case kLine:
            case kCircular:
            case kCompound: addPart(to, Kind::Lines, curve(head, depth)); break;
            case kArea:
                for (std::size_t i = count(4); i > 0 && !broken_; --i) {
                    addPart(to, Kind::Areas, points(head));
                }
                break;
            case kCurveArea:
                for (std::size_t i = count(kSmallestShape); i > 0 && !broken_; --i) {
                    addPart(to, Kind::Areas, curve(this->head(), depth + 1));
                }
                break;
            case kPoints:
            case kLines:
            case kAreas:
            case kCurves:
            case kSurfaces:
                for (std::size_t i = count(kSmallestShape); i > 0; --i) {
                    if (!shape(out, &to, depth + 1)) {
                        return false;
                    }
                }
                break;
            default: return false;
        }
        if (broken_) {
            return false;
        }
        if (whole == nullptr && !own.parts.empty()) {
            out.push_back(std::move(own));
        }
        return true;
    }

    static constexpr int kDeepest = 8;
    static constexpr std::size_t kSmallestShape = 9; ///< bytes: the order, the kind and one number

    std::string_view data_;
    std::size_t at_{0};
    bool little_{true};
    bool broken_{false};
};

class Writer {
public:
    void byte(std::uint8_t value) { out_ += static_cast<char>(value); }
    void whole(std::uint32_t value) {
        for (unsigned shift = 0; shift < 32; shift += 8) {
            byte(static_cast<std::uint8_t>((value >> shift) & 0xffU));
        }
    }
    void real(double value) {
        const auto bits = std::bit_cast<std::uint64_t>(value);
        whole(static_cast<std::uint32_t>(bits & 0xffffffffU));
        whole(static_cast<std::uint32_t>(bits >> 32U));
    }
    void point(const Vec2& p) {
        real(p.x);
        real(p.y);
    }
    void head(Type type) {
        byte(1);
        whole(type);
    }
    void points(const std::vector<Vec2>& points, bool closed) {
        whole(static_cast<std::uint32_t>(points.size() + (closed ? 1 : 0)));
        std::ranges::for_each(points, [&](const Vec2& p) { point(p); });
        if (closed) {
            point(points.front());
        }
    }
    void start(std::string_view text) { out_ += text; }
    [[nodiscard]] std::string take() { return std::move(out_); }

private:
    std::string out_{};
};

} // namespace

std::vector<Feature> shapesIn(std::string_view binary, std::size_t& leftOut) {
    constexpr std::size_t kHeader = 8;
    if (binary.size() < kHeader || !binary.starts_with("GP")) {
        ++leftOut;
        return {};
    }
    const auto flags = static_cast<unsigned char>(binary[3]);
    const auto box = (flags >> 1U) & 7U; // the box of the shape is of no use here
    const std::size_t boxSize = box == 0 ? 0 : box == 1 ? 32 : box == 4 ? 64 : 48;
    if (binary.size() < kHeader + boxSize) {
        ++leftOut;
        return {};
    }
    std::vector<Feature> out;
    if (!Reader{binary.substr(kHeader + boxSize)}.read(out)) {
        ++leftOut;
        out.clear();
    }
    return out;
}

std::string binaryOf(const Feature& feature, std::int32_t system, bool many) {
    Writer out;
    out.start({"GP\0", 3});
    out.byte(3); // the lowest byte first, and a flat box
    out.whole(static_cast<std::uint32_t>(system));
    const auto box = feature.boundingBox();
    for (const double side : {box.min.x, box.max.x, box.min.y, box.max.y}) {
        out.real(side);
    }
    const auto begin = [&](Type one, Type several, std::size_t count) {
        if (many) {
            out.head(several);
            out.whole(static_cast<std::uint32_t>(count));
        }
        return one;
    };
    if (feature.kind == Kind::Areas) {
        const auto polygons = polygonsOf(feature);
        const auto type = begin(kArea, kAreas, polygons.size());
        for (const auto& rings : polygons) {
            out.head(type);
            out.whole(static_cast<std::uint32_t>(rings.size()));
            std::ranges::for_each(rings, [&](const Ring& ring) { out.points(ring, true); });
        }
        return out.take();
    }
    const bool lines = feature.kind == Kind::Lines;
    const auto type = begin(lines ? kLine : kPoint, lines ? kLines : kPoints, feature.parts.size());
    for (const auto& part : feature.parts) {
        out.head(type);
        if (lines) {
            out.points(part, false);
        } else {
            out.point(part.front());
        }
    }
    return out.take();
}

} // namespace pongocad::io::geo
