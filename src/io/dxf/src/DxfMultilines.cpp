#include "DxfMultilines.hpp"

#include "DxfObjects.hpp"
#include "WholeNumber.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Names.hpp>
#include <pongocad/io/dxf/AciColors.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace pongocad::io::dxf {

namespace geo = core::geometry;
namespace model = core::model;
using model::ColorRgb;
using model::Multiline;
using model::MultilineCap;
using model::MultilineStyle;

namespace {

constexpr char kKind = 'L';
constexpr std::string_view kSubclass = "AcDbMline";
constexpr std::string_view kStyleSubclass = "AcDbMlineStyle";
constexpr std::string_view kDictionaryName = "ACAD_MLINESTYLE";

enum StyleFlag { kFill = 1, kJoints = 2, kStartLine = 16, kStartInner = 32, kStartOuter = 64, kEndLine = 256, kEndInner = 512, kEndOuter = 1024 };
enum LineFlag { kHasVertices = 1, kClosed = 2, kNoStartCap = 4, kNoEndCap = 8 };

constexpr int kByLayer = 256;
constexpr int kByBlock = 0;

int integer(std::string_view text) {
    return wholeOf<int>(number(text));
}

auto partBegin(const std::vector<Group>& record, std::string_view name) {
    return std::ranges::find_if(record, [&](const Group& g) { return g.code == "100" && g.value == name; });
}

// Reading ---------------------------------------------------------------------

ColorRgb colorOf(int aci) {
    return aci == kByLayer ? ColorRgb::fromByLayer() : aci == kByBlock ? ColorRgb::fromByBlock() : aciToRgb(aci);
}

ColorRgb trueColorOf(int value) {
    const auto channel = [&](int shift) { return static_cast<std::uint8_t>((value >> shift) & 0xff); };
    return {channel(16), channel(8), channel(0)};
}

std::optional<RawMultilineStyle> styleOf(
    const std::vector<Group>& record, const std::function<std::string(std::string_view)>& decoded
) {
    RawMultilineStyle out;
    auto& style = out.style;
    style.elements.clear();
    int flags = 0;
    ColorRgb fill = ColorRgb::fromByLayer();
    for (auto g = partBegin(record, kStyleSubclass); g != record.end(); ++g) {
        const bool inElement = !style.elements.empty();
        if (g->code == "2") {
            style.name = decoded(g->value);
        } else if (g->code == "3") {
            style.description = decoded(g->value);
        } else if (g->code == "70") {
            flags = integer(g->value);
        } else if (g->code == "51" || g->code == "52") {
            const double angle = std::clamp(number(g->value), MultilineCap::kLeastAngle, MultilineCap::kMostAngle);
            (g->code == "51" ? style.start : style.end).angle = angle;
        } else if (g->code == "49") {
            style.elements.push_back({number(g->value)});
            out.linetypes.emplace_back("BYLAYER");
        } else if (g->code == "62" || g->code == "420") {
            const auto color = g->code == "62" ? colorOf(integer(g->value)) : trueColorOf(integer(g->value));
            (inElement ? style.elements.back().color : fill) = color;
        } else if (g->code == "6" && inElement) {
            out.linetypes.back() = decoded(g->value);
        } else if (g->code == "1001") {
            break;
        }
    }
    if (style.name.empty() || style.elements.empty() || style.elements.size() > MultilineStyle::kMostElements) {
        return std::nullopt;
    }
    if (model::sameName(style.name, MultilineStyle{}.name)) {
        style.name = MultilineStyle{}.name; // AutoCAD writes it in capitals
    }
    const auto has = [&](int flag) { return (flags & flag) != 0; };
    style.start.line = has(kStartLine);
    style.start.innerArcs = has(kStartInner);
    style.start.outerArc = has(kStartOuter);
    style.end.line = has(kEndLine);
    style.end.innerArcs = has(kEndInner);
    style.end.outerArc = has(kEndOuter);
    style.joints = has(kJoints);
    if (has(kFill)) {
        style.fill = fill;
    }
    return out;
}

/// What is known of one vertex.
struct Vertex {
    geo::Vec2 direction{};
    geo::Vec2 miter{};
    std::vector<std::vector<double>> parameters{}; ///< of every element
};

/// `parameters`: the distance across, then where drawing starts and stops.
void addCuts(const std::vector<double>& parameters, std::size_t segment, std::size_t element, std::vector<model::MultilineCut>& cuts) {
    double at = 0.0;
    bool drawn = false;
    for (std::size_t i = 1; i < parameters.size(); ++i) {
        const double next = std::max(parameters[i], 0.0);
        drawn = !drawn;
        if (drawn && next > at + geo::kDefaultEps) {
            cuts.push_back({segment, element, at, next});
        }
        at = next;
    }
    if (!drawn) {
        cuts.push_back({segment, element, at, std::nullopt});
    }
}

/// The distances tell the side, whatever the normal of the object.
bool isOtherSide(const Multiline& line, const Vertex& vertex) {
    std::size_t farthest = 0;
    for (std::size_t e = 1; e < line.style.elements.size(); ++e) {
        if (std::abs(line.offsetOf(e)) > std::abs(line.offsetOf(farthest))) {
            farthest = e;
        }
    }
    if (vertex.parameters.size() <= farthest || vertex.parameters[farthest].empty()) {
        return false;
    }
    const double across = vertex.parameters[farthest].front() * vertex.miter.dot(vertex.direction.perpCcw());
    return across * line.offsetOf(farthest) < 0.0;
}

std::optional<Multiline> multilineOf(const std::vector<Group>& record, const RawMultilines& known) {
    const auto begin = partBegin(record, kSubclass);
    const std::vector<Group> own(begin, record.end());
    if (own.empty()) {
        return std::nullopt;
    }
    Multiline out;
    std::vector<Vertex> vertices;
    double length = 0.0; // of the point being read
    for (const auto& g : own) {
        if (g.code == "1001") {
            break;
        }
        const double value = number(g.value);
        if (g.code == "11") {
            length = value;
        } else if (g.code == "21") {
            out.points.emplace_back(length, value);
            vertices.emplace_back();
        } else if (vertices.empty()) {
            continue;
        } else if (g.code == "12") {
            vertices.back().direction.x = value;
        } else if (g.code == "22") {
            vertices.back().direction.y = value;
        } else if (g.code == "13") {
            vertices.back().miter.x = value;
        } else if (g.code == "23") {
            vertices.back().miter.y = value;
        } else if (g.code == "74") {
            vertices.back().parameters.emplace_back();
        } else if (g.code == "41" && !vertices.back().parameters.empty()) {
            vertices.back().parameters.back().push_back(value);
        }
    }
    const int flags = integer(first(own, "71"));
    out.closed = (flags & kClosed) != 0 && out.points.size() > 2;
    out.startCap = (flags & kNoStartCap) == 0;
    out.endCap = (flags & kNoEndCap) == 0;
    out.scale = number(first(own, "40"));
    out.align = static_cast<model::MultilineAlign>(std::clamp(integer(first(own, "70")), 0, 2));

    const auto name = first(own, "2");
    const auto style = std::ranges::find_if(known.styles, [&](const auto& s) { return model::sameName(s.style.name, name); });
    if (style == known.styles.end() || out.points.size() < 2 || geo::isZero(out.scale)
        || static_cast<std::size_t>(integer(first(own, "73"))) != style->style.elements.size()) {
        return std::nullopt;
    }
    out.style = style->style;
    if (isOtherSide(out, vertices.front())) {
        out.scale = -out.scale;
    }
    for (std::size_t i = 0; i < out.segmentCount(); ++i) {
        const auto& elements = vertices[i].parameters;
        for (std::size_t e = 0; e < std::min(elements.size(), out.style.elements.size()); ++e) {
            addCuts(elements[e], i, e, out.cuts);
        }
    }
    return out;
}

// Writing ---------------------------------------------------------------------

/// AutoCAD keeps the elements of a style from the greatest offset.
std::vector<std::size_t> writtenOrder(const MultilineStyle& style) {
    std::vector<std::size_t> out(style.elements.size());
    std::iota(out.begin(), out.end(), std::size_t{0});
    std::ranges::stable_sort(out, std::ranges::greater{}, [&](std::size_t e) { return style.elements[e].offset; });
    return out;
}

std::string flag(int code, int value) {
    return group(code, std::to_string(value));
}

std::string colorGroups(const ColorRgb& color) {
    if (color.byLayer || color.byBlock) {
        return flag(62, color.byLayer ? kByLayer : kByBlock);
    }
    auto out = flag(62, nearestAci(color));
    if (!isAciColor(color)) {
        out += flag(420, (color.r << 16) | (color.g << 8) | color.b);
    }
    return out;
}

std::string oneLine(std::string text) {
    std::ranges::replace_if(text, [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return text;
}

std::string styleRecord(const model::Document& document, const MultilineStyle& style, std::uint64_t handle, std::uint64_t owner) {
    const auto capFlags = [](const MultilineCap& cap, int line, int inner, int outer) {
        return (cap.line ? line : 0) | (cap.innerArcs ? inner : 0) | (cap.outerArc ? outer : 0);
    };
    const int flags = (style.fill ? kFill : 0) | (style.joints ? kJoints : 0)
        | capFlags(style.start, kStartLine, kStartInner, kStartOuter) | capFlags(style.end, kEndLine, kEndInner, kEndOuter);
    std::string out = group(0, "MLINESTYLE") + group(5, hex(handle)) + group(330, hex(owner)) + group(100, kStyleSubclass)
        + group(2, oneLine(style.name)) + flag(70, flags) + group(3, oneLine(style.description))
        + colorGroups(style.fill.value_or(ColorRgb::fromByLayer())) + group(51, style.start.angle)
        + group(52, style.end.angle) + group(71, std::to_string(style.elements.size()));
    for (const auto e : writtenOrder(style)) {
        const auto& element = style.elements[e];
        const auto* linetype = document.findLinetype(element.linetype);
        out += group(49, element.offset) + colorGroups(element.color) + group(6, linetype != nullptr ? linetype->name : "BYLAYER");
    }
    return out;
}

/// Where the element is drawn, in distances from its start; nothing after a
/// start: up to the end.
std::string drawnGroups(const Multiline& line, const Multiline::Segment& segment, std::size_t index, std::size_t element) {
    const double start = segment.startSlant * line.offsetOf(element);
    const double end = segment.length + segment.endSlant * line.offsetOf(element);
    std::string values;
    std::size_t count = 0;
    const auto add = [&](double value) {
        values += group(41, value);
        ++count;
    };
    add(line.offsetOf(element) * std::hypot(1.0, segment.startSlant));
    for (const auto& [from, to] : line.drawnParts(segment, index, element)) {
        add(geo::isClose(from, start) ? 0.0 : from - start);
        if (!geo::isClose(to, end)) {
            add(to - start);
        }
    }
    return group(74, std::to_string(count)) + values + group(75, "0");
}

std::string multilineGroups(const Multiline& line, std::uint64_t style) {
    const auto segments = line.segments();
    const auto order = writtenOrder(line.style);
    const int flags = kHasVertices | (line.closed ? kClosed : 0) | (line.startCap ? 0 : kNoStartCap) | (line.endCap ? 0 : kNoEndCap);
    std::string out = group(100, kSubclass) + group(2, oneLine(line.style.name)) + group(340, hex(style)) + group(40, line.scale)
        + flag(70, static_cast<int>(line.align)) + flag(71, flags) + group(72, std::to_string(line.points.size()))
        + group(73, std::to_string(order.size())) + point(10, line.points.front()) + group(210, 0.0) + group(220, 0.0)
        + group(230, 1.0);
    for (std::size_t i = 0; i < line.points.size(); ++i) {
        const bool last = i >= segments.size(); // the end of an open one
        const auto& segment = last ? segments.back() : segments[i];
        const double slant = last ? segment.endSlant : segment.startSlant;
        out += point(11, line.points[i]) + point(12, segment.direction)
            + point(13, (segment.normal() + segment.direction * slant).normalized());
        for (const auto e : order) {
            out += last ? group(74, "2") + group(41, line.offsetOf(e) * std::hypot(1.0, slant)) + group(41, 0.0) + group(75, "0")
                        : drawnGroups(line, segment, i, e);
        }
    }
    return out;
}

} // namespace

std::string multilinesAsTexts(
    const std::string& dxf, RawMultilines& found, const std::function<std::string(std::string_view)>& decoded
) {
    if (!dxf.contains(kStyleSubclass)) {
        return dxf;
    }
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "MLINESTYLE")) {
            if (auto style = styleOf(record, decoded)) {
                found.styles.push_back(std::move(*style));
            }
        } else if (isRecord(record, "SECTION") && found.current.empty()) {
            const auto variable = std::ranges::find_if(record, [](const Group& g) { return g.code == "9" && g.value == "$CMLSTYLE"; });
            if (variable != record.end() && variable + 1 != record.end()) {
                found.current = decoded((variable + 1)->value);
            }
        }
    });
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        auto line = isRecord(record, "MLINE") ? multilineOf(record, found) : std::nullopt;
        if (!line) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        out += group(0, "TEXT");
        const auto own = partBegin(record, kSubclass);
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0") + group(1, multilineMark(found.lines.size()));
        found.lines.push_back(std::move(*line));
    });
    return out;
}

std::string multilineMark(std::size_t index) {
    return std::string{kMark} + kKind + std::to_string(index);
}

std::optional<std::size_t> multilineIndex(std::string_view text) {
    return markedIndex(text, kKind);
}

std::size_t multilineHandles(const model::Document& document, std::size_t lines) {
    const model::MultilineStyles usual;
    const auto& table = document.multilineStyles();
    return lines == 0 && table == usual ? 0 : table.styles.size() + 1;
}

std::string withMultilines(
    std::string dxf, const model::Document& document, const std::vector<const Multiline*>& lines, std::uint64_t firstHandle
) {
    if (multilineHandles(document, lines.size()) == 0) {
        return dxf;
    }
    const auto& styles = document.multilineStyles().styles;
    const auto handleOfStyle = [&](std::string_view name) {
        const auto it = std::ranges::find_if(styles, [&](const auto& s) { return model::sameName(s.name, name); });
        return firstHandle + 1 + static_cast<std::uint64_t>(it != styles.end() ? it - styles.begin() : 0);
    };
    std::string out;
    out.reserve(dxf.size());
    bool inObjects = false;
    std::string_view root; // the handle of the first dictionary, which holds the others
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            inObjects = first(record, "2") == "OBJECTS";
        } else if (inObjects && isRecord(record, "ENDSEC")) {
            out += dictionary(hex(firstHandle), root, false);
            for (const auto& style : styles) {
                out += group(3, oneLine(style.name)) + group(350, hex(handleOfStyle(style.name)));
            }
            for (const auto& style : styles) {
                out += styleRecord(document, style, handleOfStyle(style.name), firstHandle);
            }
        }
        const auto index = isRecord(record, "TEXT") ? multilineIndex(first(record, "1")) : std::nullopt;
        if (!index || *index >= lines.size()) {
            for (const auto& g : record) {
                out += g.source;
            }
            if (inObjects && root.empty() && isRecord(record, "DICTIONARY")) {
                root = first(record, "5");
                out += group(3, kDictionaryName) + group(350, hex(firstHandle));
            }
            return;
        }
        const auto& line = *lines[*index];
        out += group(0, "MLINE");
        const auto own = partBegin(record, "AcDbText");
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += multilineGroups(line, handleOfStyle(line.style.name));
        for (auto g = std::ranges::find(own, record.end(), "1001", &Group::code); g != record.end(); ++g) {
            out += g->source;
        }
    });
    return out;
}

} // namespace pongocad::io::dxf
