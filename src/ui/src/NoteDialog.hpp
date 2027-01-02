#pragma once

#include <pongocad/core/model/Note.hpp>

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace pongocad::ui {

/// One note, new or to be changed.
class NoteDialog final : public QDialog {
    Q_OBJECT

public:
    /// `folder` is where photos are looked for first.
    NoteDialog(core::model::Note note, QString folder, QWidget* parent = nullptr);

    [[nodiscard]] core::model::Note note() const;

private:
    void choosePhoto();
    void setPhoto(const QString& file);

    core::model::Note note_;
    QString folder_;
    QPlainTextEdit* text_{nullptr};
    QComboBox* state_{nullptr};
    QLineEdit* author_{nullptr};
    QLabel* photo_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* ok_{nullptr};
};

} // namespace pongocad::ui
