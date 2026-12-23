// The AI chat, with a provider that answers what the test says.

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/ProgramSettings.hpp>
#include <microcad/ui/SettingsPage.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeWidget>

#include <array>
#include <memory>

using namespace microcad;
using namespace microcad::assistant;

namespace {

void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString& text = {}) {
    QKeyEvent event{QEvent::KeyPress, key, modifiers, text};
    QApplication::sendEvent(widget, &event);
}

template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{5000};
    while (!condition() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

class FakeProvider final : public ChatProvider {
public:
    explicit FakeProvider(const QString& id = QStringLiteral("fake"), bool needsKey = true)
        : info_{id, id, needsKey, id, QUrl{QStringLiteral("https://example.com/")}, "note"} {}

    [[nodiscard]] QString id() const { return info_.id; }
    [[nodiscard]] const ProviderInfo& info() const override { return info_; }
    [[nodiscard]] std::span<const ChatModel> models() const override {
        static const std::array<ChatModel, 2> kModels{{{QStringLiteral("a"), QStringLiteral("Model A"), "x"}, {QStringLiteral("b"), QStringLiteral("Model B"), "y"}}};
        return empty ? std::span<const ChatModel>{} : kModels;
    }
    [[nodiscard]] std::vector<ChatEffort> efforts(const QString&) const override { return {{QStringLiteral("low"), "Low"}}; }
    [[nodiscard]] ChatChoice valid(ChatChoice choice) const override {
        return {id(), choice.model == QStringLiteral("b") ? choice.model : QStringLiteral("a"), QStringLiteral("low")};
    }
    void ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) override {
        asked.push_back(conversation);
        lastChoice = choice;
        lastKey = key;
        answering = true;
        soFar.clear();
    }
    void stop() override {
        if (answering) {
            finish(Ending::Stopped);
        }
    }
    [[nodiscard]] bool isAnswering() const override { return answering; }
    void checkKey(const QString&, std::function<void(QString)> done) override { done(keyProblem); }

    void say(const QString& text) {
        soFar += text;
        emit textAdded(text);
    }
    void finish(Ending ending = Ending::Complete) {
        answering = false;
        emit answered(message(ending));
    }
    void fail(const QString& problem) {
        answering = false;
        emit failed(problem, message(Ending::Interrupted));
    }

    std::vector<Conversation> asked;
    ChatChoice lastChoice;
    QString lastKey;
    QString keyProblem;
    bool empty{false}; ///< no models

private:
    ProviderInfo info_;
    [[nodiscard]] ChatMessage message(Ending ending) const {
        return {.author = Author::Assistant, .text = soFar, .provider = id(), .model = QStringLiteral("a"), .ending = ending};
    }
    bool answering{false};
    QString soFar;
};

struct Chat {
    QTemporaryDir folder;
    std::shared_ptr<FakeProvider> provider{std::make_shared<FakeProvider>()};
    std::shared_ptr<MemoryKeyStore> keys{std::make_shared<MemoryKeyStore>()};
    std::shared_ptr<FakeProvider> second{std::make_shared<FakeProvider>(QStringLiteral("second"))};
    std::shared_ptr<FakeProvider> local{std::make_shared<FakeProvider>(QStringLiteral("local"), false)};
    ui::ChatServices services{{provider, second, local}, keys, ChatHistory{folder.path()}};
    ui::ChatPanel panel{services, [] { return QStringLiteral("instructions"); }};

    explicit Chat(bool ready = true) {
        local->empty = true;
        if (ready) {
            keys->write(provider->id(), QStringLiteral("made-up"));
            panel.setOn(true);
        }
        panel.resize(380, 700);
        panel.show();
        QCoreApplication::processEvents();
    }

    template <typename Widget>
    [[nodiscard]] Widget* part(const char* name) const { return panel.findChild<Widget*>(QString::fromLatin1(name)); }
    void ask(const QString& question) const {
        auto* input = part<QPlainTextEdit>("chatInput");
        input->setPlainText(question);
        press(input, Qt::Key_Return);
    }
    /// The texts of the messages, from the first.
    [[nodiscard]] QStringList shown() const {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QStringList out;
        for (const auto* view : panel.findChildren<QTextBrowser*>()) {
            out.append(view->toPlainText());
        }
        return out;
    }
};

} // namespace

TEST_CASE("The chat does nothing until it is on and has a key", "[ui][chat]") {
    Chat chat{false};
    int settings = 0;
    QObject::connect(&chat.panel, &ui::ChatPanel::settingsRequested, &chat.panel, [&] { ++settings; });
    auto* button = chat.part<QPushButton>("chatSettings");
    CHECK(button->isVisible());
    CHECK_FALSE(chat.part<QPlainTextEdit>("chatInput")->isVisible());
    button->click();
    CHECK(settings == 1);

    chat.panel.setOn(true);
    CHECK(button->isVisible()); // still no key
    chat.ask(QStringLiteral("Hello"));
    CHECK(chat.provider->asked.empty());

    chat.keys->write(chat.provider->id(), QStringLiteral("made-up"));
    chat.panel.refresh();
    CHECK_FALSE(button->isVisible());
    CHECK(chat.part<QPlainTextEdit>("chatInput")->isVisible());
}

TEST_CASE("A question gets an answer that is shown as it comes", "[ui][chat]") {
    const Chat chat;
    chat.ask(QStringLiteral("  Ile to 2+2?  "));
    REQUIRE(chat.provider->asked.size() == 1);
    CHECK(chat.provider->asked[0].messages.back().text == QStringLiteral("Ile to 2+2?"));
    CHECK(chat.provider->asked[0].instructions == QStringLiteral("instructions"));
    CHECK(chat.provider->lastKey == QStringLiteral("made-up"));
    CHECK(chat.part<QPlainTextEdit>("chatInput")->toPlainText().isEmpty());
    CHECK(chat.part<QLabel>("chatWaiting")->isVisible());

    chat.provider->say(QStringLiteral("To **czt"));
    chat.provider->say(QStringLiteral("ery**."));
    REQUIRE(eventually([&] { return chat.shown().size() == 2; }));
    CHECK(chat.shown().last() == QStringLiteral("To cztery."));
    CHECK_FALSE(chat.part<QLabel>("chatWaiting")->isVisible());
    // Enter does not send another question before the end.
    chat.ask(QStringLiteral("A 3+3?"));
    CHECK(chat.provider->asked.size() == 1);
    chat.provider->finish();

    press(chat.part<QPlainTextEdit>("chatInput"), Qt::Key_Return);
    REQUIRE(chat.provider->asked.size() == 2);
    CHECK(chat.provider->asked[1].messages.size() == 3);
    chat.provider->stop();
}

TEST_CASE("Shift+Enter begins a new line", "[ui][chat]") {
    const Chat chat;
    auto* input = chat.part<QPlainTextEdit>("chatInput");
    press(input, Qt::Key_A, {}, QStringLiteral("a"));
    press(input, Qt::Key_Return, Qt::ShiftModifier);
    press(input, Qt::Key_B, {}, QStringLiteral("b"));
    CHECK(chat.provider->asked.empty());
    CHECK(input->toPlainText().simplified() == QStringLiteral("a b"));
}

TEST_CASE("Esc stops the answer and keeps what has come", "[ui][chat]") {
    const Chat chat;
    int left = 0;
    QObject::connect(&chat.panel, &ui::ChatPanel::leftWithEscape, &chat.panel, [&] { ++left; });
    chat.ask(QStringLiteral("?"));
    chat.provider->say(QStringLiteral("Half"));
    auto* input = chat.part<QPlainTextEdit>("chatInput");
    press(input, Qt::Key_Escape);
    CHECK_FALSE(chat.provider->isAnswering());
    CHECK(left == 0);
    CHECK(chat.shown() == QStringList{QStringLiteral("?"), QStringLiteral("Half")});
    const auto entries = chat.services.history.entries();
    REQUIRE(entries.size() == 1);
    CHECK(chat.services.history.load(entries[0].id)->messages.back().ending == Ending::Stopped);
    press(input, Qt::Key_Escape);
    CHECK(left == 1);
}

TEST_CASE("After an error the question can be asked again", "[ui][chat]") {
    const Chat chat;
    chat.ask(QStringLiteral("?"));
    chat.provider->say(QStringLiteral("Half"));
    chat.provider->fail(QStringLiteral("No connection."));
    CHECK(chat.part<QLabel>("chatProblemText")->text() == QStringLiteral("No connection."));
    auto* again = chat.part<QPushButton>("chatAgain");
    REQUIRE(again->isVisible());
    again->click();
    REQUIRE(chat.provider->asked.size() == 2);
    CHECK_FALSE(again->isVisible());
    CHECK(chat.provider->asked[1].messages.back().leftOut); // the half
    CHECK_FALSE(chat.provider->asked[1].messages.front().leftOut);
    chat.provider->stop();
}

TEST_CASE("A refused question is not sent again", "[ui][chat]") {
    const Chat chat;
    chat.ask(QStringLiteral("Bad"));
    chat.provider->finish(Ending::Refused);
    CHECK_FALSE(chat.part<QPushButton>("chatAgain")->isVisible());
    chat.ask(QStringLiteral("Good"));
    const auto& messages = chat.provider->asked.back().messages;
    REQUIRE(messages.size() == 3);
    CHECK(messages[0].leftOut);
    CHECK(messages[1].leftOut);
    CHECK_FALSE(messages[2].leftOut);
    chat.provider->stop();
}

TEST_CASE("Earlier chats can be opened, continued and deleted", "[ui][chat]") {
    const Chat chat;
    for (const auto& question : {QStringLiteral("First"), QStringLiteral("Second")}) {
        chat.ask(question);
        chat.provider->say(QStringLiteral("Answer to ") + question);
        chat.provider->finish();
        chat.part<QToolButton>("chatNew")->click();
    }
    auto* recent = chat.part<QTreeWidget>("chatRecent");
    REQUIRE(recent->isVisible());
    REQUIRE(recent->topLevelItemCount() == 2);
    CHECK(chat.shown().isEmpty());

    auto* first = recent->topLevelItem(0)->text(0) == QStringLiteral("First") ? recent->topLevelItem(0) : recent->topLevelItem(1);
    emit recent->itemClicked(first, 0);
    CHECK_FALSE(recent->isVisible());
    CHECK(chat.shown() == QStringList{QStringLiteral("First"), QStringLiteral("Answer to First")});
    chat.ask(QStringLiteral("More"));
    CHECK(chat.provider->asked.back().messages.size() == 3);
    chat.provider->finish();

    chat.part<QToolButton>("chatHistory")->click();
    REQUIRE(recent->isVisible());
    CHECK(recent->topLevelItem(0)->text(0) == QStringLiteral("First")); // the last one used
    recent->setCurrentItem(recent->topLevelItem(0));
    chat.part<QAction>("chatDelete")->trigger();
    REQUIRE(recent->topLevelItemCount() == 1);
    CHECK(recent->topLevelItem(0)->text(0) == QStringLiteral("Second"));
    CHECK(chat.services.history.entries().size() == 1);
}

TEST_CASE("A new chat stops the answer in the old one and keeps it", "[ui][chat]") {
    const Chat chat;
    chat.ask(QStringLiteral("Long"));
    chat.provider->say(QStringLiteral("Begin"));
    chat.part<QToolButton>("chatNew")->click();
    CHECK_FALSE(chat.provider->isAnswering());
    const auto entries = chat.services.history.entries();
    REQUIRE(entries.size() == 1);
    CHECK(chat.services.history.load(entries[0].id)->messages.size() == 2);
    CHECK(chat.shown().isEmpty());
}

TEST_CASE("An answer loads nothing and shows no HTML", "[ui][chat]") {
    const Chat chat;
    chat.ask(QStringLiteral("?"));
    chat.provider->say(QStringLiteral("![x](file:///C:/secret.png) <img src='//host/share/a.png'> end"));
    chat.provider->finish();
    auto* view = chat.panel.findChildren<QTextBrowser*>().last();
    CHECK_FALSE(view->loadResource(QTextDocument::ImageResource, QUrl{QStringLiteral("file:///C:/secret.png")}).isValid());
    CHECK(view->toPlainText().endsWith(QStringLiteral("end")));
}

TEST_CASE("A provider with a key is asked when the chosen one has none", "[ui][chat]") {
    Chat chat;
    chat.keys->remove(QStringLiteral("fake"));
    chat.keys->write(QStringLiteral("second"), QStringLiteral("other-key"));
    chat.panel.refresh();
    chat.ask(QStringLiteral("?"));
    CHECK(chat.provider->asked.empty());
    REQUIRE(chat.second->asked.size() == 1);
    CHECK(chat.second->lastKey == QStringLiteral("other-key"));

    // Another choice in the middle of an answer is for the next question.
    chat.keys->write(QStringLiteral("fake"), QStringLiteral("made-up"));
    chat.panel.setChoice({QStringLiteral("fake"), QStringLiteral("b"), {}});
    chat.second->say(QStringLiteral("Yes"));
    chat.second->finish();
    CHECK(chat.shown().last() == QStringLiteral("Yes"));
    chat.ask(QStringLiteral("More"));
    REQUIRE(chat.provider->asked.size() == 1);
    CHECK(chat.provider->lastKey == QStringLiteral("made-up"));
    CHECK(chat.provider->lastChoice.model == QStringLiteral("b"));
    CHECK(chat.provider->asked[0].messages.size() == 3);
    chat.provider->stop();
}

TEST_CASE("A chat with a model on this computer never goes to the internet by itself", "[ui][chat]") {
    Chat chat; // the first provider has a key
    chat.panel.setChoice({QStringLiteral("local"), {}, {}});
    CHECK(chat.part<QPushButton>("chatSettings")->isVisible());
    chat.ask(QStringLiteral("?"));
    CHECK(chat.provider->asked.empty());

    chat.local->empty = false;
    emit chat.local->modelsChanged();
    chat.ask(QStringLiteral("?"));
    REQUIRE(chat.local->asked.size() == 1);
    CHECK(chat.local->lastKey.isEmpty());
    chat.local->stop();
}

TEST_CASE("The list of models has those that can be asked", "[ui][chat]") {
    const Chat chat;
    chat.keys->write(QStringLiteral("second"), QStringLiteral("other-key"));
    std::vector<ChatChoice> made;
    QObject::connect(&chat.panel, &ui::ChatPanel::choiceMade, &chat.panel, [&](const ChatChoice& choice) { made.push_back(choice); });
    auto* menu = chat.part<QToolButton>("chatModel")->menu();
    emit menu->aboutToShow();
    QStringList names;
    for (const auto* action : menu->actions()) {
        if (!action->isSeparator()) {
            names.append(action->text().section(QStringLiteral(" \u2013"), 0, 0));
        }
    }
    CHECK(names.first(6) == QStringList{
        QStringLiteral("fake"), QStringLiteral("Model A"), QStringLiteral("Model B"),
        QStringLiteral("second"), QStringLiteral("Model A"), QStringLiteral("Model B")
    });
    CHECK(names.size() == 7); // and the way to the settings
    menu->actions().at(6)->trigger();
    REQUIRE(made.size() == 1);
    CHECK(made[0] == ChatChoice{QStringLiteral("second"), QStringLiteral("b"), QStringLiteral("low")});
}

TEST_CASE("Each provider has its own key in the settings", "[ui][chat][settings]") {
    const Chat chat;
    ui::SettingsPage page{chat.services};
    page.setValues({}, {});
    page.showChat();
    page.show();
    std::vector<ui::ProgramSettings> edited;
    QObject::connect(&page, &ui::SettingsPage::programEdited, &page, [&](const ui::ProgramSettings& now) { edited.push_back(now); });
    auto* key = page.findChild<QLineEdit*>(QStringLiteral("chatKey"));
    auto* providers = page.findChild<QComboBox*>(QStringLiteral("chatProvider"));
    key->setText(QStringLiteral("not saved"));
    providers->setCurrentIndex(1);
    REQUIRE(edited.size() == 1);
    CHECK(edited.back().chatChoice.provider == QStringLiteral("second"));
    CHECK(key->text().isEmpty()); // it was for the other one
    key->setText(QStringLiteral("other-key"));
    page.findChild<QPushButton*>(QStringLiteral("chatKeySave"))->click();
    CHECK(chat.keys->read(QStringLiteral("second")) == QStringLiteral("other-key"));
    CHECK(chat.keys->read(QStringLiteral("fake")) == QStringLiteral("made-up"));
    providers->setCurrentIndex(2);
    CHECK_FALSE(key->isVisible());
}

TEST_CASE("The settings of the chat", "[ui][chat][settings]") {
    const Chat chat;
    chat.keys->remove(chat.provider->id());
    ui::SettingsPage page{chat.services};
    page.setValues({}, {});
    page.showChat();
    std::vector<ui::ProgramSettings> edited;
    int keyChanged = 0;
    QObject::connect(&page, &ui::SettingsPage::programEdited, &page, [&](const ui::ProgramSettings& now) { edited.push_back(now); });
    QObject::connect(&page, &ui::SettingsPage::chatKeyChanged, &page, [&] { ++keyChanged; });

    auto* on = page.findChild<QCheckBox*>(QStringLiteral("chatOn"));
    CHECK_FALSE(on->isChecked());
    on->click();
    REQUIRE(edited.size() == 1);
    CHECK(edited.back().chat);
    page.findChild<QComboBox*>(QStringLiteral("chatModelDefault"))->setCurrentIndex(1);
    CHECK(edited.back().chatChoice.model == QStringLiteral("b"));

    auto* key = page.findChild<QLineEdit*>(QStringLiteral("chatKey"));
    CHECK(key->echoMode() == QLineEdit::Password);
    key->setText(QStringLiteral("  made-up-key\n"));
    page.findChild<QPushButton*>(QStringLiteral("chatKeySave"))->click();
    CHECK(chat.keys->read(chat.provider->id()) == QStringLiteral("made-up-key"));
    CHECK(key->text().isEmpty()); // not shown again
    CHECK(keyChanged == 1);
    page.findChild<QPushButton*>(QStringLiteral("chatKeyRemove"))->click();
    CHECK(chat.keys->read(chat.provider->id()).isEmpty());
    CHECK(keyChanged == 2);
}

TEST_CASE("The choices of the chat are kept, but not the key", "[ui][chat][settings]") {
    CHECK_FALSE(ui::ProgramSettings::load().chat); // off until the user turns it on
    ui::ProgramSettings program;
    program.chat = true;
    program.chatChoice = {QStringLiteral("claude"), QStringLiteral("claude-haiku-5-5"), QStringLiteral("low")};
    program.save();
    CHECK(ui::ProgramSettings::load() == program);
}

TEST_CASE("AICHAT opens the chat beside a drawing and does not end a command", "[ui][chat]") {
    ui::MainWindow window;
    window.show();
    auto* panel = window.findChild<ui::ChatPanel*>();
    REQUIRE(panel != nullptr);
    CHECK(panel->isHidden());
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromLatin1(command)));
    };
    run("_NEW");
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    run("_LINE");
    REQUIRE(canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
    run("_AICHAT");
    CHECK_FALSE(panel->isHidden());
    CHECK(canvas->activeDrawTool() == ui::ActiveDrawTool::Line);

    panel->findChild<QPushButton*>(QStringLiteral("chatSettings"))->click();
    auto* on = window.findChild<QCheckBox*>(QStringLiteral("chatOn"));
    REQUIRE(on != nullptr);
    CHECK(on->isVisible());
}
