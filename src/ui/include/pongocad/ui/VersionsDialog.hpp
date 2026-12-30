#pragma once

#include <pongocad/ui/DrawingVersion.hpp>

#include <QDialog>

#include <functional>
#include <optional>
#include <vector>

class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// What to compare the drawing with: one of its versions or a file.
class VersionsDialog final : public QDialog {
    Q_OBJECT

public:
    using Versions = std::vector<DrawingVersion>;
    /// Takes a version out of the history of the drawing; false when it stays.
    using Remove = std::function<bool(const DrawingVersion&)>;

    /// `trouble` is what the user should know when some could not be read.
    VersionsDialog(Versions versions, const QString& trouble, Remove remove, QWidget* parent = nullptr);

    /// Once accepted; nothing when the user wants a file.
    [[nodiscard]] std::optional<DrawingVersion> chosen() const;

private:
    [[nodiscard]] const DrawingVersion* current() const;
    void removeCurrent();
    void updateButtons();

    Versions versions_;
    Remove remove_;
    bool wantsFile_{false};
    QTreeWidget* list_{nullptr};
    QPushButton* compare_{nullptr};
    QPushButton* removeButton_{nullptr};
};

} // namespace pongocad::ui
