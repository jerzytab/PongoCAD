#include <opencad2d/ui/DocumentFile.hpp>

#include <opencad2d/io/dxf/DxfFactory.hpp>
#include <opencad2d/io/native/NativeSerializer.hpp>

#include <QDir>

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

namespace opencad2d::ui {

namespace {

std::string lowerExtension(const std::filesystem::path& path) {
    auto ext = path.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

QString unsupportedFormat(const std::filesystem::path& path) {
    return QStringLiteral("Nieobsługiwany typ pliku: %1 (MicroCAD otwiera pliki .mcad i .dxf)")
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
    if (ext == io::native::kFileExtension) {
        return FileFormat::Native;
    }
    if (ext == ".dxf") {
        return FileFormat::Dxf;
    }
    return std::nullopt;
}

std::expected<LoadedDrawing, QString> loadDrawing(const std::filesystem::path& path) {
    const auto format = formatForPath(path);
    if (!format) {
        return std::unexpected{unsupportedFormat(path)};
    }
    if (*format == FileFormat::Native) {
        auto loaded = io::native::loadFile(path);
        if (!loaded) {
            return std::unexpected{QString::fromStdString(loaded.error().message)};
        }
        const auto stem = path.stem().u8string();
        loaded->setName(std::string{stem.begin(), stem.end()});
        return LoadedDrawing{std::move(*loaded)};
    }
    auto imported = io::dxf::makeDxfReader()->readFile(path);
    if (!imported) {
        return std::unexpected{QString::fromStdString(imported.error().message)};
    }
    return LoadedDrawing{std::move(imported->document), std::move(imported->report)};
}

std::expected<void, QString> saveDrawing(const core::model::Document& document, const std::filesystem::path& path) {
    const auto format = formatForPath(path);
    if (!format) {
        return std::unexpected{unsupportedFormat(path)};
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
    return QStringLiteral("Pominięto obiekty nieobsługiwane jeszcze przez MicroCAD (%1): %2")
        .arg(report.skippedEntities)
        .arg(parts.join(QStringLiteral(", ")));
}

RecentFiles::RecentFiles(QStringList paths) {
    // Oldest first, so the newest ends up on top after add().
    std::ranges::reverse(paths);
    for (const auto& path : paths) {
        add(path);
    }
}

void RecentFiles::add(const QString& path) {
    remove(path);
    paths_.prepend(path);
    while (paths_.size() > kMaxEntries) {
        paths_.removeLast();
    }
}

void RecentFiles::remove(const QString& path) {
    paths_.removeIf([&path](const QString& existing) { return samePath(existing, path); });
}

QString toQString(const std::filesystem::path& path) {
    return QString::fromStdU16String(path.u16string());
}

std::filesystem::path toPath(const QString& path) {
    return std::filesystem::path{path.toStdU16String()};
}

} // namespace opencad2d::ui
