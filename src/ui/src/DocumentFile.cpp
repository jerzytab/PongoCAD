#include <pongocad/ui/DocumentFile.hpp>

#include <pongocad/ui/ReadPdf.hpp>

#include <pongocad/core/model/References.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/dxf/ReferencePath.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "DwgFile.hpp"
#include "LongWork.hpp"
#include "Translated.hpp"

namespace pongocad::ui {

namespace {

std::string lowerExtension(const std::filesystem::path& path) {
    auto ext = path.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

QString unsupportedFormat(const std::filesystem::path& path) {
    return tl("Unsupported file type: %1 (PongoCAD opens .pongo, .dxf and .dwg files)")
        .arg(toQString(path.filename()));
}

bool samePath(const QString& a, const QString& b) {
#ifdef _WIN32
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
#else
    return QDir::cleanPath(a) == QDir::cleanPath(b);
#endif
}

} // namespace

std::optional<FileFormat> formatForPath(const std::filesystem::path& path) {
    const auto ext = lowerExtension(path);
    if (ext == io::native::kFileExtension || ext == io::native::kOldFileExtension) {
        return FileFormat::Native;
    }
    if (ext == ".dxf") {
        return FileFormat::Dxf;
    }
    if (io::dxf::isDwg(path)) {
        return FileFormat::Dwg;
    }
    return std::nullopt;
}

std::optional<FileFormat> formatToSave(const std::filesystem::path& path) {
    const auto format = formatForPath(path);
    return format == FileFormat::Dwg ? std::nullopt : format;
}

namespace {

/// The drawing alone, its references still empty.
std::expected<LoadedDrawing, QString> readDrawing(const std::filesystem::path& path, const std::filesystem::path& folder, LongWork* work) {
    const auto format = formatForPath(path);
    if (!format) {
        return std::unexpected{unsupportedFormat(path)};
    }
    if (*format == FileFormat::Native) {
        auto loaded = io::native::loadFile(path, folder);
        if (!loaded) {
            return std::unexpected{QString::fromStdString(loaded.error().message)};
        }
        const auto stem = path.stem().u8string();
        loaded->setName(std::string{stem.begin(), stem.end()});
        return LoadedDrawing{std::move(*loaded)};
    }
    const auto pageSize = [](const std::string& file, int page) -> std::optional<core::geometry::Vec2> {
        const auto pages = pdfPages(QString::fromStdString(file));
        if (!pages || page < 1 || static_cast<std::size_t>(page) > pages->size()) {
            return std::nullopt;
        }
        const auto& size = (*pages)[static_cast<std::size_t>(page) - 1];
        return core::geometry::Vec2{size.width(), size.height()};
    };
    auto dxf = path;
    auto place = folder;
    const QTemporaryDir converted;
    if (*format == FileFormat::Dwg) {
        if (work != nullptr) {
            work->begin(LongWork::Step::Converting);
        }
        const auto written = dwgAsDxf(toQString(path), converted.path(), work);
        if (!written) {
            return std::unexpected{written.error()};
        }
        dxf = toPath(*written);
        place = folder.empty() ? std::filesystem::absolute(path).parent_path() : folder;
    }
    if (work != nullptr) {
        work->begin(LongWork::Step::Reading);
    }
    auto imported = io::dxf::makeDxfReader(pageSize)->readFile(dxf, place);
    if (!imported) {
        return std::unexpected{QString::fromStdString(imported.error().message)};
    }
    if (*format == FileFormat::Dwg) {
        const auto stem = path.stem().u8string();
        imported->document.setName(std::string{stem.begin(), stem.end()});
    }
    return LoadedDrawing{std::move(imported->document), std::move(imported->report)};
}

/// `opened` are the files being read now, each the reference of the one before.
void fillReferences(core::model::Document& document, std::vector<QString>& opened, QStringList& missing, LongWork* work = nullptr) {
    const auto blocks = document.blocks(); // a copy: the table changes
    for (const auto& block : blocks) {
        if (work != nullptr && work->isCancelled()) {
            return;
        }
        if (!core::model::isReference(*block)) {
            continue;
        }
        const auto& file = block->traits.file;
        const QString path = toQString(io::dxf::readableDrawing(toPath(QString::fromStdString(file))));
        QString trouble;
        if (std::ranges::any_of(opened, [&](const QString& one) { return samePath(one, path); })) {
            trouble = tl("this drawing attaches itself");
        } else if (auto loaded = readDrawing(toPath(path), {}, work); !loaded) {
            trouble = loaded.error();
        } else {
            opened.push_back(path);
            fillReferences(loaded->document, opened, missing, work);
            opened.pop_back();
            if (!core::model::putReference(document, loaded->document, block->name, file)) {
                trouble = tl("the drawing has too many objects");
            }
        }
        if (!trouble.isEmpty()) {
            core::model::putMissingReference(document, block->name, file);
            missing.append(
                QStringLiteral("„%1” (%2): %3").arg(QString::fromStdString(block->name), QDir::toNativeSeparators(path), trouble)
            );
        }
    }
}

/// Pictures of the drawing and of what is attached to it.
void findMissingImages(const core::model::Document& document, QStringList& missing) {
    std::set<std::string> files;
    const auto look = [&](const core::model::Entity& entity) {
        if (const auto* image = std::get_if<core::model::RasterImage>(&entity.geometry)) {
            files.insert(image->file);
        }
    };
    std::ranges::for_each(document.entities(), look);
    for (const auto& block : document.blocks()) {
        std::ranges::for_each(block->entities, look);
    }
    for (const auto& note : document.notes()) {
        if (!note.picture.empty()) {
            files.insert(note.picture);
        }
    }
    for (const auto& file : files) {
        const auto path = QString::fromStdString(file);
        if (!QFileInfo::exists(path)) {
            missing.append(tl("“%1” (%2): this image is missing").arg(QFileInfo{path}.fileName(), QDir::toNativeSeparators(path)));
        }
    }
    for (const auto& layer : document.mapContents().layers) {
        const auto path = QString::fromStdString(layer.file);
        if (layer.isFile() && !QFileInfo::exists(path)) {
            missing.append(tl("“%1” (%2): this map is missing").arg(QString::fromStdString(layer.name), QDir::toNativeSeparators(path)));
        }
    }
}

} // namespace

std::expected<LoadedDrawing, QString> loadDrawing(const std::filesystem::path& path, const std::filesystem::path& original, LongWork* work) {
    const auto place = std::filesystem::absolute(original.empty() ? path : original);
    auto loaded = readDrawing(path, place.parent_path(), work);
    if (loaded) {
        std::vector opened{toQString(place)};
        fillReferences(loaded->document, opened, loaded->missingReferences, work);
        findMissingImages(loaded->document, loaded->missingReferences);
    }
    return loaded;
}

std::expected<LoadedDrawing, QString> loadCopy(const QByteArray& contents, const QString& suffix, const QString& original) {
    const QTemporaryDir folder;
    QFile file{folder.filePath(QStringLiteral("version.") + suffix)};
    if (!folder.isValid() || !file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()) {
        return std::unexpected{tl("The version could not be written to a temporary file.")};
    }
    file.close();
    return loadDrawing(toPath(file.fileName()), toPath(original));
}

QStringList loadReferences(core::model::Document& document) {
    std::vector<QString> opened;
    QStringList missing;
    fillReferences(document, opened, missing);
    return missing;
}

std::expected<LoadedDrawing, QString> loadUnderlay(const std::filesystem::path& wanted, const std::filesystem::path& drawing, LongWork* work) {
    const auto file = io::dxf::readableDrawing(wanted);
    std::vector<QString> opened;
    if (!drawing.empty()) {
        opened.push_back(toQString(std::filesystem::absolute(drawing)));
        if (samePath(opened.front(), toQString(file))) {
            return std::unexpected{tl("A drawing cannot be attached to itself.")};
        }
    }
    auto loaded = readDrawing(file, {}, work);
    if (loaded) {
        opened.push_back(toQString(std::filesystem::absolute(file)));
        fillReferences(loaded->document, opened, loaded->missingReferences, work);
    }
    return loaded;
}

std::expected<void, QString> saveDrawing(const core::model::Document& document, const std::filesystem::path& path) {
    const auto format = formatForPath(path);
    if (!format) {
        return std::unexpected{unsupportedFormat(path)};
    }
    if (*format == FileFormat::Dwg) {
        return std::unexpected{tl("A DWG file can be saved only from the window of a drawing. Choose .pongo or .dxf.")};
    }
    if (*format == FileFormat::Native) {
        if (auto saved = io::native::saveFile(document, path); !saved) {
            return std::unexpected{QString::fromStdString(saved.error().message)};
        }
        return {};
    }
    if (auto saved = io::dxf::makeDxfWriter()->writeFile(document, path); !saved) {
        return std::unexpected{QString::fromStdString(saved.error().message)};
    }
    return {};
}

QString describeSkipped(const io::dxf::ImportReport& report) {
    if (report.skippedEntities == 0) {
        return {};
    }
    QStringList parts;
    for (const auto& [type, count] : report.skippedByType) {
        parts << QStringLiteral("%1 %2").arg(QString::fromStdString(type)).arg(count);
    }
    return tl("Objects not supported by PongoCAD yet were left out (%1): %2")
        .arg(report.skippedEntities)
        .arg(parts.join(QStringLiteral(", ")));
}

RecentFiles::RecentFiles(QStringList paths, QStringList pinned) {
    // Oldest first, so the newest ends up on top after add().
    std::ranges::reverse(paths);
    for (const auto& path : paths) {
        add(path);
    }
    std::ranges::reverse(pinned);
    for (const auto& path : pinned) {
        setPinned(path, true);
    }
}

void RecentFiles::add(const QString& path) {
    const bool wasPinned = isPinned(path);
    remove(path);
    paths_.insert(wasPinned ? 0 : pinned_, path);
    pinned_ += wasPinned ? 1 : 0;
    while (paths_.size() - pinned_ > kMaxEntries) {
        paths_.removeLast();
    }
}

void RecentFiles::remove(const QString& path) {
    pinned_ -= isPinned(path) ? 1 : 0;
    paths_.removeIf([&path](const QString& existing) { return samePath(existing, path); });
}

void RecentFiles::setPinned(const QString& path, bool pinned) {
    if (isPinned(path) == pinned) {
        return;
    }
    remove(path);
    paths_.insert(pinned ? 0 : pinned_, path);
    pinned_ += pinned ? 1 : 0;
    while (paths_.size() - pinned_ > kMaxEntries) {
        paths_.removeLast();
    }
}

void RecentFiles::clear() {
    paths_.resize(pinned_);
}

bool RecentFiles::isPinned(const QString& path) const {
    return std::any_of(paths_.begin(), paths_.begin() + pinned_, [&path](const QString& existing) { return samePath(existing, path); });
}

QString toQString(const std::filesystem::path& path) {
    return QString::fromStdU16String(path.u16string());
}

std::filesystem::path toPath(const QString& path) {
    return std::filesystem::path{path.toStdU16String()};
}

} // namespace pongocad::ui
