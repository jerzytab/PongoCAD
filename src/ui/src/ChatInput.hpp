#pragma once

#include <QPlainTextEdit>

namespace pongocad::ui {

/// The field for a question: as tall as its text, up to a limit. Enter sends
/// it, Shift+Enter begins a new line.
class ChatInput final : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit ChatInput(QWidget* parent = nullptr);

signals:
    void sent();
    void escaped();
    /// Pasted or dropped here; see hasPictures().
    void picturesGiven(const QMimeData& data);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    [[nodiscard]] bool canInsertFromMimeData(const QMimeData* source) const override;
    /// Pasted as plain text only.
    void insertFromMimeData(const QMimeData* source) override;

private:
    void fitHeight();
};

} // namespace pongocad::ui
