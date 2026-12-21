#pragma once

#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/io/dxf/IDxfReader.hpp>

#include <QString>
#include <QStringList>

#include <expected>
#include <filesystem>
#include <optional>

namespace opencad2d::ui {

enum class FileFormat {
    Native, // .mcad: lossless
    Dxf,    // .dxf: exchange format, keeps only what DXF and MicroCAD share
};

/// By extension, case-insensitive. std::nullopt for anything else.
[[nodiscard]] std::optional<FileFormat> formatForPath(const std::filesystem::path& path);

struct LoadedDrawing {
    core::model::Document document;
    /// Set for DXF imports: what was kept and what had to be skipped.
    std::optional<io::dxf::ImportReport> importReport{};
};

/// Opens a MicroCAD or DXF drawing. Errors are messages for the user.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadDrawing(const std::filesystem::path& path);

/// Saves in the format given by the extension.
[[nodiscard]] std::expected<void, QString> saveDrawing(
    const core::model::Document& document,
    const std::filesystem::path& path
);

/// "Pominięto 3 obiekty: TEXT 2, INSERT 1" or an empty string.
[[nodiscard]] QString describeSkipped(const io::dxf::ImportReport& report);

/// Most recent first, no duplicates (case-insensitive on Windows), at most
/// kMaxEntries. Persisting the list is up to the caller.
class RecentFiles {
public:
    static constexpr int kMaxEntries = 10;

    RecentFiles() = default;
    explicit RecentFiles(QStringList paths);

    void add(const QString& path);
    void remove(const QString& path);
    [[nodiscard]] const QStringList& paths() const noexcept { return paths_; }

private:
    QStringList paths_{};
};

/// Path → QString without losing non-ASCII characters, and back.
[[nodiscard]] QString toQString(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path toPath(const QString& path);

} // namespace opencad2d::ui
