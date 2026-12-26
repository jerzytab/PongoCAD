#include "DxfImages.hpp"

#include "DxfRecords.hpp"

#include <pongocad/core/geometry/Outline.hpp>

#include <cstdlib>
#include <utility>

namespace pongocad::io::dxf {

namespace geo = core::geometry;

// Pixels are counted from the upper left one, and 0,0 is its middle.
constexpr double kMiddle = 0.5;

std::unordered_map<std::uint64_t, core::model::InsertClip> imageClipsIn(const std::string& dxf) {
    std::unordered_map<std::uint64_t, core::model::InsertClip> out;
    if (!dxf.contains("AcDbRasterImage")) {
        return out;
    }
    const auto real = [](std::string_view text) { return std::strtod(std::string{text}.c_str(), nullptr); };
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "IMAGE")) {
            return;
        }
        const double wide = real(first(record, "13"));
        const double high = real(first(record, "23"));
        const bool inverted = trimmed(first(record, "290")) == "1"; // hides what is inside
        if (!(wide > 0.0) || !(high > 0.0) || inverted) {
            return;
        }
        core::model::InsertClip clip;
        for (const auto& g : record) {
            if (g.code == "14") {
                clip.outline.push_back({(real(g.value) + kMiddle) / wide, 0.0});
            } else if (g.code == "24" && !clip.outline.empty()) {
                clip.outline.back().y = 1.0 - (real(g.value) + kMiddle) / high;
            }
        }
        if (clip.outline.size() == 2) {
            const auto a = clip.outline[0];
            const auto b = clip.outline[1];
            const auto box = geo::BoundingBox::fromTwoPoints(a, b);
            constexpr double kClose = 1e-6;
            if (geo::areClose(box.min, {0.0, 0.0}, kClose) && geo::areClose(box.max, {1.0, 1.0}, kClose)) {
                return;
            }
            clip.outline = {a, {b.x, a.y}, b, {a.x, b.y}};
        } else if (clip.outline.size() > 3 && geo::areClose(clip.outline.front(), clip.outline.back())) {
            clip.outline.pop_back();
        }
        clip.on = trimmed(first(record, "280")) != "0";
        if (!geo::isSimpleOutline(clip.outline)) {
            return;
        }
        out.emplace(handleIn(record), std::move(clip));
    });
    return out;
}

std::vector<std::uint64_t> firstHandlesOfBlocks(const std::string& dxf) {
    std::vector<std::uint64_t> out;
    bool begun = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (std::exchange(begun, isRecord(record, "BLOCK"))) {
            out.push_back(isRecord(record, "ENDBLK") ? 0 : handleIn(record));
        }
    });
    return out;
}

std::string imageClipGroups(const core::model::RasterImage& image) {
    const auto corner = [&](const geo::Vec2& p) {
        return group(14, std::format("{}", p.x * image.pixelsWide - kMiddle))
            + group(24, std::format("{}", (1.0 - p.y) * image.pixelsHigh - kMiddle));
    };
    if (!image.clip.isSet()) {
        return group(71, "1") + group(91, "2") + corner({0.0, 1.0}) + corner({1.0, 0.0});
    }
    std::string out = group(71, "2") + group(91, std::to_string(image.clip.outline.size() + 1));
    for (const auto& p : image.clip.outline) {
        out += corner(p);
    }
    return out + corner(image.clip.outline.front());
}

std::string imageVariables(const core::model::ImageSettings& settings, const std::string& handle) {
    return group(0, "RASTERVARIABLES") + group(5, handle) + group(330, "C") + group(100, "AcDbRasterVariables") + group(90, "0")
        + group(70, std::to_string(static_cast<int>(settings.imageFrames))) + group(71, settings.draft ? "0" : "1") + group(72, "1");
}

std::string imageVariablesClass() {
    return group(0, "CLASS") + group(1, "RASTERVARIABLES") + group(2, "AcDbRasterVariables") + group(3, "ISM") + group(90, "0")
        + group(91, "1") + group(280, "0") + group(281, "0");
}

std::string imageClasses(std::size_t images, std::size_t files) {
    const auto one = [](std::string_view record, std::string_view name, std::size_t count, std::string_view isEntity) {
        return group(0, "CLASS") + group(1, record) + group(2, name) + group(3, "ISM") + group(90, "0")
            + group(91, std::to_string(count)) + group(280, "0") + group(281, isEntity);
    };
    return one("IMAGEDEF", "AcDbRasterImageDef", files, "0") + one("IMAGEDEF_REACTOR", "AcDbRasterImageDefReactor", images, "0")
        + one("IMAGE", "AcDbRasterImage", images, "1");
}

} // namespace pongocad::io::dxf
