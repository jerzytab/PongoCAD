#include <microcad/core/commands/WidePipes.hpp>

#include "SignObjects.hpp"

#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>
#include <variant>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

std::optional<int> wholeNumber(std::string_view text) {
    constexpr std::size_t kMostDigits = 5;
    int value = 0;
    const auto* end = text.data() + text.size();
    if (text.empty() || text.size() > kMostDigits || text.front() == '-' || std::from_chars(text.data(), end, value).ptr != end) {
        return std::nullopt;
    }
    return value;
}

struct PipeSign {
    const model::Entity* line{nullptr};
    const geo::LinePattern* pattern{nullptr};
    const geo::LineMark* mark{nullptr};
};

/// The pointers live as long as `sign`.
std::optional<PipeSign> pipeSignOf(const model::Document& sign) {
    const auto block = signBlock(sign);
    if (!block || block->traits.sign != model::SignKind::Line || block->entities.size() != 1
        || !std::holds_alternative<geo::Polyline>(block->entities.front().geometry)) {
        return std::nullopt;
    }
    const auto& line = block->entities.front();
    const auto& pattern = sign.resolveEntityLinetype(line).pattern;
    if (pattern.marks.size() != 1 || pattern.marks.front().text.empty() || !geo::isZero(pattern.marks.front().offset)) {
        return std::nullopt;
    }
    return PipeSign{&line, &pattern, &pattern.marks.front()};
}

/// Edges have the dashes of the line without the gap for its text.
model::LinetypeId edgeLinetype(model::Document& objects, const geo::LinePattern& pattern) {
    if (pattern.dashes.size() < 4) {
        return model::LinetypeId::continuous(); // only that gap
    }
    const std::vector dashes{pattern.dashes[0], pattern.dashes[1]};
    const auto name = std::format("Kreski {:g}-{:g}", std::abs(dashes[0]), std::abs(dashes[1]));
    const auto* known = objects.findLinetypeByName(name);
    return known != nullptr ? known->id : objects.defineLinetype(name, "", geo::LinePattern{dashes});
}

/// Where to repeat a text along the path: in the middle of straight stretches,
/// so that it does not run into an edge at a bend.
std::vector<geo::PlacedMark> textsAlong(const geo::Polyline& path, const geo::LineMark& mark, double period, double scale) {
    std::vector<geo::PlacedMark> out;
    std::optional<geo::PlacedMark> longest;
    double longestLength = 0.0;
    double sinceLast = period;
    geo::Text text;
    text.height = mark.height * scale;
    text.content = mark.text;
    const double needed = text.lineWidth(text.content);
    for (std::size_t i = 0; i < path.segmentCount(); ++i) {
        const auto a = path.vertices[i].position;
        const auto b = path.vertices[(i + 1) % path.vertices.size()].position;
        const double length = a.distanceTo(b);
        if (geo::areClose(a, b)) {
            continue;
        }
        const auto at = [&](double part) { return geo::PlacedMark{&mark, a + (b - a) * part, (b - a).angle(), scale}; };
        if (length > longestLength) {
            longestLength = length;
            longest = at(0.5);
        }
        const double repeats = std::floor(length / period);
        if (length < needed || (repeats < 1.0 && sinceLast + length / 2.0 < period)) {
            sinceLast += length;
            continue;
        }
        const double count = std::max(repeats, 1.0);
        for (double k = 0.5; k < count; k += 1.0) {
            out.push_back(at(k / count));
        }
        sinceLast = length / count / 2.0;
    }
    if (out.empty() && longest) {
        out.push_back(*longest);
    }
    return out;
}

} // namespace

std::optional<PipeSize> parsePipeSize(std::string_view line) {
    const auto slash = line.find('/');
    const auto first = wholeNumber(line.substr(0, slash));
    const auto second = slash == std::string_view::npos ? first : wholeNumber(line.substr(slash + 1));
    if (!first || !second || (slash != std::string_view::npos && (*first == 0 || *second == 0))) {
        return std::nullopt;
    }
    return PipeSize{static_cast<double>(*second), *second == 0 ? std::string{} : std::string{line}};
}

std::string withPipeSize(const std::string& text, const PipeSize& size) {
    const auto end = std::min(text.find_first_of(" -"), text.size());
    const auto letter = text.substr(0, end).find_last_not_of("0123456789/");
    const auto from = letter == std::string::npos ? end : letter + 1;
    return text.substr(0, from) + size.text + text.substr(end);
}

std::optional<double> widePipeFrom(const model::Document& sign) {
    const auto pipe = pipeSignOf(sign);
    return pipe ? std::optional{pipe->mark->height * pipe->line->linetypeScale} : std::nullopt;
}

std::vector<geo::Polyline> pipeEdges(const geo::Polyline& path, double width) {
    auto out = detail::beside(path, width / 2.0);
    auto right = detail::beside(path, -width / 2.0);
    if (out.empty() || right.empty()) {
        return {};
    }
    std::ranges::move(right, std::back_inserter(out));
    return out;
}

std::expected<model::Document, std::string> widePipeAlong(
    const model::Document& sign, const geo::Polyline& path, double width, double scale, const model::Document& drawing
) {
    const auto pipe = pipeSignOf(sign);
    if (!pipe) {
        return std::unexpected{"This sign is not a line with a label."};
    }
    auto edges = pipeEdges(path, width);
    if (edges.empty()) {
        return std::unexpected{"The pipe is too wide for these bends."};
    }
    detail::SignObjects out{sign, scale, drawing};
    auto part = *pipe->line;
    part.linetype = edgeLinetype(out.objects, *pipe->pattern);
    for (auto& edge : edges) {
        out.add(part, std::move(edge));
    }
    part.linetype = model::LinetypeId::continuous();
    const double size = scale * part.linetypeScale;
    for (const auto& placed : textsAlong(path, *pipe->mark, geo::patternLength(pipe->pattern->dashes) * size, size)) {
        out.add(part, *placed.text());
    }
    return std::move(out.objects);
}

} // namespace microcad::core::commands
