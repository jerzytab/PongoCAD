#pragma once

#include <microcad/tools/Tool.hpp>

#include <QDialog>

namespace microcad::ui {

/// MLEDIT: pictures of what can be done with multilines; a click chooses one.
class MultilineEditDialog final : public QDialog {
    Q_OBJECT

public:
    explicit MultilineEditDialog(QWidget* parent = nullptr);

    [[nodiscard]] tools::MultilineEdit edit() const noexcept { return edit_; }

private:
    tools::MultilineEdit edit_{tools::MultilineEdit::ClosedCross};
};

} // namespace microcad::ui
