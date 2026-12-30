#include "DwgCopy.hpp"

#include "DwgFile.hpp"
#include "Translated.hpp"

#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QTemporaryDir>

#include <array>
#include <system_error>
#include <variant>

namespace pongocad::ui {

namespace {

namespace model = core::model;

using Counts = std::array<std::size_t, std::variant_size_v<model::EntityGeometry>>;

/// In the order of the kinds in EntityGeometry.
QStringList kindNames() {
    return {tl("Line"), tl("Circle"), tl("Arc"), tl("Polyline"), tl("Point"), tl("Ellipse"), tl("Text"), tl("Dimension"), tl("Leader"), tl("Table"),
            tl("Hatch"), tl("Spline"), QStringLiteral("Region"), tl("Construction line"), tl("Block"), tl("Viewport"), tl("Image"), tl("Multiline")};
}

Counts countsOf(const model::Document& document) {
    Counts out{};
    const auto count = [&](const std::vector<model::Entity>& entities) {
        for (const auto& entity : entities) {
            ++out[entity.geometry.index()];
        }
    };
    count(document.entities());
    for (const auto& block : document.blocks()) {
        if (!block->name.starts_with('*')) { // programs make those up anew
            count(block->entities);
        }
    }
    return out;
}

QStringList differences(const model::Document& wanted, const model::Document& saved) {
    const auto names = kindNames();
    const auto there = countsOf(saved);
    const auto here = countsOf(wanted);
    QStringList out;
    for (std::size_t i = 0; i < here.size(); ++i) {
        if (here[i] != there[i]) {
            out << tl("%1: %2 of %3").arg(names.at(static_cast<qsizetype>(i))).arg(there[i]).arg(here[i]);
        }
    }
    if (saved.layers().size() < wanted.layers().size()) {
        out << tl("%1: %2 of %3").arg(tl("Layers")).arg(saved.layers().size()).arg(wanted.layers().size());
    }
    return out;
}

/// Next to the old file, then in its place: it stays whole if this fails.
bool putInPlace(const std::filesystem::path& from, const std::filesystem::path& to) {
    auto fresh = to;
    fresh += ".tmp";
    std::error_code ec;
    std::filesystem::remove(fresh, ec);
    std::filesystem::copy_file(from, fresh, ec);
    if (!ec) {
        std::filesystem::rename(fresh, to, ec);
    }
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(fresh, ignored);
    }
    return !ec;
}

} // namespace

std::expected<QStringList, QString> saveDwgCopy(const model::Document& document, const std::filesystem::path& path) {
    const QTemporaryDir folder;
    const auto dxf = toPath(folder.filePath(QStringLiteral("copy.dxf")));
    if (auto written = io::dxf::makeDxfWriter()->writeFileForDwg(document, dxf); !written) {
        return std::unexpected{QString::fromStdString(written.error().message)};
    }
    const auto dwg = dxfAsDwg(toQString(dxf), folder.path());
    if (!dwg) {
        return std::unexpected{dwg.error()};
    }
    // Both by the same reader, so what differs was lost on the way.
    const auto wanted = io::dxf::makeDxfReader()->readFile(dxf);
    const QTemporaryDir back;
    const auto again = dwgAsDxf(*dwg, back.path());
    const auto saved = again ? io::dxf::makeDxfReader()->readFile(toPath(*again)) : std::unexpected{io::dxf::DxfError{}};
    if (!wanted || !saved) {
        return std::unexpected{tl("The DWG file came out wrong and was not saved. Save the drawing as .dxf, which AutoCAD opens too.")};
    }
    if (!putInPlace(toPath(*dwg), path)) {
        return std::unexpected{tl("The file cannot be written. It may be open in another program.")};
    }
    return differences(wanted->document, saved->document);
}

} // namespace pongocad::ui
