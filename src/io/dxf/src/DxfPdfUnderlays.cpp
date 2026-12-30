#include "DxfPdfUnderlays.hpp"

#include "DxfObjects.hpp"
#include "WholeNumber.hpp"

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace pongocad::io::dxf {

namespace geo = core::geometry;
using core::model::RasterImage;

namespace {

constexpr char kKind = 'P';
constexpr std::string_view kSubclass = "AcDbUnderlayReference";
constexpr std::string_view kDictionaryName = "ACAD_PDFDEFINITIONS";
constexpr geo::Vec2 kA4{210.0 / 25.4, 297.0 / 25.4};

enum Flag { kClipped = 1, kShown = 2, kAdjusted = 8 };

/// A page of a file.
using Page = std::pair<std::string, int>;

int integer(std::string_view text) {
    return wholeOf<int>(number(text));
}

// Contrast is 20-100 there and 100 is as in the file; the fade ends at 80.
int writtenContrast(int contrast) {
    return std::clamp(contrast * 2, 20, 100);
}
int writtenFade(int fade) {
    return std::min(fade, 80);
}

// Reading ---------------------------------------------------------------------

/// What PongoCAD has added; `image` has what other programs could change since.
void readOwn(const std::vector<Group>& record, RawPdfUnderlay& out) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "1001" && g.value == kPdfApplication; });
    if (begin == record.end()) {
        return;
    }
    std::vector<double> sizes;
    std::vector<int> numbers;
    for (auto g = begin + 1; g != record.end() && g->code != "1001"; ++g) {
        if (g->code == "1040") {
            sizes.push_back(number(g->value));
        } else if (g->code == "1070") {
            numbers.push_back(std::clamp(integer(g->value), 0, 100));
        }
    }
    if (sizes.size() == 2 && sizes[0] > 0.0 && sizes[1] > 0.0) {
        out.size = geo::Vec2{sizes[0], sizes[1]};
    }
    if (numbers.size() == 4) {
        out.image.brightness = numbers[0];
        if (writtenContrast(numbers[1]) == out.image.contrast * 2) {
            out.image.contrast = numbers[1];
        }
        if (writtenFade(numbers[2]) == out.image.fade) {
            out.image.fade = numbers[2];
        }
        out.image.transparent = numbers[3] != 0;
    }
}

std::optional<RawPdfUnderlay> underlayOf(const std::vector<Group>& record, const std::map<std::uint64_t, Page>& pages) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == kSubclass; });
    const std::vector<Group> own{begin, std::find_if(begin, record.end(), [](const Group& g) { return g.code == "1001"; })};
    const auto page = pages.find(handleOf(first(own, "340")));
    if (page == pages.end()) {
        return std::nullopt;
    }
    const auto real = [&](std::string_view code, double usual) {
        const auto value = first(own, code);
        return value.empty() ? usual : number(value);
    };
    RawPdfUnderlay out;
    auto& image = out.image;
    image.file = page->second.first;
    image.page = page->second.second;
    image.position = {real("10", 0.0), real("20", 0.0)};
    const auto turn = geo::Angle::fromDegrees(real("50", 0.0));
    image.u = geo::Vec2{real("41", 1.0), 0.0}.rotated(turn);
    image.v = geo::Vec2{0.0, real("42", 1.0)}.rotated(turn);
    if (real("230", 1.0) < 0.0) { // seen from below: x goes the other way
        image.position.x = -image.position.x;
        image.u.x = -image.u.x;
        image.v.x = -image.v.x;
    }
    image.contrast = std::clamp(wholeOf<int>(real("281", 100.0)), 20, 100) / 2;
    image.fade = std::clamp(wholeOf<int>(real("282", 0.0)), 0, 100);
    for (const auto& g : own) {
        if (g.code == "11") {
            image.clip.outline.push_back({number(g.value), 0.0});
        } else if (g.code == "21" && !image.clip.outline.empty()) {
            image.clip.outline.back().y = number(g.value);
        }
    }
    auto& outline = image.clip.outline;
    if (outline.size() == 2) {
        const auto a = outline[0];
        const auto b = outline[1];
        outline = {a, {b.x, a.y}, b, {a.x, b.y}};
    } else if (outline.size() > 3 && geo::areClose(outline.front(), outline.back())) {
        outline.pop_back();
    }
    // AutoCAD leaves out values that are usual.
    image.clip.on = (wholeOf<int>(real("280", kClipped | kShown | kAdjusted)) & kClipped) != 0;
    if (!geo::isSimpleOutline(outline)) {
        image.clip = {};
    }
    readOwn(record, out);
    return out;
}

// Writing ---------------------------------------------------------------------

geo::Vec2 inchesOf(const RasterImage& image) {
    return {image.pixelsWide / RasterImage::kPagePixelsPerInch, image.pixelsHigh / RasterImage::kPagePixelsPerInch};
}

std::string whole(int code, int value) {
    return group(code, std::to_string(value));
}

/// A skewed one, as in a block stretched one way, gets straight corners: the format has no others.
std::string underlayGroups(const RasterImage& image, std::uint64_t definition) {
    const auto size = inchesOf(image);
    const int flags = (image.isClipped() ? kClipped : 0) | kShown | (image.transparent ? kAdjusted : 0);
    std::string out = group(100, kSubclass) + group(340, hex(definition)) + point(10, image.position)
        + group(41, image.width() / size.x) + group(42, image.u.normalized().cross(image.v) / size.y) + group(43, 1.0)
        + group(50, image.rotation().degrees()) + whole(280, flags) + whole(281, writtenContrast(image.contrast))
        + whole(282, writtenFade(image.fade));
    for (const auto& p : image.clip.outline) {
        out += group(11, p.x * size.x) + group(21, p.y * size.y);
    }
    return out;
}

std::string ownGroups(const RasterImage& image) {
    const auto size = inchesOf(image);
    return group(1001, kPdfApplication) + group(1040, size.x) + group(1040, size.y) + whole(1070, image.brightness)
        + whole(1070, image.contrast) + whole(1070, image.fade) + whole(1070, image.transparent ? 1 : 0);
}

std::string classRecord(std::string_view record, std::string_view name, int flags, std::size_t count, bool isEntity) {
    return group(0, "CLASS") + group(1, record) + group(2, name) + group(3, "ObjectDBX Classes") + whole(90, flags)
        + group(91, std::to_string(count)) + group(280, "0") + group(281, isEntity ? "1" : "0");
}

/// The dictionary with the definitions, and them. The first handle is that of the dictionary.
std::string definitions(
    const std::vector<Page>& pages, std::uint64_t firstHandle, std::string_view root,
    const std::function<std::string(const std::string&)>& encoded
) {
    std::string out = dictionary(hex(firstHandle), root, false);
    std::string records;
    std::set<std::string> names;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const auto& [file, page] = pages[i];
        const auto handle = hex(firstHandle + 1 + i);
        const auto name = std::format("{} - {}", file.substr(file.find_last_of('/') + 1), page);
        auto unique = name;
        for (int other = 2; !names.insert(unique).second; ++other) { // the same name in another folder
            unique = std::format("{} ({})", name, other);
        }
        out += group(3, encoded(unique)) + group(350, handle);
        records += group(0, "PDFDEFINITION") + group(5, handle) + group(330, hex(firstHandle)) + group(100, "AcDbUnderlayDefinition")
            + group(1, encoded(file)) + group(2, std::to_string(page));
    }
    return out + records;
}

} // namespace

std::string pdfUnderlaysAsTexts(
    const std::string& dxf, std::vector<RawPdfUnderlay>& found, const std::function<std::string(std::string_view)>& decoded
) {
    if (!dxf.contains("PDFDEFINITION")) {
        return dxf;
    }
    std::map<std::uint64_t, Page> pages; // by handles of their definitions
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "PDFDEFINITION")) {
            pages.emplace(handleIn(record), Page{decoded(first(record, "1")), std::max(integer(first(record, "2")), 1)});
        }
    });
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const bool ours = isRecord(record, "PDFUNDERLAY") || isRecord(record, "PDFREFERENCE");
        auto underlay = ours ? underlayOf(record, pages) : std::nullopt;
        if (!underlay) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        out += group(0, "TEXT");
        const auto own = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == kSubclass; });
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0") + group(1, pdfUnderlayMark(found.size()));
        for (auto g = std::ranges::find(own, record.end(), "1001", &Group::code); g != record.end(); ++g) {
            out += g->source; // data and links of the object
        }
        found.push_back(std::move(*underlay));
    });
    return out;
}

void givePageSize(RawPdfUnderlay& underlay, std::optional<geo::Vec2> size) {
    if (!size || !(size->x > 0.0) || !(size->y > 0.0)) {
        size = underlay.size.value_or(kA4);
    }
    auto& image = underlay.image;
    image.u = image.u * size->x;
    image.v = image.v * size->y;
    image.pixelsWide = RasterImage::pagePixels(size->x);
    image.pixelsHigh = RasterImage::pagePixels(size->y);
    for (auto& p : image.clip.outline) {
        p = {p.x / size->x, p.y / size->y};
    }
}

std::string pdfUnderlayMark(std::size_t index) {
    return std::string{kMark} + kKind + std::to_string(index);
}

std::optional<std::size_t> pdfUnderlayIndex(std::string_view text) {
    return markedIndex(text, kKind);
}

std::string withPdfUnderlays(
    std::string dxf, const std::vector<const RasterImage*>& underlays, const std::function<std::string(const std::string&)>& encoded
) {
    if (underlays.empty()) {
        return dxf;
    }
    std::vector<Page> pages;
    for (const auto* image : underlays) {
        if (const Page page{image->file, image->page}; !std::ranges::contains(pages, page)) {
            pages.push_back(page);
        }
    }
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 16);
    std::uint64_t firstHandle = 0;
    std::string_view section;
    std::string root; // the handle of the first dictionary, which holds the others
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            section = first(record, "2");
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            out += definitions(pages, firstHandle, root, encoded);
        } else if (isRecord(record, "ENDSEC") && section == "CLASSES") {
            out += classRecord("PDFDEFINITION", "AcDbPdfDefinition", 1153, pages.size(), false)
                + classRecord("PDFUNDERLAY", "AcDbPdfReference", 4095, underlays.size(), true);
        }
        const auto index = isRecord(record, "TEXT") ? pdfUnderlayIndex(first(record, "1")) : std::nullopt;
        if (index && *index < underlays.size()) {
            const auto& image = *underlays[*index];
            const auto page = std::ranges::find(pages, Page{image.file, image.page}) - pages.begin();
            out += group(0, "PDFUNDERLAY");
            const auto own = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbText"; });
            for (auto g = record.begin() + 1; g != own; ++g) {
                out += g->source;
            }
            out += underlayGroups(image, firstHandle + 1 + static_cast<std::uint64_t>(page));
            for (auto g = std::ranges::find(own, record.end(), "1001", &Group::code); g != record.end(); ++g) {
                out += g->source;
            }
            out += ownGroups(image);
            return;
        }
        bool seed = false;
        for (const auto& g : record) {
            if (seed && g.code == "5") {
                firstHandle = handleOf(g.value);
                out += group(5, hex(firstHandle + 1 + pages.size()));
            } else {
                out += g.source;
            }
            seed = g.code == "9" && g.value == "$HANDSEED";
        }
        if (section == "OBJECTS" && root.empty() && isRecord(record, "DICTIONARY")) {
            root = first(record, "5");
            out += group(3, kDictionaryName) + group(350, hex(firstHandle));
        }
    });
    return out;
}

} // namespace pongocad::io::dxf
