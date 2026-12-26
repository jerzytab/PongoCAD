#include "DxfLineMarks.hpp"

#include "DxfTables.hpp"

#include <pongocad/io/dxf/DxfText.hpp>

#include <pongocad/core/geometry/Flatten.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

using Path = std::vector<geo::Vec2>;

/// The paths along which the pattern of an object runs.
std::vector<Path> pathsOf(const model::EntityGeometry& geometry, const geo::LinePattern& pattern, double chordError) {
    std::vector<Path> out;
    const auto addPolyline = [&](const geo::Polyline& line) {
        if (pattern.runsThroughCorners()) {
            out.push_back(geo::flattened(line, chordError));
            return;
        }
        for (std::size_t i = 0; i < line.segmentCount(); ++i) {
            out.push_back(geo::flattenedSegment(line, i, chordError));
        }
    };
    std::visit(
        [&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                out.push_back({item.start, item.end});
            } else if constexpr (std::is_same_v<T, geo::Circle>) {
                out.push_back(geo::flattened(geo::Arc{item.center, item.radius, {}, {}}, chordError, true));
            } else if constexpr (std::is_same_v<T, geo::Arc> || std::is_same_v<T, geo::Ellipse> || std::is_same_v<T, geo::Spline>) {
                out.push_back(geo::flattened(item, chordError));
            } else if constexpr (std::is_same_v<T, geo::Polyline>) {
                addPolyline(item);
            }
        },
        geometry
    );
    return out;
}

constexpr std::size_t kMostDashes = 12;

bool isTooLong(const geo::LinePattern& pattern) {
    return pattern.dashes.size() > kMostDashes;
}

/// Do inserts show this mark?
bool isDrawn(const geo::LinePattern& pattern, const geo::LineMark& mark) {
    return !mark.strokes.empty() || (!mark.text.empty() && isTooLong(pattern));
}

/// A mark in a block of its own, one unit being one unit of the pattern.
model::BlockPtr blockOf(std::string name, const geo::LineMark& mark) {
    std::vector<model::Entity> parts;
    for (const auto& stroke : mark.strokes) {
        geo::Polyline line;
        line.closed = mark.filled;
        for (const auto& p : stroke) {
            line.vertices.emplace_back(p, 0.0);
        }
        model::Entity part;
        part.layerId = model::LayerId{1};
        part.color = model::ColorRgb::fromByBlock();
        if (mark.filled) {
            geo::Hatch fill;
            fill.loops = {std::move(line)};
            part.geometry = std::move(fill);
        } else {
            part.geometry = std::move(line);
        }
        parts.push_back(std::move(part));
    }
    if (const auto text = geo::PlacedMark{&mark, {}, {}, 1.0}.text()) {
        model::Entity part;
        part.layerId = model::LayerId{1};
        part.color = model::ColorRgb::fromByBlock();
        part.geometry = *text;
        parts.push_back(std::move(part));
    }
    return model::makeBlock(std::move(name), {}, std::move(parts));
}

class SymbolMaker {
public:
    explicit SymbolMaker(const model::Document& document) : document_{document} {}

    [[nodiscard]] std::vector<model::Entity> symbolsOf(const model::Entity& entity) {
        const auto& linetype = document_.resolveEntityLinetype(entity);
        const double scale = entity.linetypeScale * document_.lineSettings().linetypeScale;
        const double period = geo::patternLength(linetype.pattern.dashes) * scale;
        std::vector<model::Entity> out;
        if (std::ranges::none_of(linetype.pattern.marks, [&](const auto& mark) { return isDrawn(linetype.pattern, mark); }) || !(period > 0.0)) {
            return out;
        }
        for (const auto& path : pathsOf(entity.geometry, linetype.pattern, period * 1e-3)) {
            constexpr double kMostRepeats = 20'000.0; // more would only blacken the line
            if (geo::pathLength(path) / period > kMostRepeats) {
                continue;
            }
            for (const auto& placed : geo::marksAlong(path, linetype.pattern, scale)) {
                if (!isDrawn(linetype.pattern, *placed.mark)) {
                    continue;
                }
                const auto text = placed.text();
                const auto turn = text ? text->rotation : placed.direction; // texts stay readable
                model::Entity insert = entity;
                insert.links = nullptr;
                insert.linetype = model::LinetypeId::continuous();
                insert.linetypeScale = 1.0;
                insert.geometry = model::Insert{block(linetype, *placed.mark), placed.origin, scale, scale, turn.normalizedTwoPi()};
                out.push_back(std::move(insert));
            }
        }
        return out;
    }

    [[nodiscard]] std::vector<model::BlockPtr> blocks() const {
        std::vector<model::BlockPtr> out;
        for (const auto& [mark, block] : blocks_) {
            out.push_back(block);
        }
        return out;
    }

private:
    [[nodiscard]] model::BlockPtr block(const model::Linetype& linetype, const geo::LineMark& mark) {
        auto& known = blocks_[&mark];
        if (!known) {
            const auto index = &mark - linetype.pattern.marks.data();
            known = blockOf(std::format("{}{}_{}", kMarkBlock, linetype.id.value, index + 1), mark);
        }
        return known;
    }

    const model::Document& document_;
    std::map<const geo::LineMark*, model::BlockPtr> blocks_{};
};

double middleOfText(const geo::LineMark& mark) {
    geo::Text text;
    text.height = mark.height;
    text.content = mark.text;
    return text.lineWidth(text.content) / 2.0;
}

/// Which dash a text is written with: the last one that ends before it.
std::size_t dashOf(const geo::LinePattern& pattern, const geo::LineMark& mark) {
    double end = 0.0;
    std::size_t found = pattern.dashes.size() - 1; // from the end of the last one, backwards
    for (std::size_t i = 0; i < pattern.dashes.size(); ++i) {
        end += std::abs(pattern.dashes[i]);
        if (end <= mark.at + 1e-9) {
            found = i;
        }
    }
    return found;
}

double endOf(const geo::LinePattern& pattern, std::size_t dash) {
    return geo::patternLength(std::span{pattern.dashes}.first(dash + 1));
}

/// The numbers of a line of our extended data.
std::vector<double> numbersIn(std::string_view line) {
    std::vector<double> out;
    const std::string copy{line};
    const char* at = copy.c_str();
    char* end = nullptr;
    for (double value = std::strtod(at, &end); end != at; value = std::strtod(at, &end)) {
        out.push_back(value);
        at = end;
    }
    return out;
}

double number(std::string_view value) {
    return std::strtod(std::string{value}.c_str(), nullptr);
}

} // namespace

bool isMarkBlock(std::string_view name) noexcept {
    return name.starts_with(kMarkBlock) || name.starts_with(kOldMarkBlock);
}

std::optional<model::Document> withSymbolsOfLines(const model::Document& document) {
    SymbolMaker maker{document};
    std::vector<model::Entity> added;
    for (const auto& entity : document.entities()) {
        std::ranges::move(maker.symbolsOf(entity), std::back_inserter(added));
    }
    auto blocks = document.blocks();
    for (auto& block : blocks) {
        auto parts = block->entities;
        for (const auto& part : block->entities) {
            std::ranges::move(maker.symbolsOf(part), std::back_inserter(parts));
        }
        if (parts.size() != block->entities.size()) {
            block = model::makeBlock(block->name, block->base, std::move(parts), block->traits);
        }
    }
    const auto own = maker.blocks();
    if (own.empty()) {
        return std::nullopt;
    }
    auto out = document;
    blocks.insert(blocks.begin(), own.begin(), own.end());
    out.setBlocks(std::move(blocks));
    std::uint64_t next = 1;
    for (const auto& entity : document.entities()) {
        next = std::max(next, entity.id.value + 1);
    }
    for (auto& entity : added) {
        entity.id = model::EntityId{next++};
        entity.drawKey = 0;
        entity.ordered = false;
    }
    out.restoreEntities(added);
    return out;
}

std::vector<double> writtenDashes(const geo::LinePattern& pattern) {
    auto out = pattern.dashes;
    if (isTooLong(pattern)) {
        std::size_t part = 1;
        while (part <= kMostDashes
               && (out.size() % part != 0 || !std::ranges::equal(out.begin() + static_cast<std::ptrdiff_t>(part), out.end(), out.begin(), out.end() - static_cast<std::ptrdiff_t>(part)))) {
            ++part;
        }
        if (part <= kMostDashes) {
            out.resize(part);
        } else {
            out = {geo::patternLength(out)};
        }
    }
    if (out.size() == 1) {
        out.push_back(0.0); // a line whole but for its symbols
    }
    return out;
}

std::string dashGroups(const geo::LinePattern& pattern, std::size_t index, std::string_view style) {
    const auto its = std::ranges::find_if(pattern.marks, [&](const geo::LineMark& mark) {
        return !mark.text.empty() && dashOf(pattern, mark) == index; // there can be only one
    });
    if (its == pattern.marks.end() || style.empty() || isTooLong(pattern)) {
        return " 74\n     0\n";
    }
    // 2 is a text and 8 keeps it readable.
    return std::format(
        " 74\n    10\n 75\n     0\n340\n{}\n 46\n{}\n 50\n0.0\n 44\n{}\n 45\n{}\n  9\n{}\n", style, its->height,
        its->at - endOf(pattern, index) - middleOfText(*its), its->offset - its->height / 2.0, textFromPlain(its->text)
    );
}

std::string patternData(const geo::LinePattern& pattern) {
    if (pattern.marks.empty() && !isTooLong(pattern)) {
        return {};
    }
    std::string out = std::format("1001\n{}\n1000\nLINETYPE{}\n", kTableApplication, pattern.fromEnds ? " ENDS" : "");
    const auto line = [&](std::string_view kind, const std::vector<double>& numbers) {
        // A text of extended data has at most 255 characters.
        constexpr std::size_t kMost = 8;
        for (std::size_t i = 0; i < numbers.size(); i += kMost) {
            out += std::format("1000\n{}", i == 0 ? kind : "+");
            for (std::size_t j = i; j < std::min(i + kMost, numbers.size()); ++j) {
                out += std::format(" {}", numbers[j]);
            }
            out += '\n';
        }
    };
    line("D", pattern.dashes);
    for (const auto& mark : pattern.marks) {
        if (!mark.text.empty()) {
            line("T", {mark.at, mark.offset, mark.height});
            out += std::format("1000\n={}\n", textFromPlain(mark.text));
            continue;
        }
        line(mark.filled ? "F" : "S", {mark.at, mark.offset});
        for (const auto& stroke : mark.strokes) {
            std::vector<double> numbers;
            for (const auto& p : stroke) {
                numbers.push_back(p.x);
                numbers.push_back(p.y);
            }
            line("P", numbers);
        }
    }
    return out;
}

void RawLinetype::read(std::string_view code, std::string_view value) {
    if (code == "2") {
        name = value;
    } else if (code == "49") {
        elements_.push_back({.length = number(value)});
    } else if (code == "1001") {
        ours_ = isOurApplication(value);
    } else if (code == "1000" && ours_ && !value.empty()) {
        const char kind = value.front();
        const auto numbers = numbersIn(value.substr(1));
        auto& marks = own_.marks;
        const auto addPoints = [&] {
            for (std::size_t i = 0; i + 1 < numbers.size() && !marks.empty() && !marks.back().strokes.empty(); i += 2) {
                marks.back().strokes.back().push_back({numbers[i], numbers[i + 1]});
            }
        };
        if (value.starts_with("LINETYPE")) {
            own_.fromEnds = value.ends_with("ENDS");
        } else if (kind == 'D' || (kind == '+' && marks.empty())) {
            own_.dashes.insert(own_.dashes.end(), numbers.begin(), numbers.end());
        } else if ((kind == 'T' || kind == 'F' || kind == 'S') && numbers.size() >= 2) {
            marks.push_back({.at = numbers[0], .offset = numbers[1], .text = {}, .height = numbers.size() > 2 ? numbers[2] : 0.0});
            marks.back().filled = kind == 'F';
        } else if (kind == '=' && !marks.empty()) {
            marks.back().text = plainFromText(value.substr(1));
        } else if (kind == 'P' && !marks.empty()) {
            marks.back().strokes.emplace_back();
            addPoints();
        } else if (kind == '+') {
            addPoints();
        }
    } else if (!elements_.empty() && !ours_) {
        auto& element = elements_.back();
        if (code == "74") {
            element.flags = std::atoi(std::string{value}.c_str());
        } else if (code == "46") {
            element.height = number(value);
        } else if (code == "44") {
            element.x = number(value);
        } else if (code == "45") {
            element.y = number(value);
        } else if (code == "9") {
            element.text = plainFromText(value);
        }
    }
}

std::optional<geo::LinePattern> RawLinetype::pattern() const {
    const auto isWhole = [](const geo::LineMark& mark) {
        return mark.text.empty() ? !mark.strokes.empty() && std::ranges::all_of(mark.strokes, [](const auto& s) { return s.size() > 1; })
                                 : mark.height > 0.0;
    };
    if (!own_.dashes.empty() && std::ranges::all_of(own_.marks, isWhole)) {
        return own_;
    }
    geo::LinePattern out;
    double end = 0.0;
    for (const auto& element : elements_) {
        out.dashes.push_back(element.length);
        end += std::abs(element.length);
        constexpr int kText = 2;
        if ((element.flags & kText) != 0 && !element.text.empty() && element.height > 0.0) {
            geo::LineMark mark{.at = 0.0, .offset = element.y + element.height / 2.0, .text = element.text, .height = element.height};
            mark.at = end + element.x + middleOfText(mark);
            out.marks.push_back(std::move(mark));
        }
    }
    const double period = geo::patternLength(out.dashes);
    if (out.marks.empty() || !(period > 0.0)) {
        return std::nullopt;
    }
    for (auto& mark : out.marks) {
        mark.at -= std::floor(mark.at / period) * period;
    }
    return out;
}

} // namespace pongocad::io::dxf
