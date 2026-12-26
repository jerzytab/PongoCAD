#pragma once

#include <pongocad/assistant/Conversation.hpp>

#include <QFrame>
#include <QTextBrowser>

class QLabel;
class QToolButton;

namespace pongocad::ui {

/// A text as tall as it needs to be. It loads nothing, neither from the disk
/// nor from the network: the text comes from a model, not from the program.
class ChatText final : public QTextBrowser {
    Q_OBJECT

public:
    explicit ChatText(QWidget* parent = nullptr);

    void showMarkdown(const QString& text);

    [[nodiscard]] QVariant loadResource(int type, const QUrl& name) override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void fitHeight();
    void openLink(const QUrl& url);
};

/// A question or an answer in the chat.
class ChatMessageView final : public QFrame {
    Q_OBJECT

public:
    explicit ChatMessageView(assistant::Author author, QWidget* parent = nullptr);

    /// The answer while it is still coming.
    void showText(const QString& text);
    /// Instead of a text: what the program has done for the model, as HTML.
    void showSteps(const QString& steps);
    /// `foot`: who answered and what it took, for the user.
    void showMessage(const assistant::ChatMessage& message, const QString& foot);

private:
    void showPictures(const std::vector<assistant::ChatPicture>& pictures);

    assistant::Author author_;
    QString shown_{};
    ChatText* text_{nullptr};
    QLabel* note_{nullptr};
    QWidget* foot_{nullptr};
    QLabel* footText_{nullptr};
    QToolButton* copy_{nullptr};
};

} // namespace pongocad::ui
