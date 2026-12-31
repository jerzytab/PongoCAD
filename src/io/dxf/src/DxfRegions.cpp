#include "DxfRegions.hpp"

#include "DxfRecords.hpp"

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <span>
#include <utility>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;

constexpr char kKind = 'R';
constexpr double kFlat = 1e-6; ///< how far off the XY plane, by size

struct Token {
    enum class Kind { Word, Number, Pointer };
    Kind kind{Kind::Word};
    double number{0.0};
    std::size_t target{0}; ///< a record; kNowhere for none
    std::string word{};
};

constexpr auto kNowhere = static_cast<std::size_t>(-1);

/// A record of the model. The first word is its type.
using Record = std::vector<Token>;

Token wordToken(std::string_view word) {
    return {Token::Kind::Word, 0.0, 0, std::string{word}};
}

Token pointerToken(std::int64_t target) {
    return {Token::Kind::Pointer, 0.0, target < 0 ? kNowhere : static_cast<std::size_t>(target), {}};
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

/// Undoes what AutoCAD does to the text; it is its own inverse but for the
/// space that follows an 'A' ('^' in the file).
std::string unscrambled(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        out += c == ' ' ? ' ' : static_cast<char>(159 - static_cast<unsigned char>(c));
        if (c == '^' && i + 1 < text.size() && text[i + 1] == ' ') {
            ++i;
        }
    }
    return out;
}

std::string scrambled(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out += c == ' ' ? ' ' : static_cast<char>(159 - static_cast<unsigned char>(c));
        if (c == 'A') {
            out += ' ';
        }
    }
    return out;
}

std::vector<Record> recordsOfText(const std::vector<Group>& entity) {
    std::vector<std::string> lines;
    for (const auto& g : entity) {
        if (g.code == "1") {
            lines.emplace_back(g.value);
        } else if (g.code == "3" && !lines.empty()) {
            lines.back() += g.value;
        }
    }
    constexpr std::size_t kHeaderLines = 3;
    std::vector<Record> records;
    Record record;
    for (std::size_t i = kHeaderLines; i < lines.size(); ++i) {
        const std::string line = unscrambled(lines[i]);
        if (line.starts_with("End-of-") || line.starts_with("Begin-of-")) {
            break;
        }
        const std::string_view all{line};
        std::size_t at = 0;
        while (at < all.size()) {
            const auto start = all.find_first_not_of(" \t\r", at);
            if (start == std::string_view::npos) {
                break;
            }
            at = std::min(all.find_first_of(" \t\r", start), all.size());
            const auto word = all.substr(start, at - start);
            if (word == "#") {
                records.push_back(std::exchange(record, {}));
                continue;
            }
            if (word.front() == '$') {
                std::int64_t target = -1;
                std::from_chars(word.data() + 1, word.data() + word.size(), target);
                record.push_back(pointerToken(target));
                continue;
            }
            double number = 0.0;
            const auto read = std::from_chars(word.data(), word.data() + word.size(), number);
            if (read.ec == std::errc{} && read.ptr == word.data() + word.size()) {
                if (!record.empty()) { // not the number of the record, which some write
                    record.push_back({Token::Kind::Number, number, 0, {}});
                }
            } else {
                record.push_back(wordToken(word));
            }
        }
    }
    return records;
}

// ---------------------------------------------------------------------------
// Binary
// ---------------------------------------------------------------------------

class Bytes {
public:
    explicit Bytes(std::string_view data) : data_{data} {}

    [[nodiscard]] bool ok() const noexcept { return ok_; }
    [[nodiscard]] bool atEnd() const noexcept { return !ok_ || at_ >= data_.size(); }

    std::string_view take(std::size_t count) {
        if (!ok_ || count > data_.size() - at_) {
            ok_ = false;
            return {};
        }
        const auto taken = data_.substr(at_, count);
        at_ += count;
        return taken;
    }
    /// Little-endian.
    std::uint64_t whole(std::size_t size) {
        std::uint64_t value = 0;
        const auto bytes = take(size);
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            value |= static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
        }
        return value;
    }
    std::uint8_t byte() { return static_cast<std::uint8_t>(whole(1)); }
    std::int32_t integer() { return static_cast<std::int32_t>(static_cast<std::uint32_t>(whole(4))); }
    double real() { return std::bit_cast<double>(whole(8)); }

private:
    std::string_view data_;
    std::size_t at_{0};
    bool ok_{true};
};

std::vector<Record> recordsOfBinary(std::string_view data) {
    Bytes bytes{data};
    if (!data.starts_with("ACIS BinaryFile") && !data.starts_with("ASM BinaryFile4")) {
        return {};
    }
    // The signature, the version and three counts, then who wrote it, with
    // what and when, the unit and two tolerances.
    (void)bytes.take(15 + 4 * 4);
    for (int i = 0; i < 3; ++i) {
        (void)bytes.byte();
        (void)bytes.take(bytes.byte());
    }
    (void)bytes.take(3 * 9);

    std::vector<Record> records;
    Record record;
    std::string type;
    const auto number = [&](double value) { record.push_back({Token::Kind::Number, value, 0, {}}); };
    while (!bytes.atEnd()) {
        switch (bytes.byte()) {
            case 0x04: // integer
            case 0x15: // one of a list
                number(bytes.integer());
                break;
            case 0x06:
            case 0x17:
                number(bytes.real());
                break;
            case 0x07:
                record.push_back(wordToken(bytes.take(bytes.byte())));
                break;
            case 0x08:
                record.push_back(wordToken(bytes.take(static_cast<std::size_t>(bytes.whole(2)))));
                break;
            case 0x09:
            case 0x12:
                record.push_back(wordToken(bytes.take(static_cast<std::size_t>(bytes.whole(4)))));
                break;
            case 0x0A:
                record.push_back(wordToken("reversed"));
                break;
            case 0x0B:
                record.push_back(wordToken("forward"));
                break;
            case 0x0C:
                record.push_back(pointerToken(bytes.integer()));
                break;
            case 0x0D:
                type += bytes.take(bytes.byte());
                record.push_back(wordToken(std::exchange(type, {})));
                break;
            case 0x0E:
                type += bytes.take(bytes.byte());
                type += '-';
                break;
            case 0x0F:
                record.push_back(wordToken("{"));
                break;
            case 0x10:
                record.push_back(wordToken("}"));
                break;
            case 0x11:
                records.push_back(std::exchange(record, {}));
                break;
            case 0x13:
            case 0x14:
                for (int i = 0; i < 3; ++i) {
                    number(bytes.real());
                }
                break;
            default:
                return bytes.ok() ? std::vector<Record>{} : records;
        }
        if (!record.empty() && record.front().word.starts_with("End-of-")) {
            return records;
        }
    }
    return bytes.ok() ? records : std::vector<Record>{};
}

// ---------------------------------------------------------------------------
// The model
// ---------------------------------------------------------------------------

struct Point3 {
    double x{0.0};
    double y{0.0};
    double z{0.0};

    [[nodiscard]] geo::Vec2 flat() const { return {x, y}; }
};

/// Finds the outlines of the faces. What a pointer means is told by the type
/// of what it points at, so versions that add some do not matter.
class Model {
public:
    explicit Model(std::vector<Record> records) : records_{std::move(records)} {}

    [[nodiscard]] std::optional<geo::Region> region() {
        const auto transform = std::ranges::find_if(records_, [](const Record& r) { return typeOf(r) == "transform"; });
        if (transform != records_.end() && !readTransform(*transform)) {
            return std::nullopt;
        }
        std::vector<geo::Polyline> loops;
        constexpr std::size_t kMostSides = 50000; // each is compared with the others
        std::size_t sides = 0;
        for (const auto& record : records_) {
            if (typeOf(record) == "loop") {
                auto loop = outline(record);
                if (!loop || (sides += loop->vertices.size()) > kMostSides) {
                    return std::nullopt;
                }
                loops.push_back(std::move(*loop));
            }
        }
        auto region = geo::combined(loops, {}, geo::RegionOperation::Union);
        const auto box = region.boundingBox();
        const bool flat = highest_ - lowest_ <= kFlat * (1.0 + std::hypot(box.width(), box.height()));
        return region.loops.empty() || !flat ? std::nullopt : std::optional{std::move(region)};
    }

private:
    [[nodiscard]] static std::string_view typeOf(const Record& record) {
        return record.empty() ? std::string_view{} : std::string_view{record.front().word};
    }

    /// What the record points at first of those whose type ends so.
    [[nodiscard]] std::vector<std::size_t> targets(const Record& record, std::string_view type) const {
        std::vector<std::size_t> found;
        for (const auto& token : record) {
            if (token.kind == Token::Kind::Pointer && token.target < records_.size()
                && typeOf(records_[token.target]).ends_with(type)) {
                found.push_back(token.target);
            }
        }
        return found;
    }

    [[nodiscard]] static bool isReversed(const Record& record) {
        const auto sense = std::ranges::find_if(record, [](const Token& t) { return t.word == "forward" || t.word == "reversed"; });
        return sense != record.end() && sense->word == "reversed";
    }

    /// Those after the last pointer: before are only references and marks.
    [[nodiscard]] static std::vector<double> numbers(const Record& record) {
        std::vector<double> out;
        for (const auto& token : record) {
            if (token.kind == Token::Kind::Pointer) {
                out.clear();
            } else if (token.kind == Token::Kind::Number) {
                out.push_back(token.number);
            }
        }
        return out;
    }

    bool readTransform(const Record& record) {
        auto values = numbers(record);
        if (values.size() < 13 || values.size() > 14) {
            return false;
        }
        // The number of the record may be in front.
        values.erase(values.begin(), values.end() - 13);
        std::copy_n(values.begin(), 12, matrix_.begin());
        for (std::size_t i = 0; i < 9; ++i) {
            matrix_[i] *= values[12];
        }
        return std::ranges::all_of(matrix_, [](double v) { return std::isfinite(v); });
    }

    [[nodiscard]] Point3 turned(double x, double y, double z) const {
        const auto& m = matrix_;
        return {x * m[0] + y * m[3] + z * m[6], x * m[1] + y * m[4] + z * m[7], x * m[2] + y * m[5] + z * m[8]};
    }
    Point3 placed(double x, double y, double z) {
        auto p = turned(x, y, z);
        p = {p.x + matrix_[9], p.y + matrix_[10], p.z + matrix_[11]};
        lowest_ = std::min(lowest_, p.z);
        highest_ = std::max(highest_, p.z);
        return p;
    }

    std::optional<geo::Vec2> vertexAt(std::size_t vertex) {
        const auto point = targets(records_[vertex], "point");
        if (point.empty()) {
            return std::nullopt;
        }
        const auto at = numbers(records_[point.front()]);
        return at.size() >= 3 ? std::optional{placed(at[0], at[1], at[2]).flat()} : std::nullopt;
    }

    std::optional<geo::Polyline> outline(const Record& loop) {
        const auto first = targets(loop, "coedge");
        if (first.empty()) {
            return std::nullopt;
        }
        geo::Polyline out;
        out.closed = true;
        std::size_t at = first.front();
        for (std::size_t steps = 0; steps <= records_.size(); ++steps) {
            const auto& coedge = records_[at];
            const auto edge = targets(coedge, "edge");
            const auto next = targets(coedge, "coedge");
            const auto own = std::ranges::find_if(edge, [&](std::size_t i) { return !typeOf(records_[i]).ends_with("coedge"); });
            if (own == edge.end() || next.empty()) {
                return std::nullopt;
            }
            auto side = sideOf(records_[*own], isReversed(coedge));
            if (!side) {
                return std::nullopt;
            }
            // The end of one is the start of the next.
            out.vertices.insert(out.vertices.end(), side->vertices.begin(), side->vertices.end() - (side->closed ? 0 : 1));
            at = next.front();
            if (at == first.front()) {
                return out;
            }
        }
        return std::nullopt;
    }

    /// An open polyline, or a closed one for a whole curve.
    std::optional<geo::Polyline> sideOf(const Record& edge, bool backwards) {
        const auto curves = targets(edge, "-curve");
        const auto vertices = targets(edge, "vertex");
        if (curves.empty()) {
            return std::nullopt;
        }
        std::optional<geo::Vec2> start;
        std::optional<geo::Vec2> end;
        if (!vertices.empty()) {
            start = vertexAt(vertices.front());
            end = vertexAt(vertices.back());
            if (!start || !end || vertices.size() != 2) {
                return std::nullopt;
            }
        }
        const bool whole = !start || vertices.front() == vertices.back();
        const auto& curve = records_[curves.front()];
        std::optional<geo::Polyline> side;
        if (typeOf(curve) == "straight-curve" && !whole) {
            side.emplace();
            side->vertices = {*start, *end};
        } else if (typeOf(curve) == "ellipse-curve") {
            side = ellipseSide(curve, start, whole ? std::nullopt : end, isReversed(edge));
        } else if (typeOf(curve) == "intcurve-curve") {
            side = splineSide(curve, start, whole ? std::nullopt : end, isReversed(edge));
        }
        if (!side || side->vertices.size() < 2) {
            return std::nullopt;
        }
        if (!whole) {
            side->vertices.front().position = *start;
            side->vertices.back().position = *end;
        }
        return backwards ? reversed(*side) : side;
    }

    static geo::Polyline reversed(const geo::Polyline& line) {
        geo::Polyline out;
        out.closed = line.closed;
        const std::size_t n = line.vertices.size();
        for (std::size_t i = 0; i < n; ++i) {
            // The bulge of a side is with the vertex it starts at.
            const double bulge = i + 1 < n ? line.vertices[n - 2 - i].bulge : line.closed ? line.vertices[n - 1].bulge : 0.0;
            out.vertices.emplace_back(line.vertices[n - 1 - i].position, -bulge);
        }
        return out;
    }

    /// Centre, normal, major axis and ratio.
    std::optional<geo::Polyline> ellipseSide(
        const Record& curve, std::optional<geo::Vec2> start, std::optional<geo::Vec2> end, bool backwards
    ) {
        const auto v = numbers(curve);
        if (v.size() < 10 || !(v[9] > 0.0)) {
            return std::nullopt;
        }
        const auto center = placed(v[0], v[1], v[2]).flat();
        const auto major = turned(v[6], v[7], v[8]);
        const auto minor = turned(
            (v[4] * v[8] - v[5] * v[7]) * v[9], (v[5] * v[6] - v[3] * v[8]) * v[9], (v[3] * v[7] - v[4] * v[6]) * v[9]
        );
        const double a = major.flat().length();
        const double b = minor.flat().length();
        if (std::abs(major.z) + std::abs(minor.z) > kFlat * (1.0 + a) || a <= geo::kDefaultEps || b <= geo::kDefaultEps) {
            return std::nullopt;
        }
        const auto at = [&](double t) { return center + major.flat() * std::cos(t) + minor.flat() * std::sin(t); };
        const auto paramOf = [&](const geo::Vec2& p) {
            const auto d = p - center;
            return std::atan2(d.dot(minor.flat()) / (b * b), d.dot(major.flat()) / (a * a));
        };
        const double from = start ? paramOf(*start) : 0.0;
        double sweep = geo::kTwoPi;
        if (end) {
            sweep = std::fmod(paramOf(*end) - from + (backwards ? 0.0 : 2.0 * geo::kTwoPi), geo::kTwoPi);
            if (backwards) {
                sweep = -std::fmod(from - paramOf(*end) + 2.0 * geo::kTwoPi, geo::kTwoPi);
            }
        } else if (backwards) {
            sweep = -sweep;
        }
        if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(sweep)) {
            return std::nullopt;
        }
        const bool round = geo::isClose(a, b, 1e-9 * (1.0 + a));
        const int pieces = std::max(1, static_cast<int>(std::ceil(std::abs(sweep) / (round ? 0.75 * geo::kPi : 0.2))));
        std::vector<double> params;
        for (int i = 0; i <= pieces; ++i) {
            params.push_back(from + sweep * i / pieces);
        }
        if (!round) {
            params = geo::refinedForArcs(params, 1e-7 * std::max(a, b), at);
            constexpr std::size_t kMostPieces = 1000; // a real ellipse needs fewer than a hundred
            if (params.size() > kMostPieces) {
                return std::nullopt;
            }
        }
        return chain(params, !end, at);
    }

    /// arcChain() wants parameters that grow.
    template <typename PointAt>
    static geo::Polyline chain(std::vector<double> params, bool closed, PointAt at) {
        const double sign = params.back() < params.front() ? -1.0 : 1.0;
        for (auto& u : params) {
            u *= sign;
        }
        return geo::arcChain(std::move(params), {}, closed, [&](double u) { return at(u * sign); });
    }

    /// A NURBS curve: "nubs" or "nurbs", the degree, how it closes, the knots
    /// with their multiplicities, and the control points.
    std::optional<geo::Polyline> splineSide(
        const Record& curve, std::optional<geo::Vec2> start, std::optional<geo::Vec2> end, bool backwards
    ) {
        const auto kind = std::ranges::find_if(curve, [](const Token& t) { return t.word == "nubs" || t.word == "nurbs"; });
        if (kind == curve.end()) {
            return std::nullopt;
        }
        auto at = kind + 1;
        const auto number = [&]() -> double {
            return at != curve.end() && at->kind == Token::Kind::Number ? (at++)->number : std::nan("");
        };
        const double degree = number();
        if (at != curve.end()) {
            ++at; // open, closed or periodic
        }
        const double knotCount = number();
        constexpr double kMostKnots = 1e6;
        if (!(degree >= 1.0 && degree <= geo::Spline::kMaxDegree) || !(knotCount >= 2.0 && knotCount <= kMostKnots)) {
            return std::nullopt;
        }
        geo::Spline spline;
        spline.degree = static_cast<int>(degree);
        for (int i = 0; i < static_cast<int>(knotCount); ++i) {
            const double knot = number();
            const double times = number();
            if (!std::isfinite(knot) || !(times >= 1.0 && times <= degree + 1.0)) {
                return std::nullopt;
            }
            spline.knots.insert(spline.knots.end(), static_cast<std::size_t>(times), knot);
        }
        // ACIS leaves out the first and the last knot.
        spline.knots.insert(spline.knots.begin(), spline.knots.front());
        spline.knots.push_back(spline.knots.back());
        const auto order = static_cast<std::size_t>(spline.degree) + 1;
        if (spline.knots.size() < 2 * order) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < spline.knots.size() - order; ++i) {
            const double x = number();
            const double y = number();
            const double z = number();
            spline.controls.push_back(placed(x, y, z).flat());
            if (kind->word == "nurbs") {
                spline.weights.push_back(number());
            }
        }
        const auto finite = [](const geo::Vec2& p) { return std::isfinite(p.x) && std::isfinite(p.y); };
        if (!std::ranges::all_of(spline.controls, finite) || !spline.isValid()) {
            return std::nullopt;
        }
        spline.closed = geo::areClose(spline.startPoint(), spline.endPoint(), 1e-6);
        backwards = backwards != isReversed(curve);
        std::optional<geo::Spline> piece = spline;
        if (end) {
            double from = spline.closestParam(*start);
            double to = spline.closestParam(*end);
            if (backwards) {
                std::swap(from, to);
            }
            if (!spline.closed && from >= to) {
                return std::nullopt;
            }
            piece = spline.part(from, to);
        } else if (!spline.closed) {
            return std::nullopt;
        }
        if (!piece) {
            return std::nullopt;
        }
        const auto box = piece->boundingBox();
        auto side = piece->toArcsWithin(1e-7 * std::hypot(box.width(), box.height()));
        return backwards ? reversed(side) : side;
    }

    std::vector<Record> records_;
    std::array<double, 12> matrix_{1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0};
    double lowest_{std::numeric_limits<double>::infinity()};
    double highest_{-std::numeric_limits<double>::infinity()};
};

std::string bytesOfHex(std::string_view hex) {
    std::string out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        unsigned value = 0;
        std::from_chars(hex.data() + i, hex.data() + i + 2, value, 16);
        out += static_cast<char>(value);
    }
    return out;
}

/// By the handle of the entity they belong to.
std::map<std::string, std::string, std::less<>> binariesIn(const std::string& dxf) {
    std::map<std::string, std::string, std::less<>> found;
    if (dxf.find("ACDSRECORD") == std::string::npos) {
        return found;
    }
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "ACDSRECORD")) {
            return;
        }
        std::string data;
        for (const auto& g : record) {
            if (g.code == "310") {
                data += bytesOfHex(g.value);
            }
        }
        found.emplace(first(record, "320"), std::move(data));
    });
    return found;
}

} // namespace

std::string regionsAsTexts(const std::string& dxf, std::vector<geo::Region>& found) {
    if (dxf.find("REGION") == std::string::npos) {
        return dxf;
    }
    const auto binaries = binariesIn(dxf);
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        std::optional<geo::Region> region;
        if (isRecord(record, "REGION")) {
            const auto binary = binaries.find(first(record, "5"));
            region = Model{binary != binaries.end() ? recordsOfBinary(binary->second) : recordsOfText(record)}.region();
        }
        const auto own = std::ranges::find_if(record, [](const Group& g) {
            return g.code == "100" && g.value == "AcDbModelerGeometry";
        });
        if (!region || own == record.end()) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        out += group(0, "TEXT");
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0");
        out += group(1, std::string{kMark} + kKind + std::to_string(found.size()));
        found.push_back(std::move(*region));
    });
    return out;
}

std::optional<std::size_t> regionIndex(std::string_view text) {
    return markedIndex(text, kKind);
}

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

std::string regionGroups(const geo::Region& region) {
    // Outlines counter-clockwise and holes clockwise, whichever way it was turned.
    const auto loops = geo::combined(region.loops, {}, geo::RegionOperation::Union).loops;
    struct Face {
        const geo::Polyline* outline;
        std::vector<const geo::Polyline*> loops;
    };
    std::vector<Face> faces;
    for (const auto& loop : loops) {
        if (geo::signedArea(loop) > 0.0) {
            faces.push_back({&loop, {&loop}});
        }
    }
    for (const auto& loop : loops) {
        if (geo::signedArea(loop) > 0.0) {
            continue;
        }
        const auto next = loop.vertices[1 % loop.vertices.size()].position;
        const auto arc = geo::bulgeToArc(loop.vertices[0].position, next, loop.vertices[0].bulge);
        const auto within = arc ? arc->midPoint() : geo::midpoint(loop.vertices[0].position, next);
        Face* around = nullptr;
        for (auto& face : faces) {
            if (geo::isInsideLoops(std::span{face.outline, 1}, within)
                && (around == nullptr || geo::signedArea(*face.outline) < geo::signedArea(*around->outline))) {
                around = &face;
            }
        }
        if (around != nullptr) {
            around->loops.push_back(&loop);
        }
    }

    // Every record starts with its attributes, its number and its pattern: none.
    std::vector<std::string> records{std::string{}};
    const auto reserve = [&] {
        records.emplace_back();
        return records.size() - 1;
    };
    const auto ref = [](std::size_t i) { return i == kNowhere ? std::string{"$-1"} : std::format("${}", i); };
    const auto set = [&](std::size_t i, std::string_view type, const std::string& data) {
        records[i] = std::format("{} $-1 -1 $-1 {} #", type, data);
    };
    const auto place = [](const geo::Vec2& p) { return std::format("{} {} 0", p.x, p.y); };

    std::vector<std::size_t> lumps;
    for (std::size_t i = 0; i < faces.size(); ++i) {
        lumps.push_back(reserve());
    }
    set(0, "body", ref(lumps.empty() ? kNowhere : lumps.front()) + " $-1 $-1");
    for (std::size_t f = 0; f < faces.size(); ++f) {
        const auto shell = reserve();
        const auto face = reserve();
        const auto surface = reserve();
        std::vector<std::size_t> loopRecords;
        for (std::size_t i = 0; i < faces[f].loops.size(); ++i) {
            loopRecords.push_back(reserve());
        }
        set(lumps[f], "lump", std::format("{} {} $0", ref(f + 1 < lumps.size() ? lumps[f + 1] : kNowhere), ref(shell)));
        set(shell, "shell", std::format("$-1 $-1 {} $-1 {}", ref(face), ref(lumps[f])));
        set(face, "face", std::format("$-1 {} {} $-1 {} forward double out", ref(loopRecords.front()), ref(shell), ref(surface)));
        set(surface, "plane-surface", place(faces[f].outline->boundingBox().center()) + " 0 0 1 1 0 0 forward_v I I I I");
        for (std::size_t l = 0; l < loopRecords.size(); ++l) {
            const auto& vertices = faces[f].loops[l]->vertices;
            const std::size_t n = vertices.size();
            // For every side: coedge, edge, curve, its first vertex and point.
            constexpr std::size_t kPerSide = 5;
            const std::size_t base = records.size();
            records.resize(base + kPerSide * n);
            const auto nextLoop = l + 1 < loopRecords.size() ? loopRecords[l + 1] : kNowhere;
            set(loopRecords[l], "loop", std::format("{} {} {}", ref(nextLoop), ref(base), ref(face)));
            for (std::size_t i = 0; i < n; ++i) {
                const std::size_t own = base + kPerSide * i;
                const std::size_t next = base + kPerSide * ((i + 1) % n);
                const std::size_t previous = base + kPerSide * ((i + n - 1) % n);
                const auto a = vertices[i].position;
                const auto b = vertices[(i + 1) % n].position;
                double length = a.distanceTo(b);
                if (const auto arc = geo::bulgeToArc(a, b, vertices[i].bulge)) {
                    length = std::abs(4.0 * std::atan(vertices[i].bulge));
                    set(own + 2, "ellipse-curve", std::format(
                        "{} 0 0 {} {} 1 F 0 F {}", place(arc->center), vertices[i].bulge > 0.0 ? 1 : -1, place(a - arc->center), length
                    ));
                } else {
                    set(own + 2, "straight-curve", std::format("{} {} F 0 F {}", place(a), place((b - a) / length), length));
                }
                set(own, "coedge", std::format(
                    "{} {} $-1 {} forward {} $-1", ref(next), ref(previous), ref(own + 1), ref(loopRecords[l])
                ));
                set(own + 1, "edge", std::format(
                    "{} 0 {} {} {} {} forward @7 unknown", ref(own + 3), ref(next + 3), length, ref(own), ref(own + 2)
                ));
                set(own + 3, "vertex", std::format("{} {}", ref(own + 1), ref(own + 4)));
                set(own + 4, "point", place(a));
            }
        }
    }

    std::string out = group(100, "AcDbModelerGeometry") + group(70, "     1");
    const auto line = [&](std::string_view text) {
        constexpr std::size_t kLongest = 255;
        const std::string all = scrambled(text);
        for (std::size_t at = 0; at < all.size(); at += kLongest) {
            out += group(at == 0 ? 1 : 3, std::string_view{all}.substr(at, kLongest));
        }
    };
    // Version 7.0, one body; millimetres and the usual tolerances.
    line("700 0 1 0 ");
    line("@8 PongoCAD @12 ACIS 32.0 NT @24 Thu Jan  1 00:00:00 2026 ");
    line("1 9.9999999999999995e-007 1e-010 ");
    for (const auto& record : records) {
        line(record);
    }
    line("End-of-ACIS-data");
    return out;
}

} // namespace pongocad::io::dxf
