#include <pongocad/ui/DrawingVersion.hpp>

#include "CodeColors.hpp"

#include <pongocad/ui/DrawingHistory.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <algorithm>
#include <functional>
#include <iterator>

namespace pongocad::ui {

VersionList allVersions(const QString& path) {
    VersionList out;
    const auto add = [&](std::expected<std::vector<DrawingVersion>, QString> some) {
        if (some) {
            std::ranges::move(*some, std::back_inserter(out.versions));
        } else {
            out.troubles << some.error();
        }
    };
    if (!isScriptFile(path)) {
        add(DrawingHistory{path}.versions());
    }
    if (canHaveVersions(path)) {
        add(drawingVersions(path));
    }
    std::ranges::stable_sort(out.versions, std::ranges::greater{}, &DrawingVersion::date);
    return out;
}

std::expected<LoadedDrawing, QString> loadAnyVersion(const QString& path, const DrawingVersion& version) {
    return version.commit.isEmpty() ? DrawingHistory{path}.load(version) : loadVersion(path, version);
}

} // namespace pongocad::ui
