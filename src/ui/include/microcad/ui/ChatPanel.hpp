#pragma once

#include <microcad/assistant/ChatHistory.hpp>
#include <microcad/assistant/ChatProvider.hpp>
#include <microcad/assistant/KeyStore.hpp>

#include <QDockWidget>
#include <QElapsedTimer>

#include <functional>
#include <memory>

class QFrame;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace microcad::ui {

class ChatInput;
class ChatMessageView;

/// What the chat and its settings work with.
struct ChatServices {
    std::shared_ptr<assistant::ChatProvider> provider{};
    std::shared_ptr<assistant::KeyStore> keys{};
    assistant::ChatHistory history;
};

/// AICHAT: a chat with a language model beside the drawing. Nothing is sent
/// before the user turns it on and gives a key of their own.
class ChatPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// `instructions`: what the assistant is told when a chat begins.
    ChatPanel(ChatServices services, std::function<QString()> instructions, QWidget* parent = nullptr);
    ~ChatPanel() override;

    void setOn(bool on);
    void setChoice(const assistant::ChatChoice& choice);
    /// The key or the history has been changed somewhere else.
    void refresh();
    void forgetAllChats();
    void focusInput();

signals:
    void choiceMade(const microcad::assistant::ChatChoice& choice);
    void settingsRequested();
    /// Esc when nothing is being answered.
    void leftWithEscape();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    QWidget* createHeader();
    QToolButton* createPlaceButton(QWidget* parent);
    QWidget* createSetupPage();
    QWidget* createRecentPage();
    QWidget* createChatPage();
    QWidget* createInputBox();
    void fillModelMenus();
    void choose(const assistant::ChatChoice& choice);

    [[nodiscard]] bool isReady() const;
    [[nodiscard]] QString nameOfModel(const QString& id) const;
    /// The page for what the chat is now, and what can be pressed.
    void showState();
    void fillRecent();
    void removeChosenChat();

    void newChat();
    void openChat(const QString& id);
    /// Views of all the messages, made anew.
    void showMessages();
    ChatMessageView* addView(const assistant::ChatMessage& message);
    /// `problem`: what to say above the button that asks again; none: hidden.
    void showProblem(const QString& problem);

    void send();
    void ask();
    void askAgain();
    void showArrived();
    void finishAnswer(const assistant::ChatMessage& answer, const QString& problem);
    void save();
    void followEnd();

    ChatServices services_;
    std::function<QString()> instructions_;
    assistant::Conversation chat_;
    assistant::ChatChoice choice_{};
    bool on_{false};
    bool recentShown_{true};
    bool allShown_{false};      ///< of the recent chats, not only the first ones
    bool followsEnd_{true};     ///< until the user scrolls up
    QString arrived_{};         ///< of the answer that is coming
    ChatMessageView* coming_{nullptr};
    QElapsedTimer askedAt_{};
    QTimer* drawTimer_{nullptr}; ///< not every piece is drawn on its own
    QTimer* waitTimer_{nullptr};

    QToolButton* history_{nullptr};
    QToolButton* new_{nullptr};
    QStackedWidget* pages_{nullptr};
    QWidget* setupPage_{nullptr};
    QLabel* setupText_{nullptr};
    QWidget* recentPage_{nullptr};
    QTreeWidget* recent_{nullptr};
    QLabel* recentTitle_{nullptr};
    QPushButton* showAll_{nullptr};
    QScrollArea* chatPage_{nullptr};
    QVBoxLayout* views_{nullptr};
    QLabel* waiting_{nullptr};
    QFrame* problem_{nullptr};
    QLabel* problemText_{nullptr};
    QFrame* inputBox_{nullptr};
    ChatInput* input_{nullptr};
    QToolButton* model_{nullptr};
    QToolButton* effort_{nullptr};
    QToolButton* send_{nullptr};
};

} // namespace microcad::ui
