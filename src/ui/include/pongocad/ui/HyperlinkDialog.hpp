#pragma once

#include <pongocad/core/model/Hyperlink.hpp>

#include <QDialog>
#include <QString>
#include <QStringList>

class QComboBox;
class QLineEdit;
class QPushButton;

namespace pongocad::ui {

/// HYPERLINK: what the selected objects open.
class HyperlinkDialog final : public QDialog {
    Q_OBJECT

public:
    /// `places`: views and layouts of this drawing. `folder` is that of the
    /// drawing: files in it get a relative address. Empty when it is not saved.
    HyperlinkDialog(const core::model::Hyperlink& link, const QStringList& places, QString folder, QWidget* parent = nullptr);

    /// Not set when the link is to be removed.
    [[nodiscard]] core::model::Hyperlink hyperlink() const;

private:
    void chooseFile();
    void removeLink();
    void refresh();

    QString folder_;
    QLineEdit* address_{nullptr};
    QComboBox* place_{nullptr};
    QLineEdit* description_{nullptr};
    QPushButton* ok_{nullptr};
};

} // namespace pongocad::ui
