#pragma once

#include <pongocad/ui/GitVersions.hpp>

#include <QDialog>

#include <expected>
#include <optional>
#include <vector>

class QTreeWidget;

namespace pongocad::ui {

/// What to compare the drawing with: one of its versions in git or a file.
class VersionsDialog final : public QDialog {
    Q_OBJECT

public:
    using Versions = std::expected<std::vector<DrawingVersion>, QString>;

    explicit VersionsDialog(Versions versions, QWidget* parent = nullptr);

    /// Once accepted; nothing when the user wants a file.
    [[nodiscard]] std::optional<DrawingVersion> chosen() const;

private:
    Versions versions_;
    bool wantsFile_{false};
    QTreeWidget* list_{nullptr};
};

} // namespace pongocad::ui
