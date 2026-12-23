#pragma once

#include <microcad/core/model/BlockParameters.hpp>

#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QListWidget;

namespace microcad::ui {

/// BVSTATE: the looks of the block being edited. Without any the block has
/// just one, with all of its objects.
class BlockLooksDialog final : public QDialog {
    Q_OBJECT

public:
    /// `shown`: the look on the screen, which new ones begin as; empty: all objects.
    explicit BlockLooksDialog(core::model::BlockLooks looks, const QString& shown = {}, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockLooks& looks() const noexcept { return looks_; }

    void accept() override;

private:
    void addLook();
    void moveLook(int by);

    core::model::BlockLooks looks_;
    QLineEdit* name_{nullptr};
    QListWidget* list_{nullptr};
    QLabel* error_{nullptr};
};

} // namespace microcad::ui
