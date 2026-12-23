#pragma once

#include <QPlainTextEdit>

namespace microcad::ui {

/// The field for a question: as tall as its text, up to a limit. Enter sends
/// it, Shift+Enter begins a new line.
class ChatInput final : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit ChatInput(QWidget* parent = nullptr);

signals:
    void sent();
    void escaped();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    /// Pasted as plain text only.
    void insertFromMimeData(const QMimeData* source) override;

private:
    void fitHeight();
};

} // namespace microcad::ui
