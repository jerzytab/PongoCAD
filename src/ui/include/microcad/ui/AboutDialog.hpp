#pragma once

#include <QDialog>

namespace microcad::ui {

/// O_PROGRAMIE: version, warranty and the licenses the GPL and LGPL ask to show.
class AboutDialog final : public QDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

} // namespace microcad::ui
