#pragma once

#include <QFrame>

class QLabel;
class QPushButton;

namespace microcad::ui {

class ChatTools;

/// What the model has drawn waits here to be taken or discarded.
class ChatDraftBar final : public QFrame {
    Q_OBJECT

public:
    explicit ChatDraftBar(ChatTools& tools, QWidget* parent = nullptr);

    /// `answering`: the model has not finished, so it is too early to decide.
    void showWaiting(bool answering);

private:
    ChatTools& tools_;
    QLabel* text_{nullptr};
    QPushButton* apply_{nullptr};
    QPushButton* discard_{nullptr};
};

} // namespace microcad::ui
