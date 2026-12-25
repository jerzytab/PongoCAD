#pragma once

#include <microcad/core/model/View.hpp>

#include <QDialog>

#include <optional>
#include <vector>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;

namespace microcad::ui {

/// NAMEDVPORTS: the arrangements of parts of the screen saved in the drawing. It
/// edits a copy; the caller puts named() in the drawing however the dialog is
/// closed, then shows chosen().
class ScreenPartsDialog final : public QDialog {
    Q_OBJECT

public:
    /// `now` is on the screen, to be saved.
    ScreenPartsDialog(std::vector<core::model::NamedScreenParts> named, std::vector<core::model::ScreenPart> now, QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<core::model::NamedScreenParts>& named() const noexcept { return named_; }
    [[nodiscard]] bool isChanged() const noexcept { return changed_; }
    [[nodiscard]] const std::optional<std::vector<core::model::ScreenPart>>& chosen() const noexcept { return chosen_; }

private:
    class Picture;

    void fill(std::size_t selected);
    void onSelectionChanged();
    void onEdited(QListWidgetItem* item);
    void add();
    void replaceSelected();
    void remove();
    void choose();
    [[nodiscard]] std::optional<std::size_t> selected() const;
    [[nodiscard]] bool isTaken(const QString& name, std::optional<std::size_t> except) const;

    std::vector<core::model::NamedScreenParts> named_;
    std::vector<core::model::ScreenPart> now_;
    std::optional<std::vector<core::model::ScreenPart>> chosen_{};
    bool changed_{false};
    bool filling_{false};
    QListWidget* list_{nullptr};
    Picture* picture_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* update_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* show_{nullptr};
};

} // namespace microcad::ui
