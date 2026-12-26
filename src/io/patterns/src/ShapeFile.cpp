#include <pongocad/io/patterns/ShapeFile.hpp>

#include <pongocad/core/geometry/Angle.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace pongocad::io::patterns {

namespace {

using core::geometry::Vec2;
using core::geometry::kPi;

using Code = std::span<const std::uint8_t>;
using Codes = std::map<std::uint16_t, Code>;

/// Draws what the bytes of a shape say.
class Pen {
public:
    explicit Pen(const Codes& codes) : codes_{codes} {}

    /// False when the bytes break off or go round in circles.
    bool run(Code code, int depth = 0) { // NOLINT(misc-no-recursion)
        constexpr int kDeepest = 8;
        if (depth > kDeepest) {
            return false;
        }
        std::size_t at = 0;
        bool skipped = false; // a command only for texts written downwards
        while (at < code.size()) {
            const std::uint8_t command = code[at++];
            const bool skip = std::exchange(skipped, false);
            if (command > 0x0f) {
                if (!skip) {
                    go(alongRay(command));
                }
                continue;
            }
            const auto left = code.size() - at;
            const auto byte = [&](std::size_t i) { return code[at + i]; };
            const auto step = [&](std::size_t i) {
                return Vec2{static_cast<double>(static_cast<std::int8_t>(byte(i))), static_cast<double>(static_cast<std::int8_t>(byte(i + 1)))};
            };
            switch (command) {
                case 0x00:
                    return true;
                case 0x01:
                case 0x02:
                    if (!skip) {
                        down_ = command == 0x01;
                        broken_ = true;
                    }
                    break;
                case 0x03:
                case 0x04:
                    if (left < 1 || byte(0) == 0) {
                        return false;
                    }
                    if (!skip) {
                        size_ *= command == 0x03 ? 1.0 / byte(0) : byte(0);
                    }
                    at += 1;
                    break;
                case 0x05:
                    if (!skip) {
                        kept_.push_back(at_);
                    }
                    break;
                case 0x06:
                    if (!skip) {
                        if (kept_.empty()) {
                            return false;
                        }
                        at_ = kept_.back();
                        kept_.pop_back();
                        broken_ = true;
                    }
                    break;
                case 0x07: {
                    if (left < 1) {
                        return false;
                    }
                    const auto other = codes_.find(byte(0));
                    at += 1;
                    if (!skip && (other == codes_.end() || !run(other->second, depth + 1))) {
                        return false;
                    }
                    break;
                }
                case 0x08:
                    if (left < 2) {
                        return false;
                    }
                    if (!skip) {
                        go(step(0));
                    }
                    at += 2;
                    break;
                case 0x09:
                    for (;; at += 2) {
                        if (code.size() - at < 2) {
                            return false;
                        }
                        if (byte(0) == 0 && byte(1) == 0) {
                            at += 2;
                            break;
                        }
                        if (!skip) {
                            go(step(0));
                        }
                    }
                    break;
                case 0x0a:
                    if (left < 2) {
                        return false;
                    }
                    if (!skip) {
                        const int turn = byte(1) & 0x7f;
                        const int octants = turn % 8 == 0 ? 8 : turn % 8;
                        arc(byte(0), (turn / 16) * kPi / 4.0, octants * kPi / 4.0, (byte(1) & 0x80) != 0);
                    }
                    at += 2;
                    break;
                case 0x0b:
                    if (left < 5) {
                        return false;
                    }
                    if (!skip) {
                        const int turn = byte(4) & 0x7f;
                        const int octants = turn % 8 == 0 ? 8 : turn % 8;
                        const double from = byte(0) / 256.0;
                        const double to = byte(1) == 0 ? octants : octants - 1 + byte(1) / 256.0;
                        const bool clockwise = (byte(4) & 0x80) != 0;
                        arc(byte(2) * 256.0 + byte(3), (turn / 16 + (clockwise ? -from : from)) * kPi / 4.0, (to - from) * kPi / 4.0, clockwise);
                    }
                    at += 5;
                    break;
                case 0x0c:
                    if (left < 3) {
                        return false;
                    }
                    if (!skip) {
                        bulge(step(0), static_cast<std::int8_t>(byte(2)));
                    }
                    at += 3;
                    break;
                case 0x0d:
                    for (;;) {
                        if (code.size() - at < 2) {
                            return false;
                        }
                        if (byte(0) == 0 && byte(1) == 0) {
                            at += 2;
                            break;
                        }
                        if (code.size() - at < 3) {
                            return false;
                        }
                        if (!skip) {
                            bulge(step(0), static_cast<std::int8_t>(byte(2)));
                        }
                        at += 3;
                    }
                    break;
                case 0x0e:
                    skipped = true;
                    break;
                default:
                    return false;
            }
        }
        return true;
    }

    [[nodiscard]] Shape take() { return std::move(shape_); }

private:
    /// Sixteen directions; those between the corners reach the same square.
    [[nodiscard]] static Vec2 alongRay(std::uint8_t command) {
        constexpr double kX[] = {1, 1, 1, 0.5, 0, -0.5, -1, -1, -1, -1, -1, -0.5, 0, 0.5, 1, 1};
        const std::size_t direction = command & 0x0fU;
        const double length = command >> 4U;
        return Vec2{kX[direction], kX[(direction + 12) % 16]} * length;
    }

    void go(const Vec2& step) { moveTo(at_ + step * size_); }

    void moveTo(const Vec2& to) {
        if (down_) {
            if (std::exchange(broken_, false) || shape_.empty()) {
                shape_.push_back({at_});
            }
            shape_.back().push_back(to);
        }
        at_ = to;
    }

    void arc(double radius, double start, double sweep, bool clockwise) {
        const double turn = clockwise ? -sweep : sweep;
        const double r = radius * size_;
        const Vec2 center = at_ - Vec2{std::cos(start), std::sin(start)} * r;
        const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(sweep) / (kPi / 16.0) - 1e-9)));
        for (int i = 1; i <= steps; ++i) {
            const double angle = start + turn * i / steps;
            moveTo(center + Vec2{std::cos(angle), std::sin(angle)} * r);
        }
    }

    /// `height` is 127 for a half of a circle; negative: clockwise.
    void bulge(const Vec2& step, int height) {
        const double chord = std::hypot(step.x, step.y);
        if (height == 0 || chord == 0.0) {
            go(step);
            return;
        }
        const double sweep = 4.0 * std::atan(std::abs(height) / 127.0);
        const double radius = chord / 2.0 / std::sin(sweep / 2.0);
        const bool clockwise = height < 0;
        const double direction = std::atan2(step.y, step.x);
        const double start = clockwise ? direction + kPi / 2.0 + sweep / 2.0 : direction - kPi / 2.0 - sweep / 2.0;
        arc(radius, start, sweep, clockwise);
    }

    const Codes& codes_;
    Shape shape_{};
    std::vector<Vec2> kept_{};
    Vec2 at_{};
    double size_{1.0};
    bool down_{true};
    bool broken_{true}; ///< the next line starts a new stroke
};

} // namespace

std::optional<std::map<std::string, Shape>> readShapes(std::string_view bytes) {
    constexpr std::string_view kHeader = "AutoCAD-86 shapes ";
    if (!bytes.starts_with(kHeader)) {
        return std::nullopt;
    }
    const auto end = bytes.find('\x1a');
    if (end == std::string_view::npos) {
        return std::nullopt;
    }
    const Code all{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}; // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    std::size_t at = end + 1;
    const auto word = [&](std::size_t i) { return static_cast<std::uint16_t>(all[i] | (all[i + 1] << 8)); };
    if (all.size() < at + 6) {
        return std::nullopt;
    }
    const std::size_t count = word(at + 4); // after the lowest and the highest number
    at += 6;
    std::size_t data = at + 4 * count;
    Codes codes;
    std::map<std::string, std::uint16_t> names;
    for (std::size_t i = 0; i < count; ++i, at += 4) {
        if (at + 4 > all.size()) {
            return std::nullopt;
        }
        const auto number = word(at);
        const std::size_t size = word(at + 2);
        if (data > all.size() || size > all.size() - data) {
            return std::nullopt;
        }
        const Code entry = all.subspan(data, size);
        data += size;
        const auto zero = std::ranges::find(entry, std::uint8_t{0});
        if (zero == entry.end()) {
            continue;
        }
        const auto length = static_cast<std::size_t>(zero - entry.begin());
        codes.emplace(number, entry.subspan(length + 1));
        if (length > 0) {
            std::string name;
            for (const auto c : entry.first(length)) {
                name += static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
            }
            names.emplace(std::move(name), number);
        }
    }
    std::map<std::string, Shape> out;
    for (const auto& [name, number] : names) {
        Pen pen{codes};
        if (pen.run(codes.at(number))) {
            out.emplace(name, pen.take());
        }
    }
    return out;
}

} // namespace pongocad::io::patterns
