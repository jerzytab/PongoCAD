#include "DxfReferences.hpp"

#include "DxfRecords.hpp"

#include <microcad/core/geometry/Outline.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <optional>
#include <span>

namespace microcad::io::dxf {

namespace geo = core::geometry;

namespace {

constexpr std::string_view kFilters = "ACAD_FILTER";
constexpr std::string_view kSpatial = "SPATIAL";

std::uint64_t handle(std::string_view text) {
    std::uint64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return value;
}

double real(std::string_view text) {
    return std::strtod(std::string{text}.c_str(), nullptr);
}

/// Three rows of four numbers, of which a flat drawing needs six.
struct Matrix {
    double a, b, x, c, d, y;

    explicit Matrix(std::span<const double> m) : a{m[0]}, b{m[1]}, x{m[3]}, c{m[4]}, d{m[5]}, y{m[7]} {}
    [[nodiscard]] double scale() const noexcept { return a * d - b * c; }
    [[nodiscard]] geo::Vec2 apply(const geo::Vec2& p) const noexcept {
        return {a * p.x + b * p.y + x, c * p.x + d * p.y + y};
    }
    [[nodiscard]] geo::Vec2 undo(const geo::Vec2& p) const noexcept {
        const geo::Vec2 q{p.x - x, p.y - y};
        return {(d * q.x - b * q.y) / scale(), (a * q.y - c * q.x) / scale()};
    }
};

std::optional<core::model::InsertClip> clipOf(const std::vector<Group>& record) {
    core::model::InsertClip clip;
    std::vector<double> numbers;
    for (const auto& g : record) {
        if (g.code == "10") {
            clip.outline.push_back({real(g.value), 0.0});
        } else if (g.code == "20" && !clip.outline.empty()) {
            clip.outline.back().y = real(g.value);
        } else if (g.code == "71") {
            clip.on = trimmed(g.value) != "0";
        } else if (g.code == "40") {
            numbers.push_back(real(g.value));
        }
    }
    // Before the matrices there may be the distance of a front plane. The first
    // one leads from the drawing into the block, the second one from the
    // drawing to the plane of the outline.
    if (numbers.size() < 24) {
        return std::nullopt;
    }
    const auto matrices = std::span{numbers}.last(24);
    const Matrix toBlock{matrices.first(12)};
    const Matrix toOutline{matrices.last(12)};
    if (std::abs(toBlock.scale()) < 1e-18 || std::abs(toOutline.scale()) < 1e-18) {
        return std::nullopt;
    }
    if (clip.outline.size() == 2) {
        const auto a = clip.outline[0];
        const auto b = clip.outline[1];
        clip.outline = {a, {b.x, a.y}, b, {a.x, b.y}};
    }
    for (auto& p : clip.outline) {
        p = toBlock.apply(toOutline.undo(p));
    }
    if (clip.outline.size() > 3 && geo::areClose(clip.outline.front(), clip.outline.back())) {
        clip.outline.pop_back();
    }
    return geo::isSimpleOutline(clip.outline) ? std::optional{std::move(clip)} : std::nullopt;
}

} // namespace

std::vector<std::pair<std::string, std::string>> referencesIn(const std::string& dxf) {
    std::vector<std::pair<std::string, std::string>> out;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        constexpr int kReference = 4;
        constexpr int kOverlay = 8;
        if (!isRecord(record, "BLOCK") || (std::atoi(std::string{first(record, "70")}.c_str()) & (kReference | kOverlay)) == 0) {
            return;
        }
        if (const auto path = first(record, "1"); !path.empty()) {
            out.emplace_back(first(record, "2"), path);
        }
    });
    return out;
}

std::string stylesOnTheirOwn(const std::string& dxf) {
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 64);
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const bool table = isRecord(record, "LTYPE") || isRecord(record, "STYLE") || isRecord(record, "DIMSTYLE");
        const bool styled = record.front().value.ends_with("DIMENSION") || isRecord(record, "LEADER") || isRecord(record, "TOLERANCE");
        for (const auto& g : record) {
            // 6: a line type, 7: a text style, 3: a dimension style.
            const bool name = (table && g.code == "2") || (styled && g.code == "3") || g.code == "6" || g.code == "7";
            const auto bar = name ? g.source.find('|') : std::string_view::npos;
            if (bar == std::string_view::npos) {
                out += g.source;
            } else {
                out.append(g.source.substr(0, bar)).append("$0$").append(g.source.substr(bar + 1));
            }
        }
    });
    return out;
}

std::unordered_map<std::uint64_t, core::model::InsertClip> clipsIn(const std::string& dxf) {
    std::unordered_map<std::uint64_t, core::model::InsertClip> out;
    if (!dxf.contains("SPATIAL_FILTER")) {
        return out;
    }
    std::vector<std::pair<std::uint64_t, std::uint64_t>> inserts; // with their dictionaries
    std::unordered_map<std::uint64_t, std::uint64_t> next;        // the one entry that matters, by dictionary
    std::unordered_map<std::uint64_t, core::model::InsertClip> clips;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const auto own = handle(first(record, "5"));
        if (isRecord(record, "INSERT")) {
            for (std::size_t i = 0; i + 1 < record.size(); ++i) {
                if (record[i].code == "102" && record[i].value == "{ACAD_XDICTIONARY") {
                    inserts.emplace_back(own, handle(record[i + 1].value));
                }
            }
        } else if (isRecord(record, "DICTIONARY")) {
            for (std::size_t i = 0; i + 1 < record.size(); ++i) {
                if (record[i].code == "3" && (record[i].value == kFilters || record[i].value == kSpatial)) {
                    next[own] = handle(record[i + 1].value);
                }
            }
        } else if (isRecord(record, "SPATIAL_FILTER")) {
            if (auto clip = clipOf(record)) {
                clips.emplace(own, std::move(*clip));
            }
        }
    });
    for (const auto& [insert, dictionary] : inserts) {
        const auto filters = next.find(dictionary);
        const auto spatial = filters != next.end() ? next.find(filters->second) : next.end();
        const auto clip = spatial != next.end() ? clips.find(spatial->second) : clips.end();
        if (clip != clips.end()) {
            out.emplace(insert, clip->second);
        }
    }
    return out;
}

std::string clipLink(std::uint64_t first) {
    return "102\n{ACAD_XDICTIONARY\n360\n" + std::format("{:X}", first) + "\n102\n}\n";
}

std::string clipObjects(const core::model::InsertClip& clip, std::uint64_t first, std::string_view insert) {
    const auto hex = [](std::uint64_t value) { return std::format("{:X}", value); };
    const auto dictionary = [&](std::uint64_t self, std::string_view parent, std::string_view key) {
        return group(0, "DICTIONARY") + group(5, hex(self)) + group(330, parent) + group(100, "AcDbDictionary") + group(280, "1")
            + group(281, "1") + group(3, key) + group(360, hex(self + 1));
    };
    std::string out = dictionary(first, insert, kFilters) + dictionary(first + 1, hex(first), kSpatial);
    out += group(0, "SPATIAL_FILTER") + group(5, hex(first + 2)) + group(330, hex(first + 1)) + group(100, "AcDbFilter")
        + group(100, "AcDbSpatialFilter") + group(70, std::to_string(clip.outline.size()));
    for (const auto& p : clip.outline) {
        out += group(10, std::format("{}", p.x)) + group(20, std::format("{}", p.y));
    }
    out += group(210, "0.0") + group(220, "0.0") + group(230, "1.0") + group(11, "0.0") + group(21, "0.0") + group(31, "0.0");
    out += group(71, clip.on ? "1" : "0") + group(72, "0") + group(73, "0");
    // The outline is in the block already.
    constexpr std::array kUnit{"1.0", "0.0", "0.0", "0.0", "0.0", "1.0", "0.0", "0.0", "0.0", "0.0", "1.0", "0.0"};
    for (int matrix = 0; matrix < 2; ++matrix) {
        for (const auto* number : kUnit) {
            out += group(40, number);
        }
    }
    return out;
}

std::string clipClass(std::size_t clips) {
    return group(0, "CLASS") + group(1, "SPATIAL_FILTER") + group(2, "AcDbSpatialFilter") + group(3, "ObjectDBX Classes") + group(90, "0")
        + group(91, std::to_string(clips)) + group(280, "0") + group(281, "0");
}

} // namespace microcad::io::dxf
