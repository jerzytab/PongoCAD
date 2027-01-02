#include "DwgCopy.hpp"

#include "DwgFile.hpp"
#include "LongWork.hpp"
#include "Translated.hpp"

#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>

#include <algorithm>
#include <array>
#include <system_error>
#include <utility>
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

const QString kWrittenKey = QStringLiteral("files/writtenDwg"); ///< fingerprints of the files, the last one first

/// Empty for a file that is not there.
QString fingerprint(const QString& path) {
    QFile file{path};
    QCryptographicHash hash{QCryptographicHash::Sha256};
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? QString::fromLatin1(hash.result().toHex()) : QString{};
}

void rememberAsOwn(const QString& path) {
    constexpr qsizetype kMost = 200;
    auto written = QSettings{}.value(kWrittenKey).toStringList();
    written.prepend(fingerprint(path));
    written.removeDuplicates();
    QSettings{}.setValue(kWrittenKey, written.first(std::min(written.size(), kMost)));
}

/// Where the file is kept: empty when there is nothing to keep.
std::expected<QString, QString> keepOriginal(const std::filesystem::path& path) {
    const QFileInfo file{toQString(path)};
    if (!file.exists() || isOwnDwg(path)) {
        return QString{};
    }
    const auto print = fingerprint(file.filePath());
    for (int i = 1;; ++i) {
        const auto number = i > 1 ? QStringLiteral(" %1").arg(i) : QString{};
        const auto kept = file.dir().filePath(file.completeBaseName() + tl(" - original") + number + QStringLiteral(".dwg"));
        if (QFileInfo::exists(kept)) {
            if (!print.isEmpty() && fingerprint(kept) == print) {
                return kept;
            }
        } else if (QFile::copy(file.filePath(), kept)) {
            return kept;
        } else {
            return std::unexpected{tl("The original file cannot be kept as %1, so nothing was saved.").arg(QDir::toNativeSeparators(kept))};
        }
    }
}

} // namespace

bool isOwnDwg(const std::filesystem::path& path) {
    const auto print = fingerprint(toQString(path));
    return !print.isEmpty() && QSettings{}.value(kWrittenKey).toStringList().contains(print);
}

std::expected<SavedDwg, QString> saveDwg(const model::Document& document, const std::filesystem::path& path, LongWork* work) {
    const auto begin = [&](LongWork::Step step) {
        if (work != nullptr) {
            work->begin(step);
        }
    };
    const QTemporaryDir folder;
    const auto dxf = toPath(folder.filePath(QStringLiteral("copy.dxf")));
    if (auto written = io::dxf::makeDxfWriter()->writeFileForDwg(document, dxf); !written) {
        return std::unexpected{QString::fromStdString(written.error().message)};
    }
    const auto dwg = dxfAsDwg(toQString(dxf), folder.path(), work);
    if (!dwg) {
        return std::unexpected{dwg.error()};
    }
    begin(LongWork::Step::Checking);
    // Both by the same reader, so what differs was lost on the way.
    const auto wanted = io::dxf::makeDxfReader()->readFile(dxf);
    const QTemporaryDir back;
    const auto again = dwgAsDxf(*dwg, back.path(), work);
    const auto saved = again ? io::dxf::makeDxfReader()->readFile(toPath(*again)) : std::unexpected{io::dxf::DxfError{}};
    if (!wanted || !saved) {
        return std::unexpected{tl("The DWG file came out wrong and was not saved. Save the drawing as .dxf, which AutoCAD opens too.")};
    }
    if (work != nullptr && !work->mayWrite()) {
        return std::unexpected{tl("Cancelled.")};
    }
    auto original = keepOriginal(path);
    if (!original) {
        return std::unexpected{original.error()};
    }
    if (!putInPlace(toPath(*dwg), path)) {
        return std::unexpected{tl("The file cannot be written. It may be open in another program.")};
    }
    rememberAsOwn(toQString(path));
    return SavedDwg{differences(wanted->document, saved->document), std::move(*original)};
}

} // namespace pongocad::ui
