#pragma once

#include <microcad/core/model/Document.hpp>

#include <QString>

#include <expected>
#include <optional>
#include <vector>

namespace microcad::ui {

/// A file the drawing points at.
struct TransmitFile {
    enum class Kind { Drawing, Image };

    QString source; ///< the whole path
    QString name;   ///< in the package, where all lie in one folder
    Kind kind{Kind::Image};
    qint64 size{0};
    bool missing{false}; ///< cannot go into the package
    /// Of a .mcad file: it is saved again, pointing at the files in the package.
    std::optional<core::model::Document> drawing{};
};

/// ETRANSMIT: attached drawings and images, also of the attached drawings.
/// `drawingName` is that of the drawing itself, without an extension.
[[nodiscard]] std::vector<TransmitFile> filesToTransmit(const core::model::Document& document, const QString& drawingName);

struct TransmitExtras {
    bool dxf{false}; ///< for people without MicroCAD
    bool pdf{false}; ///< all layouts
};

/// Writes a .zip with the drawing and `files`. What is unpacked in any folder
/// opens with everything attached. Errors are messages for the user.
[[nodiscard]] std::expected<void, QString> writeTransmitPackage(
    const QString& path, const core::model::Document& document, const QString& drawingName,
    const std::vector<TransmitFile>& files, const TransmitExtras& extras
);

} // namespace microcad::ui
