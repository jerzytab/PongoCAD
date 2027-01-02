#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/io/dxf/IDxfReader.hpp>

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <expected>
#include <filesystem>
#include <memory>
#include <optional>

namespace pongocad::ui {

class LongWork;

enum class FileFormat {
    Native, // .pongo: lossless
    Dxf,    // .dxf: exchange format, keeps only what DXF and PongoCAD share
    Dwg,    // .dwg: read and exported by way of a DXF that LibreDWG converts
};

/// By extension, case-insensitive. std::nullopt for anything else.
[[nodiscard]] std::optional<FileFormat> formatForPath(const std::filesystem::path& path);
/// The same for what saveDrawing() writes: nothing for DWG.
[[nodiscard]] std::optional<FileFormat> formatToSave(const std::filesystem::path& path);

struct LoadedDrawing {
    core::model::Document document;
    /// Set for DXF and DWG files: what was kept and what had to be skipped.
    std::optional<io::dxf::ImportReport> importReport{};
    /// References that could not be read, each with the reason, for the user.
    QStringList missingReferences{};
};

/// Of saving a DWG, which only the window of a drawing does.
struct SavedDwg {
    QStringList lacks{}; ///< or has too much of, for the user: empty when all is there
    QString original{};  ///< where the DWG of another program that was there is now
};

/// Opens a PongoCAD, DXF or DWG drawing with its references. Errors are messages for
/// the user. `original` is the drawing that the file is only a copy of.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadDrawing(const std::filesystem::path& path, const std::filesystem::path& original = {}, LongWork* work = nullptr);

/// The same for the contents of a file, `suffix` telling what it is.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadCopy(const QByteArray& contents, const QString& suffix, const QString& original);

/// Reads the contents of the references of a drawing that has only their
/// paths. Gives those that could not be read, like LoadedDrawing.
QStringList loadReferences(core::model::Document& document);

/// Opens a file to be a reference of `drawing` (empty: not saved yet). A file
/// that is, or holds, that very drawing is refused or shown without it.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadUnderlay(
    const std::filesystem::path& file, const std::filesystem::path& drawing, LongWork* work = nullptr
);

/// Saves in the format given by the extension.
[[nodiscard]] std::expected<void, QString> saveDrawing(
    const core::model::Document& document,
    const std::filesystem::path& path
);

/// What the fields in texts tell of a drawing in this file now.
[[nodiscard]] core::model::FieldFacts fieldFactsOf(const std::optional<std::filesystem::path>& path);
/// Of a drawing just read, before it is shown: dates and names of files are not a change of the user.
void fillFields(core::model::Document& document, const std::filesystem::path& path);

/// "3 objects were skipped: TEXT 2, INSERT 1" or an empty string.
[[nodiscard]] QString describeSkipped(const io::dxf::ImportReport& report);

/// The pinned ones first, then from the latest; no duplicates (case-insensitive
/// on Windows). Of those not pinned at most kMaxEntries. Persisting the list is
/// up to the caller.
class RecentFiles {
public:
    static constexpr int kMaxEntries = 10;

    RecentFiles() = default;
    explicit RecentFiles(QStringList paths, QStringList pinned = {});

    void add(const QString& path);
    void remove(const QString& path);
    void setPinned(const QString& path, bool pinned);
    /// All but the pinned ones.
    void clear();
    [[nodiscard]] const QStringList& paths() const noexcept { return paths_; }
    [[nodiscard]] QStringList pinned() const { return paths_.first(pinned_); }
    [[nodiscard]] bool isPinned(const QString& path) const;

private:
    QStringList paths_{};
    qsizetype pinned_{0}; ///< so many at the front
};

/// Path → QString without losing non-ASCII characters, and back.
[[nodiscard]] QString toQString(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path toPath(const QString& path);

} // namespace pongocad::ui
