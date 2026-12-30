#pragma once

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/DrawingVersion.hpp>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// Versions of a drawing that the user has saved with a description, all in one
/// file beside it. `drawing` is the path of the drawing. Errors are messages
/// for the user.
class DrawingHistory {
public:
    explicit DrawingHistory(QString drawing);

    [[nodiscard]] const QString& file() const noexcept { return file_; }
    /// The latest first. Empty without the file.
    [[nodiscard]] std::expected<std::vector<DrawingVersion>, QString> versions() const;
    [[nodiscard]] std::expected<void, QString> add(const core::model::Document& document, const QString& description) const;
    /// The file goes with its last version.
    [[nodiscard]] std::expected<void, QString> remove(const DrawingVersion& version) const;
    [[nodiscard]] std::expected<LoadedDrawing, QString> load(const DrawingVersion& version) const;

private:
    QString drawing_;
    QString file_;
};

} // namespace pongocad::ui
