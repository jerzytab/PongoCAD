#pragma once

#include <pongocad/core/commands/Purge.hpp>

#include <QDialog>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// PURGE: what the drawing keeps without using it, to choose what goes.
class PurgeDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PurgeDialog(const core::model::Document& document, QWidget* parent = nullptr);

    [[nodiscard]] core::commands::TableItems chosen() const;

private:
    void fill();
    void refresh();

    const core::model::Document& document_;
    core::commands::TableItems unused_;
    QTreeWidget* tree_{nullptr};
    QLabel* summary_{nullptr};
    QPushButton* remove_{nullptr};
};

} // namespace pongocad::ui
