#pragma once

#include <pongocad/core/model/View.hpp>

#include <QDialog>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

/// VIEW: the views saved in the drawing. It edits a copy; the caller puts
/// views() in the drawing however the dialog is closed, then shows chosen().
class NamedViewsDialog final : public QDialog {
    Q_OBJECT

public:
    /// `now` is what is seen, to be saved. Views without a name of their space are left out of the list.
    NamedViewsDialog(
        std::vector<core::model::NamedView> views, core::model::NamedView now,
        std::function<QString(core::model::SpaceId)> nameOfSpace, QWidget* parent = nullptr
    );

    [[nodiscard]] const std::vector<core::model::NamedView>& views() const noexcept { return views_; }
    [[nodiscard]] const std::optional<core::model::NamedView>& chosen() const noexcept { return chosen_; }

private:
    void fill(std::optional<std::size_t> selected);
    void onSelectionChanged();
    void onEdited(int row, int column);
    void add();
    void replaceSelected();
    void remove();
    void choose();
    /// Place in views_ of the selected row.
    [[nodiscard]] std::optional<std::size_t> selected() const;
    [[nodiscard]] bool isTaken(const QString& name, std::optional<std::size_t> except) const;

    std::vector<core::model::NamedView> views_;
    core::model::NamedView now_;
    std::function<QString(core::model::SpaceId)> nameOfSpace_;
    std::optional<core::model::NamedView> chosen_{};
    std::vector<std::size_t> rows_{}; ///< places in views_
    bool filling_{false};
    QTableWidget* table_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* update_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* show_{nullptr};
};

} // namespace pongocad::ui
