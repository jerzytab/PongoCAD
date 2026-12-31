#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QString>

#include <cstddef>
#include <expected>
#include <optional>
#include <vector>

namespace pongocad::ui {

/// A file the drawing points at.
struct TransmitFile {
    enum class Kind { Drawing, Image, Map, Linked };

    QString source; ///< the whole path
    QString name{}; ///< in the package, where all lie in one folder
    Kind kind{Kind::Image};
    qint64 size{0};
    bool missing{false}; ///< cannot go into the package
    bool network{false}; ///< on another computer, not looked at before it is chosen
    bool chosen{true};   ///< by the user, of linked files only
    /// Attached to linked drawings: those it goes with, as places in the list.
    std::vector<std::size_t> onlyWith{};
    /// Of a .pongo file: it is saved again, pointing at the files in the package.
    std::optional<core::model::Document> drawing{};
};

/// The drawing to send. It has to outlive this.
struct TransmitDrawing {
    const core::model::Document& document;
    QString name;   ///< without an extension
    QString path{}; ///< empty when it has not been saved
};

/// ETRANSMIT: attached drawings and images, also of the attached drawings, and
/// files that hyperlinks of all these lead to. A drawing may come from anybody
/// and link to any file, so only documents in its own folder are chosen.
[[nodiscard]] std::vector<TransmitFile> filesToTransmit(const TransmitDrawing& drawing);

[[nodiscard]] bool goesIntoPackage(const std::vector<TransmitFile>& files, const TransmitFile& file);

struct TransmitFont {
    QString family;
    bool bold{false};
    bool italic{false};
    [[nodiscard]] bool operator==(const TransmitFont&) const = default;
};
/// Those of the texts of the drawing and of attached drawings.
[[nodiscard]] std::vector<TransmitFont> fontsToTransmit(const core::model::Document& document);

struct TransmitExtras {
    bool dxf{false};   ///< for people without PongoCAD
    bool pdf{false};   ///< all layouts
    bool fonts{false}; ///< their files, in a folder of their own
};

/// Writes a .zip with the drawing and `files`. What is unpacked in any folder
/// opens with everything attached. Errors are messages for the user.
[[nodiscard]] std::expected<void, QString> writeTransmitPackage(
    const QString& path, const TransmitDrawing& drawing, const std::vector<TransmitFile>& files, const TransmitExtras& extras
);

} // namespace pongocad::ui
