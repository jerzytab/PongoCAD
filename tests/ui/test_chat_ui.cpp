// The AI chat, with a provider that answers what the test says.

#include "drag_enter.hpp"

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/ChatPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ProgramSettings.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QImage>
#include <QMimeData>
#include <QPainter>
#include <QClipboard>
#include <QDropEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QThread>
#include <QToolButton>
#include <QTreeWidget>

#include <array>
#include <memory>

using namespace pongocad;
using namespace pongocad::assistant;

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
    [[nodiscard]] bool seesPictures(const QString&) const override { return sees; }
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
    /// The answer asks for tools.
    void call(const std::vector<ToolCall>& calls) {
        answering = false;
        auto out = message(Ending::Complete);
        out.calls = calls;
        emit answered(out);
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
    bool sees{true};
    ChatUsage usage{}; ///< of every answer

private:
    ProviderInfo info_;
    [[nodiscard]] ChatMessage message(Ending ending) const {
        return {.author = Author::Assistant, .text = soFar, .provider = id(), .model = QStringLiteral("a"), .ending = ending, .usage = usage};
    }
    bool answering{false};
    QString soFar;
};

/// Notes what it was asked for.
class FakeTools final : public ui::ChatTools {
public:
    [[nodiscard]] std::vector<ToolSpec> specs() const override { return {{QStringLiteral("draw"), QStringLiteral("Draws."), {}}}; }
    [[nodiscard]] QString title(const QString& tool) const override { return tool.toUpper(); }
    [[nodiscard]] QString detail(const ToolCall& call, const ToolResult&) const override { return call.arguments.value(QStringLiteral("what")).toString(); }
    [[nodiscard]] QString beginTurn() override { return QStringLiteral("[state]"); }
    void showDrawn(const std::vector<assistant::ToolCall>&, std::vector<assistant::ToolResult>& results) override { results.front().picture = "seen"; }
    [[nodiscard]] ToolResult run(const ToolCall& call, bool) override {
        done.append(call.name);
        text = QStringLiteral("New: 1");
        emit changed();
        return {call.id, call.name, QStringLiteral("ok"), call.name == QStringLiteral("bad")};
    }
    void endTurn() override { ++ended; }
    [[nodiscard]] QString waiting() const override { return text; }
    [[nodiscard]] bool canApply() const override { return !text.isEmpty(); }
    void apply() override { ++applied; clear(); }
    void discard() override { clear(); }
    void show() override {}

    QStringList done;
    QString text;
    int ended{0};
    int applied{0};

private:
    void clear() {
        text.clear();
        emit changed();
    }
};

struct Chat {
    QTemporaryDir folder;
    std::shared_ptr<FakeProvider> provider{std::make_shared<FakeProvider>()};
    std::shared_ptr<MemoryKeyStore> keys{std::make_shared<MemoryKeyStore>()};
    std::shared_ptr<FakeProvider> second{std::make_shared<FakeProvider>(QStringLiteral("second"))};
    std::shared_ptr<FakeProvider> local{std::make_shared<FakeProvider>(QStringLiteral("local"), false)};
    std::shared_ptr<FakeTools> tools{std::make_shared<FakeTools>()};
    ui::ChatServices services{{provider, second, local}, keys, ChatHistory{folder.path()}, tools};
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
    CHECK(chat.part<QLabel>("chatWaiting")->isVisible()); // until the end
    CHECK(eventually([&] { return chat.part<QLabel>("chatWaiting")->text().contains(QStringLiteral("Pisz")); }));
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
    // Chats are listed by time, and the clock of Windows can stand still for 16 ms.
    const auto before = chat.services.history.entries().front().changed;
    while (QDateTime::currentDateTimeUtc() <= before) {
        QThread::msleep(1);
    }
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
    page.findChild<QPlainTextEdit*>(QStringLiteral("chatInstructions"))->setPlainText(QStringLiteral("In metres"));
    CHECK(edited.back().chatInstructions == QStringLiteral("In metres"));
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
    program.chatInstructions = QStringLiteral("Rysuję w metrach.\nWarstwa Wymiary");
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

TEST_CASE("The model draws in steps and the user decides at the end", "[ui][chat][draft]") {
    Chat chat;
    const auto* bar = chat.part<QFrame>("chatDraft");
    CHECK_FALSE(bar->isVisible());
    chat.ask(QStringLiteral("Draw a line"));
    CHECK(chat.provider->asked.back().tools.size() == 1);
    CHECK(chat.provider->asked.back().messages.back().context == QStringLiteral("[state]"));

    chat.provider->say(QStringLiteral("I am drawing."));
    chat.provider->call({
        {QStringLiteral("1"), QStringLiteral("draw"), {{QStringLiteral("what"), QStringLiteral("a <b>line</b>")}}}, {QStringLiteral("2"), QStringLiteral("bad"), {}}
    });
    const auto steps = chat.part<QLabel>("chatSteps")->text();
    CHECK(steps.contains(QStringLiteral("DRAW")));
    CHECK(steps.contains(QStringLiteral("a &lt;b&gt;line"))); // it comes from the model
    CHECK(steps.contains(QStringLiteral("nie uda\u0142o si\u0119")));
    CHECK(chat.part<QLabel>("chatWaiting")->isVisible());
    CHECK(chat.tools->done == QStringList{QStringLiteral("draw"), QStringLiteral("bad")});
    REQUIRE(chat.provider->asked.size() == 2); // it goes on by itself
    const auto& messages = chat.provider->asked.back().messages;
    REQUIRE(messages.size() == 3);
    CHECK(messages[1].calls.size() == 2);
    REQUIRE(messages[2].results.size() == 2);
    CHECK(messages[2].results[0].picture.isEmpty() != chat.provider->sees); // of what was drawn
    CHECK(messages[2].results[1].failed);

    CHECK(bar->isVisible());
    auto* apply = chat.part<QPushButton>("chatDraftApply");
    CHECK_FALSE(apply->isEnabled()); // it is still drawing
    chat.provider->say(QStringLiteral("Done."));
    chat.provider->finish();
    CHECK(apply->isEnabled());
    CHECK(chat.tools->ended == 1);
    apply->click();
    CHECK(chat.tools->applied == 1);
    CHECK_FALSE(bar->isVisible());
}

TEST_CASE("Stopping a drawing model leaves what it has drawn", "[ui][chat][draft]") {
    Chat chat;
    chat.ask(QStringLiteral("Draw"));
    chat.provider->call({{QStringLiteral("1"), QStringLiteral("draw"), {}}});
    press(chat.part<QPlainTextEdit>("chatInput"), Qt::Key_Escape);
    CHECK_FALSE(chat.provider->isAnswering());
    CHECK(chat.part<QPushButton>("chatDraftApply")->isEnabled());
    CHECK(chat.provider->asked.size() == 2);
    chat.panel.setOn(false);
    CHECK(chat.tools->text.isEmpty());
}

TEST_CASE("A model that never ends is stopped", "[ui][chat][draft]") {
    Chat chat;
    chat.ask(QStringLiteral("Draw"));
    int rounds = 0;
    while (chat.provider->isAnswering() && rounds < 1000) {
        chat.provider->call({{QStringLiteral("1"), QStringLiteral("draw"), {}}});
        ++rounds;
    }
    CHECK(rounds == 40);
    CHECK(chat.part<QFrame>("chatProblem")->isVisible());
    chat.part<QPushButton>("chatAgain")->click();
    CHECK(chat.provider->isAnswering());
}

namespace {

QImage photo(int width, int height) {
    QImage out{width, height, QImage::Format_ARGB32};
    out.fill(Qt::transparent);
    QPainter painter{&out};
    painter.fillRect(0, 0, width / 2, height / 2, Qt::red);
    return out;
}

void paste(QPlainTextEdit* input, QMimeData* data) {
    QApplication::clipboard()->setMimeData(data);
    input->paste();
}

void drop(QWidget& onto, const QMimeData& data) {
    auto enter = pongocad::test::dragEnter(data);
    QApplication::sendEvent(&onto, &enter);
    REQUIRE(enter.isAccepted());
    QDropEvent event{{10.0, 10.0}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(&onto, &event);
}

} // namespace

TEST_CASE("A pasted picture goes with the question", "[ui][chat][pictures]") {
    Chat chat;
    auto* input = chat.part<QPlainTextEdit>("chatInput");
    auto* send = chat.part<QToolButton>("chatSend");
    auto* data = new QMimeData;
    data->setImageData(photo(4000, 1000));
    paste(input, data);
    CHECK(input->toPlainText().isEmpty());
    REQUIRE(send->isEnabled()); // a picture may be all there is to say
    send->click();
    const auto& asked = chat.provider->asked.back().messages.back();
    REQUIRE(asked.pictures.size() == 1);
    CHECK(asked.pictures[0].type == QStringLiteral("image/png"));
    const auto sent = QImage::fromData(asked.pictures[0].data);
    CHECK(sent.size() == QSize{2000, 500});
    CHECK(sent.pixelColor(1900, 450) == QColor{Qt::white}); // not black where nothing was
    CHECK_FALSE(chat.provider->asked.back().title.isEmpty());
    CHECK(chat.part<QToolButton>("chatPicture") != nullptr);
    chat.provider->finish();
    CHECK_FALSE(send->isEnabled()); // it is gone from the field
}

TEST_CASE("Text copied along with its picture stays text", "[ui][chat][pictures]") {
    Chat chat;
    auto* input = chat.part<QPlainTextEdit>("chatInput");
    auto* data = new QMimeData;
    data->setText(QStringLiteral("120 mm"));
    data->setImageData(photo(20, 20));
    paste(input, data);
    CHECK(input->toPlainText() == QStringLiteral("120 mm"));
    CHECK_FALSE(chat.part<QWidget>("chatPictures")->isVisible());
}

TEST_CASE("Files dropped on the chat are added and can be taken away", "[ui][chat][pictures]") {
    Chat chat;
    const QTemporaryDir folder;
    QMimeData data;
    QList<QUrl> urls;
    for (int i = 0; i < 6; ++i) {
        const auto path = folder.filePath(QStringLiteral("%1.png").arg(i));
        REQUIRE(photo(20 + i, 20).save(path));
        urls.append(QUrl::fromLocalFile(path));
    }
    const auto count = [&] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return chat.part<QWidget>("chatPictures")->findChildren<QToolButton*>(QStringLiteral("chatPictureRemove")).size();
    };
    data.setUrls(urls.first(1));
    drop(chat.panel, data);
    CHECK(count() == 1);
    drop(*chat.part<QPlainTextEdit>("chatInput")->viewport(), data); // the same one again
    CHECK(count() == 1);
    CHECK(chat.part<QPlainTextEdit>("chatInput")->toPlainText().isEmpty());
    data.setUrls(urls);
    drop(chat.panel, data);
    CHECK(count() == 5);
    CHECK(chat.part<QLabel>("chatPictureNote")->isVisible());
    chat.part<QWidget>("chatPictures")->findChild<QToolButton*>(QStringLiteral("chatPictureRemove"))->click();
    CHECK(count() == 4);

    // A click beside the cross shows the picture bigger.
    auto* small = qobject_cast<QToolButton*>(chat.part<QWidget>("chatPictures")->findChild<QToolButton*>(QStringLiteral("chatPictureRemove"))->parentWidget());
    REQUIRE(small != nullptr);
    small->click();
    CHECK(count() == 4);
    auto* bigger = chat.panel.window()->findChild<QDialog*>(QStringLiteral("chatPictureWindow"));
    REQUIRE(bigger != nullptr);
    CHECK(bigger->isVisible());
    press(bigger, Qt::Key_Escape);
    CHECK_FALSE(bigger->isVisible());

    QMimeData other;
    other.setUrls({QUrl::fromLocalFile(folder.filePath(QStringLiteral("a.dxf")))});
    auto enter = pongocad::test::dragEnter(other);
    enter.ignore();
    QApplication::sendEvent(&chat.panel, &enter);
    CHECK_FALSE(enter.isAccepted());
}

TEST_CASE("A picture is not sent to a model that would not see it", "[ui][chat][pictures]") {
    Chat chat;
    chat.provider->sees = false;
    auto* input = chat.part<QPlainTextEdit>("chatInput");
    auto* data = new QMimeData;
    data->setImageData(photo(20, 20));
    paste(input, data);
    CHECK(chat.part<QLabel>("chatPictureNote")->isVisible());
    chat.ask(QStringLiteral("Draw it"));
    CHECK(chat.provider->asked.empty());
    CHECK(input->toPlainText() == QStringLiteral("Draw it"));
}

TEST_CASE("The chat shows what the answers took", "[ui][chat][usage]") {
    Chat chat;
    const auto foot = [&] {
        const auto all = chat.panel.findChildren<QLabel*>(QStringLiteral("chatFoot"));
        return all.empty() ? QString{} : all.back()->text();
    };
    auto* total = chat.part<QLabel>("chatUsage");
    CHECK_FALSE(total->isVisible());
    chat.provider->usage = {1000, 234, 0.02};
    chat.ask(QStringLiteral("One"));
    chat.provider->say(QStringLiteral("1"));
    chat.provider->finish();
    CHECK(foot().contains(QStringLiteral("Model A")));
    CHECK(foot().contains(QStringLiteral("0,02")));
    CHECK(total->isVisible());

    chat.ask(QStringLiteral("Two"));
    chat.provider->finish(Ending::Stopped); // before a word came, but it was sent
    chat.ask(QStringLiteral("Three"));
    chat.provider->say(QStringLiteral("3"));
    chat.provider->finish();
    CHECK(foot().contains(QStringLiteral("0,02")));
    CHECK(total->text().contains(QStringLiteral("0,06")));

    chat.provider->usage = {10, 5, {}}; // a model of this computer
    chat.part<QToolButton>("chatNew")->click();
    CHECK_FALSE(total->isVisible());
    chat.ask(QStringLiteral("Four"));
    chat.provider->say(QStringLiteral("4"));
    chat.provider->finish();
    CHECK(total->text().contains(QStringLiteral("15")));
    CHECK_FALSE(total->text().contains(QLatin1Char{'$'}));
}

TEST_CASE("A new chat begins with the user's own instructions", "[ui][chat][settings]") {
    ui::ProgramSettings program;
    program.chat = true;
    program.chatInstructions = QStringLiteral("  Draw in metres.\n");
    CHECK(ui::MainWindow::chatRules(program).endsWith(QStringLiteral("\nDraw in metres.")));
    program.chatInstructions = QStringLiteral(" \n");
    CHECK_FALSE(ui::MainWindow::chatRules(program).contains(QStringLiteral("own instructions")));
}

TEST_CASE("Panels stand in one place as tabs of the same width", "[ui][docks]") {
    ui::MainWindow window;
    window.resize(1500, 900);
    window.show();
    const auto panel = [&](const char* name) { return window.findChild<QDockWidget*>(QString::fromLatin1(name)); };
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    run("NOWY");
    int width = 0;
    for (const auto& [command, name] : {
             std::pair{"BIBLIOTEKA", "LibraryPanel"}, std::pair{"WŁAŚCIWOŚCI", "PropertiesPanel"}, std::pair{"KALKULATOR", "CalculatorPanel"}, std::pair{"POMOC", "HelpPanel"},
         }) {
        CAPTURE(name);
        run(command);
        CHECK_FALSE(panel(name)->visibleRegion().isEmpty());
        width = width == 0 ? panel(name)->width() : width;
        CHECK(panel(name)->width() == width);
    }
    CHECK(window.tabifiedDockWidgets(panel("PropertiesPanel")).size() == 3);
}

TEST_CASE("A panel that floats can be docked again from its title bar", "[ui][chat][docks]") {
    ui::MainWindow window;
    window.show();
    for (const auto* name : {"ChatPanel", "CalculatorPanel", "PropertiesPanel", "LibraryPanel"}) {
        CAPTURE(name);
        auto* panel = window.findChild<QDockWidget*>(QString::fromLatin1(name));
        REQUIRE(panel != nullptr);
        panel->show();
        panel->setFloating(false);
        const auto area = window.dockWidgetArea(panel);
        auto* place = panel->titleBarWidget()->findChild<QToolButton*>(QStringLiteral("panelPlace"));
        const auto undock = place->toolTip();
        place->click();
        CHECK(panel->isFloating());
        CHECK(place->toolTip() != undock);
        CHECK(place->isVisible());
        place->click();
        CHECK_FALSE(panel->isFloating());
        CHECK(window.dockWidgetArea(panel) == area);
        CHECK(place->toolTip() == undock);
        panel->titleBarWidget()->findChild<QToolButton*>(QStringLiteral("panelClose"))->click();
        CHECK(panel->isHidden());
    }
}
