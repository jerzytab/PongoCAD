#include <microcad/io/patterns/PatternFile.hpp>

#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/core/geometry/Text.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

namespace microcad::io::patterns {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

std::string_view trimmed(std::string_view s) {
    constexpr std::string_view kBlank = " \t\r\n";
    const auto from = s.find_first_not_of(kBlank);
    return from == std::string_view::npos ? std::string_view{} : s.substr(from, s.find_last_not_of(kBlank) - from + 1);
}

std::string upper(std::string_view s) {
    std::string out{s};
    std::ranges::transform(out, out.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return out;
}

std::optional<double> number(std::string_view s) {
    s = trimmed(s);
    if (s.starts_with('+')) {
        s.remove_prefix(1);
    }
    double value = 0.0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    constexpr double kLargest = 1e9;
    if (error != std::errc{} || end != s.data() + s.size() || !std::isfinite(value) || std::abs(value) > kLargest) {
        return std::nullopt;
    }
    return value;
}

/// Commas inside quotes and brackets do not divide.
std::vector<std::string_view> fields(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t from = 0;
    bool quoted = false;
    int brackets = 0;
    for (std::size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || (s[i] == ',' && !quoted && brackets == 0)) {
            out.push_back(trimmed(s.substr(from, i - from)));
            from = i + 1;
        } else if (s[i] == '"') {
            quoted = !quoted;
        } else if (!quoted) {
            brackets += s[i] == '[' ? 1 : s[i] == ']' ? -1 : 0;
        }
    }
    while (!out.empty() && out.back().empty()) {
        out.pop_back(); // a comma at the end
    }
    return out;
}

struct Definition {
    std::string name;
    std::string description;
    std::vector<std::string_view> lines;
};

std::vector<Definition> definitions(std::string_view text) {
    constexpr std::string_view kMark = "\xEF\xBB\xBF";
    if (text.starts_with(kMark)) {
        text.remove_prefix(kMark.size());
    }
    std::vector<Definition> out;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = trimmed(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.empty() || line.front() == ';') {
            continue;
        }
        if (line.front() == '*') {
            const auto comma = line.find(',');
            out.push_back({
                std::string{trimmed(line.substr(1, comma == std::string_view::npos ? comma : comma - 1))},
                std::string{comma == std::string_view::npos ? std::string_view{} : trimmed(line.substr(comma + 1))}, {}
            });
        } else if (!out.empty()) {
            // A remark may follow, but not a semicolon of a text.
            bool quoted = false;
            const auto remark = std::ranges::find_if(line, [&](char c) {
                quoted = quoted != (c == '"');
                return c == ';' && !quoted;
            });
            out.back().lines.push_back(trimmed(line.substr(0, static_cast<std::size_t>(remark - line.begin()))));
        }
    }
    return out;
}

/// "[...]" after a dash: a text or a shape.
bool addMark(LinetypeEntry& entry, std::string_view inside, double at, const FindShape& findShape) {
    const auto parts = fields(inside);
    if (parts.size() < 2 || parts[0].empty()) {
        return false;
    }
    double size = 1.0;
    double turn = 0.0;
    geo::Vec2 shift{};
    for (std::size_t i = 2; i < parts.size(); ++i) {
        const auto equals = parts[i].find('=');
        if (equals == std::string_view::npos) {
            return false;
        }
        const std::string key = upper(trimmed(parts[i].substr(0, equals)));
        auto text = trimmed(parts[i].substr(equals + 1));
        double unit = 1.0; // degrees
        if ((key == "R" || key == "A" || key == "U") && !text.empty()) {
            const char last = upper(text.substr(text.size() - 1)).front();
            if (last == 'D' || last == 'R' || last == 'G') {
                unit = last == 'R' ? 180.0 / geo::kPi : last == 'G' ? 0.9 : 1.0;
                text.remove_suffix(1);
            }
        }
        const auto value = number(text);
        if (!value) {
            return false;
        }
        if (key == "S") {
            size = *value;
        } else if (key == "X") {
            shift.x = *value;
        } else if (key == "Y") {
            shift.y = *value;
        } else if (key == "R" || key == "A" || key == "U") {
            turn = *value * unit;
        }
    }
    if (!(size > 0.0)) {
        return false;
    }
    geo::LineMark mark;
    if (parts[0].front() == '"') {
        if (parts[0].size() < 2 || parts[0].back() != '"') {
            return false;
        }
        mark.text = parts[0].substr(1, parts[0].size() - 2);
        if (trimmed(mark.text).empty()) {
            return true;
        }
        mark.height = size;
        // Here a text is known by its middle, there by the lower left corner.
        geo::Text measured;
        measured.height = size;
        measured.content = mark.text;
        mark.at = at + shift.x + measured.lineWidth(mark.text) / 2.0;
        mark.offset = shift.y + size / 2.0;
    } else {
        const std::string file{parts[1]};
        const auto* shape = findShape ? findShape(file, upper(parts[0])) : nullptr;
        if (shape == nullptr) {
            entry.missing = file;
            return true;
        }
        const auto angle = geo::Angle::fromDegrees(turn);
        for (const auto& stroke : *shape) {
            auto& line = mark.strokes.emplace_back();
            for (const auto& p : stroke) {
                line.push_back((p * size).rotated(angle));
            }
        }
        if (mark.strokes.empty()) {
            return true;
        }
        mark.at = at + shift.x;
        mark.offset = shift.y;
    }
    entry.linetype.pattern.marks.push_back(std::move(mark));
    return true;
}

std::optional<LinetypeEntry> linetypeOf(const Definition& definition, const FindShape& findShape) {
    std::string whole;
    for (const auto line : definition.lines) {
        whole += line;
    }
    const auto parts = fields(whole);
    if (definition.name.empty() || parts.size() < 2 || upper(parts[0]) != "A") {
        return std::nullopt;
    }
    LinetypeEntry entry;
    entry.linetype.name = definition.name;
    entry.linetype.description = definition.description;
    auto& pattern = entry.linetype.pattern;
    double at = 0.0;
    for (std::size_t i = 1; i < parts.size(); ++i) {
        const auto part = parts[i];
        if (part.starts_with('[')) {
            if (!part.ends_with(']') || !addMark(entry, part.substr(1, part.size() - 2), at, findShape)) {
                return std::nullopt;
            }
            continue;
        }
        const auto dash = number(part);
        if (!dash) {
            return std::nullopt;
        }
        pattern.dashes.push_back(*dash);
        at += std::abs(*dash);
    }
    constexpr double kShortest = 1e-9;
    if (!(at > kShortest)) {
        return std::nullopt;
    }
    for (auto& mark : pattern.marks) {
        mark.at -= std::floor(mark.at / at) * at;
    }
    return entry;
}

std::optional<geo::HatchPattern> hatchOf(const Definition& definition) {
    geo::HatchPattern pattern{definition.name, definition.description, {}};
    for (const auto text : definition.lines) {
        std::vector<double> values;
        for (const auto field : fields(text)) {
            const auto value = number(field);
            if (!value) {
                return std::nullopt;
            }
            values.push_back(*value);
        }
        if (values.empty()) {
            continue;
        }
        constexpr std::size_t kBeforeDashes = 5;
        if (values.size() < kBeforeDashes) {
            return std::nullopt;
        }
        pattern.lines.push_back(
            {geo::Angle::fromDegrees(values[0]), {values[1], values[2]}, {values[3], values[4]},
             {values.begin() + kBeforeDashes, values.end()}}
        );
    }
    return definition.name.empty() || pattern.lines.empty() ? std::nullopt : std::optional{std::move(pattern)};
}

/// Adds the item, or puts it in place of the one with the same name.
template <typename Item, typename Name>
void put(std::vector<Item>& items, Item item, Name name) {
    const auto same = std::ranges::find_if(items, [&](const Item& other) { return upper(name(other)) == upper(name(item)); });
    if (same != items.end()) {
        *same = std::move(item);
    } else {
        items.push_back(std::move(item));
    }
}

} // namespace

LinetypeFile readLinetypes(std::string_view text, const FindShape& findShape) {
    LinetypeFile out;
    for (const auto& definition : definitions(text)) {
        if (auto entry = linetypeOf(definition, findShape)) {
            put(out.linetypes, std::move(*entry), [](const LinetypeEntry& e) { return e.linetype.name; });
        } else {
            out.broken.push_back(definition.name);
        }
    }
    return out;
}

HatchFile readHatchPatterns(std::string_view text) {
    HatchFile out;
    for (const auto& definition : definitions(text)) {
        if (upper(definition.name) == "SOLID") {
            continue;
        }
        if (auto pattern = hatchOf(definition)) {
            put(out.patterns, std::move(*pattern), [](const geo::HatchPattern& p) { return p.name; });
        } else {
            out.broken.push_back(definition.name);
        }
    }
    return out;
}

std::string writeHatchPatterns(std::span<const geo::HatchPattern> patterns) {
    std::string out;
    for (const auto& pattern : patterns) {
        std::string description = pattern.description;
        std::ranges::replace(description, '\n', ' ');
        out += std::format("*{}, {}\n", pattern.name, description);
        for (const auto& line : pattern.lines) {
            out += std::format("{}, {},{}, {},{}", line.angle.degrees(), line.base.x, line.base.y, line.offset.x, line.offset.y);
            for (const double dash : line.dashes) {
                out += std::format(", {}", dash);
            }
            out += '\n';
        }
    }
    return out;
}

void scale(geo::LinePattern& pattern, double factor) {
    for (double& dash : pattern.dashes) {
        dash *= factor;
    }
    for (auto& mark : pattern.marks) {
        mark.at *= factor;
        mark.offset *= factor;
        mark.height *= factor;
        for (auto& stroke : mark.strokes) {
            for (auto& p : stroke) {
                p = p * factor;
            }
        }
    }
}

void scale(geo::HatchPattern& pattern, double factor) {
    for (auto& line : pattern.lines) {
        line.base = line.base * factor;
        line.offset = line.offset * factor;
        for (double& dash : line.dashes) {
            dash *= factor;
        }
    }
}

} // namespace microcad::io::patterns
