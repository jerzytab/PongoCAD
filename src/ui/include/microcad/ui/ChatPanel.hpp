#pragma once

#include <microcad/assistant/ChatHistory.hpp>
#include <microcad/assistant/ChatProvider.hpp>
#include <microcad/assistant/KeyStore.hpp>

#include <microcad/ui/ChatTools.hpp>

#include <QDockWidget>
#include <QElapsedTimer>

#include <functional>
#include <memory>
#include <vector>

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

class ChatDraftBar;
class ChatInput;
class ChatMessageView;
class ChatPictureStrip;

/// What the chat and its settings work with.
struct ChatServices {
    std::vector<std::shared_ptr<assistant::ChatProvider>> providers{}; ///< the usual one first, at least one
    std::shared_ptr<assistant::KeyStore> keys{};
    assistant::ChatHistory history;
    std::shared_ptr<ChatTools> tools{}; ///< none: the chat only talks

    /// The usual one when there is none with this name.
    [[nodiscard]] assistant::ChatProvider& provider(const QString& id) const;
    /// It has a key, or needs none and has a model.
    [[nodiscard]] bool isReady(const assistant::ChatProvider& provider) const;
    /// With what is not there changed to the usual.
    [[nodiscard]] assistant::ChatChoice valid(const assistant::ChatChoice& choice) const;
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
    [[nodiscard]] ChatTools* tools() const noexcept { return services_.tools.get(); }

signals:
    void choiceMade(const microcad::assistant::ChatChoice& choice);
    void settingsRequested();
    /// Esc when nothing is being answered.
    void leftWithEscape();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QWidget* createHeader();
    QToolButton* createPlaceButton(QWidget* parent);
    QWidget* createSetupPage();
    QWidget* createRecentPage();
    QWidget* createChatPage();
    QWidget* createInputBox();
    void fillModelMenu();
    void fillEffortMenu();
    /// Whom to ask: the chosen one or, while it has no key, one that has.
    void settleChoice();
    void choose(const assistant::ChatChoice& choice);

    [[nodiscard]] bool isReady() const;
    [[nodiscard]] bool isAnswering() const;
    void stop();
    [[nodiscard]] QString whatIsMissing() const;
    [[nodiscard]] QString nameOfModel(const QString& id) const;
    /// The page for what the chat is now, and what can be pressed.
    void showState();
    void fillRecent();
    void removeChosenChat();

    void newChat();
    void openChat(const QString& id);
    /// Does what the model has asked for and gives it the results.
    void runTools(const assistant::ChatMessage& answer);
    /// What was done, as HTML: a coloured dot, the name and below it what came of it.
    [[nodiscard]] QString stepsOf(const assistant::ChatMessage& message) const;
    [[nodiscard]] QString detailOf(const assistant::ToolResult& result) const;
    /// The line that lives as long as the model works.
    void showWorking();
    void showDraft();
    /// Views of all the messages, made anew.
    void showMessages();
    /// None for a message that has nothing to show.
    ChatMessageView* addView(const assistant::ChatMessage& message, const QString& foot = {});
    /// Below a message of the chat: the model and what its answer took.
    [[nodiscard]] QString footOf(std::size_t message) const;
    void showUsage();
    /// `problem`: what to say above the button that asks again; none: hidden.
    void showProblem(const QString& problem);

    void send();
    [[nodiscard]] bool canSend() const;
    void choosePictures();
    /// `problem`: with the pictures just added; empty: none.
    void showPictures(const QString& problem);
    void ask();
    /// The same model goes on with what the chat has now.
    void request();
    void askAgain();
    void showArrived();
    void finishAnswer(const assistant::ChatMessage& answer, const QString& problem);
    void save();
    void followEnd();

    ChatServices services_;
    std::function<QString()> instructions_;
    assistant::Conversation chat_;
    assistant::ChatChoice wanted_{}; ///< by the user
    assistant::ChatChoice choice_{}; ///< used
    assistant::ChatChoice askedChoice_{};
    int rounds_{0}; ///< of tools since the question
    assistant::ChatProvider* asked_{nullptr}; ///< last; another may be chosen while it answers
    bool on_{false};
    bool running_{false}; ///< the tools
    bool recentShown_{true};
    bool allShown_{false};      ///< of the recent chats, not only the first ones
    bool followsEnd_{true};     ///< until the user scrolls up
    QString arrived_{};         ///< of the answer that is coming
    ChatMessageView* coming_{nullptr};
    QElapsedTimer askedAt_{}; ///< the question, not each step
    std::size_t tick_{0};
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
    QLabel* usage_{nullptr}; ///< of the whole chat
    ChatDraftBar* draft_{nullptr};
    QFrame* inputBox_{nullptr};
    ChatPictureStrip* pictures_{nullptr};
    QLabel* pictureNote_{nullptr};
    ChatInput* input_{nullptr};
    QToolButton* model_{nullptr};
    QToolButton* effort_{nullptr};
    QToolButton* send_{nullptr};
};

} // namespace microcad::ui
