#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <QDialog>
#include <QPixmap>
#include <QSize>
#include <QString>

#include <functional>
#include <memory>
#include <string>

class QLabel;
class QListWidget;
class QPushButton;

namespace microcad::ui {

/// BLOCKS: the blocks of the drawing, to rename, remove, edit or insert.
/// Changes are made at once, each as one undo step.
class BlockManagerDialog final : public QDialog {
    Q_OBJECT

public:
    using Preview = std::function<QPixmap(const core::model::BlockPtr&, const QSize&)>;
    using Execute = std::function<void(std::unique_ptr<core::commands::Command>)>;
    enum class Next { Nothing, Edit, Insert };

    BlockManagerDialog(const core::model::Document& document, Preview preview, Execute execute, QWidget* parent = nullptr);

    /// What to do after the dialog, with chosenBlock().
    [[nodiscard]] Next next() const noexcept { return next_; }
    [[nodiscard]] std::string chosenBlock() const;

    /// An error for the user, or an empty string when renamed.
    [[nodiscard]] QString renameChosen(const QString& newName);
    void removeChosen();
    void removeUnused();

private:
    void fill(const std::string& chosen);
    void refresh();
    void askForName();
    void leaveFor(Next next);

    const core::model::Document& document_;
    Preview preview_;
    Execute execute_;
    Next next_{Next::Nothing};
    QListWidget* blocks_{nullptr};
    QLabel* details_{nullptr};
    QPushButton* edit_{nullptr};
    QPushButton* insert_{nullptr};
    QPushButton* rename_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* removeUnused_{nullptr};
};

} // namespace microcad::ui
