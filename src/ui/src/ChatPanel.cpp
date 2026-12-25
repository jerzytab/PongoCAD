#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/ImageStore.hpp>
#include <microcad/ui/Theme.hpp>

#include "DockTitle.hpp"
#include "ChatDraftBar.hpp"
#include "ChatInput.hpp"
#include "ChatMessageView.hpp"
#include "ChatPictures.hpp"
#include "DockPlace.hpp"
#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>

#include <QAction>
#include <QEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>
#include <array>
#include <ranges>

namespace microcad::ui {

namespace {

constexpr int kMostRounds = 40; ///< each one is paid for
constexpr int kFewChats = 6;
constexpr int kDrawEveryMs = 50;
constexpr int kIdRole = Qt::UserRole;
const QString kArrow = QStringLiteral(" \u25be"); ///< of a button with a list
constexpr int kTickMs = 200;
constexpr int kStepSpace = 8;
const QString kDot = QStringLiteral(" \u00b7 ");

/// How long ago, as short as possible.
QString ageOf(const QDateTime& when) {
    const auto minutes = when.secsTo(QDateTime::currentDateTimeUtc()) / 60;
    if (minutes < 1) {
        return tl("now");
    }
    if (minutes < 60) {
        return tl("%1 min").arg(minutes);
    }
    if (minutes < 24 * 60) {
        return tl("%1 h").arg(minutes / 60);
    }
    const auto days = minutes / (24 * 60);
    if (days == 1) {
        return tl("1 day");
    }
    return days < 7 ? tl("%1 days").arg(days) : programLocale().toString(when.toLocalTime().date(), QLocale::ShortFormat);
}

QString usageText(const assistant::ChatUsage& usage) {
    const auto tokens = tl("tokens: %1").arg(programLocale().toString(usage.tokens()));
    if (!usage.dollars) {
        return tokens;
    }
    const auto cost = *usage.dollars < 0.01 ? tl("less than $0.01") : tl("about $%1").arg(programLocale().toString(*usage.dollars, 'f', 2));
    return tokens + kDot + cost;
}

QToolButton* flatButton(const char* name, QWidget* parent) {
    auto* button = new QToolButton{parent};
    button->setObjectName(QString::fromLatin1(name));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QLabel* wrapped(const char* name, QWidget* parent) {
    auto* label = new QLabel{parent};
    label->setObjectName(QString::fromLatin1(name));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

} // namespace

assistant::ChatProvider& ChatServices::provider(const QString& id) const {
    const auto found = std::ranges::find_if(providers, [&](const auto& some) { return some->info().id == id; });
    return found != providers.end() ? **found : *providers.front();
}

bool ChatServices::isReady(const assistant::ChatProvider& provider) const {
    return !provider.models().empty() && (!provider.info().needsKey || !keys->read(provider.info().id).isEmpty());
}

assistant::ChatChoice ChatServices::valid(const assistant::ChatChoice& choice) const { return provider(choice.provider).valid(choice); }

ChatPanel::ChatPanel(ChatServices services, std::function<QString()> instructions, QWidget* parent)
    : QDockWidget{tl("AI Chat"), parent}, services_{std::move(services)}, instructions_{std::move(instructions)},
      chat_{assistant::Conversation::begin({})} {
    setObjectName(QStringLiteral("ChatPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    drawTimer_ = new QTimer{this};
    drawTimer_->setSingleShot(true);
    drawTimer_->setInterval(kDrawEveryMs);
    connect(drawTimer_, &QTimer::timeout, this, &ChatPanel::showArrived);
    waitTimer_ = new QTimer{this};
    waitTimer_->setInterval(kTickMs);
    connect(waitTimer_, &QTimer::timeout, this, &ChatPanel::showWorking);

    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(8);
    layout->addWidget(createHeader());
    pages_ = new QStackedWidget{body};
    pages_->addWidget(setupPage_ = createSetupPage());
    pages_->addWidget(recentPage_ = createRecentPage());
    pages_->addWidget(createChatPage());
    layout->addWidget(pages_, 1);
    usage_ = wrapped("chatUsage", body);
    usage_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    usage_->setToolTip(tl("Counted by the price lists of the providers from December 2026, without tax. A free limit is not taken into account, and an answer that was stopped may be counted too low. What you really pay is on the page of the provider."));
    layout->addWidget(usage_);
    if (services_.tools) {
        layout->addWidget(draft_ = new ChatDraftBar{*services_.tools, body});
        connect(services_.tools.get(), &ChatTools::changed, this, &ChatPanel::showDraft);
    }
    layout->addWidget(createInputBox());
    setWidget(body);
    setMinimumWidth(300);
    setAcceptDrops(true);
    for (const auto& each : services_.providers) {
        const auto* provider = each.get();
        connect(provider, &assistant::ChatProvider::modelsChanged, this, &ChatPanel::refresh);
        connect(provider, &assistant::ChatProvider::textAdded, this, [this](const QString& text) {
            arrived_ += text;
            if (!drawTimer_->isActive()) {
                drawTimer_->start();
            }
        });
        connect(provider, &assistant::ChatProvider::answered, this, [this](const auto& answer) { finishAnswer(answer, {}); });
        connect(provider, &assistant::ChatProvider::failed, this, [this](const QString& problem, const auto& soFar) {
            finishAnswer(soFar, problem);
        });
    }
    showState();
}

ChatPanel::~ChatPanel() { stop(); } // what has come is saved

QWidget* ChatPanel::createHeader() {
    auto* header = new QWidget{this};
    auto* row = new QHBoxLayout{header};
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    history_ = flatButton("chatHistory", header);
    history_->setText(tl("Chat History"));
    history_->setCheckable(true);
    history_->setToolTip(tl("Earlier chats"));
    connect(history_, &QToolButton::clicked, this, [this](bool shown) {
        recentShown_ = shown;
        allShown_ = shown;
        showState();
    });
    new_ = flatButton("chatNew", header);
    new_->setText(tl("New Chat"));
    new_->setIcon(CadIcons::icon(CadIconId::ChatNew, 16));
    new_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(new_, &QToolButton::clicked, this, &ChatPanel::newChat);
    row->addWidget(history_);
    row->addStretch();
    row->addWidget(new_);
    row->addWidget(createPlaceButton(header));
    return header;
}

QToolButton* ChatPanel::createPlaceButton(QWidget* parent) {
    auto* button = flatButton("chatMore", parent);
    button->setIcon(CadIcons::icon(CadIconId::ToolPalettes, 20));
    button->setToolTip(tl("Where the chat is, and its settings. You can also drag its title bar to a side of the window."));
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu{button};
    connect(menu->addAction(tl("Dock on the Left")), &QAction::triggered, this, [this] { dockAsTab(*this, Qt::LeftDockWidgetArea); });
    connect(menu->addAction(tl("Dock on the Right")), &QAction::triggered, this, [this] { dockAsTab(*this, Qt::RightDockWidgetArea); });
    connect(menu->addAction(tl("Undock")), &QAction::triggered, this, [this] { setFloating(true); });
    menu->addSeparator();
    connect(menu->addAction(tl("AI Chat Settings...")), &QAction::triggered, this, &ChatPanel::settingsRequested);
    button->setMenu(menu);
    return button;
}

QWidget* ChatPanel::createSetupPage() {
    auto* page = new QWidget{this};
    auto* layout = new QVBoxLayout{page};
    layout->setSpacing(12);
    layout->addStretch(1);
    auto* icon = new QLabel{page};
    icon->setPixmap(CadIcons::icon(CadIconId::Chat, 48).pixmap(48, 48));
    icon->setAlignment(Qt::AlignCenter);
    layout->addWidget(icon);
    setupText_ = wrapped("chatSetup", page);
    setupText_->setAlignment(Qt::AlignCenter);
    layout->addWidget(setupText_);
    auto* settings = new QPushButton{tl("Open AI Chat Settings"), page};
    settings->setObjectName(QStringLiteral("chatSettings"));
    connect(settings, &QPushButton::clicked, this, &ChatPanel::settingsRequested);
    layout->addWidget(settings, 0, Qt::AlignCenter);
    layout->addStretch(2);
    return page;
}

QWidget* ChatPanel::createRecentPage() {
    auto* page = new QWidget{this};
    auto* layout = new QVBoxLayout{page};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    recentTitle_ = new QLabel{page};
    recentTitle_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    showAll_ = new QPushButton{page};
    showAll_->setObjectName(QStringLiteral("chatShowAll"));
    showAll_->setFlat(true);
    showAll_->setFocusPolicy(Qt::NoFocus);
    showAll_->setCursor(Qt::PointingHandCursor);
    showAll_->setStyleSheet(Theme::css(QStringLiteral("QPushButton { color: #6b9bfa; border: none; background: transparent; padding: 0; min-width: 0; }")));
    connect(showAll_, &QPushButton::clicked, this, [this] {
        allShown_ = !allShown_;
        fillRecent();
    });
    row->addWidget(recentTitle_);
    row->addStretch();
    row->addWidget(showAll_);
    layout->addLayout(row);

    recent_ = new QTreeWidget{page};
    recent_->setObjectName(QStringLiteral("chatRecent"));
    recent_->setColumnCount(2);
    recent_->setHeaderHidden(true);
    recent_->setRootIsDecorated(false);
    recent_->setUniformRowHeights(true);
    recent_->setFrameShape(QFrame::NoFrame);
    recent_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    recent_->setStyleSheet(Theme::css(QStringLiteral(
        "QTreeWidget { background: transparent; border: none; outline: none; }"
        "QTreeWidget::item { padding: 5px 2px; }"
        "QTreeWidget::item:hover { background-color: #393b40; }"
        "QTreeWidget::item:selected { background-color: #2e436e; }"
    )));
    recent_->header()->setStretchLastSection(false);
    recent_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    recent_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    recent_->setContextMenuPolicy(Qt::ActionsContextMenu);
    auto* remove = new QAction{tl("Delete Chat"), recent_};
    remove->setObjectName(QStringLiteral("chatDelete"));
    remove->setShortcut(QKeySequence::Delete);
    remove->setShortcutContext(Qt::WidgetShortcut);
    connect(remove, &QAction::triggered, this, &ChatPanel::removeChosenChat);
    recent_->addAction(remove);
    connect(recent_, &QTreeWidget::itemClicked, this, [this](const QTreeWidgetItem* item) { openChat(item->data(0, kIdRole).toString()); });
    layout->addWidget(recent_, 1);
    return page;
}

QWidget* ChatPanel::createChatPage() {
    auto* content = new QWidget{this};
    views_ = new QVBoxLayout{content};
    views_->setContentsMargins(0, 0, 6, 0);
    views_->setSpacing(12);
    waiting_ = wrapped("chatWaiting", content);
    waiting_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    waiting_->setTextFormat(Qt::RichText);
    waiting_->hide();
    views_->addWidget(waiting_);

    problem_ = new QFrame{content};
    problem_->setObjectName(QStringLiteral("chatProblem"));
    problem_->setStyleSheet(Theme::css(QStringLiteral("#chatProblem { background-color: #45322b; border-radius: 8px; }")));
    auto* layout = new QVBoxLayout{problem_};
    problemText_ = wrapped("chatProblemText", problem_);
    problemText_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(problemText_);
    auto* again = new QPushButton{tl("Try Again"), problem_};
    again->setObjectName(QStringLiteral("chatAgain"));
    again->setFocusPolicy(Qt::NoFocus);
    connect(again, &QPushButton::clicked, this, &ChatPanel::askAgain);
    layout->addWidget(again, 0, Qt::AlignLeft);
    problem_->hide();
    views_->addWidget(problem_);
    views_->addStretch(1);

    chatPage_ = new QScrollArea{this};
    chatPage_->setObjectName(QStringLiteral("chatMessages"));
    chatPage_->setFrameShape(QFrame::NoFrame);
    chatPage_->setWidgetResizable(true);
    chatPage_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    chatPage_->setFocusPolicy(Qt::NoFocus);
    chatPage_->setWidget(content);
    auto* bar = chatPage_->verticalScrollBar();
    connect(bar, &QScrollBar::rangeChanged, this, &ChatPanel::followEnd);
    connect(bar, &QScrollBar::actionTriggered, this, [this, bar] { followsEnd_ = bar->sliderPosition() >= bar->maximum() - 4; });
    return chatPage_;
}

QWidget* ChatPanel::createInputBox() {
    inputBox_ = new QFrame{this};
    inputBox_->setObjectName(QStringLiteral("chatBox"));
    auto* layout = new QVBoxLayout{inputBox_};
    layout->setContentsMargins(6, 6, 6, 4);
    layout->setSpacing(2);
    pictures_ = new ChatPictureStrip{inputBox_};
    connect(pictures_, &ChatPictureStrip::changed, this, [this] { showPictures({}); });
    layout->addWidget(pictures_);
    pictureNote_ = wrapped("chatPictureNote", inputBox_);
    pictureNote_->setStyleSheet(Theme::css(QStringLiteral("color: #d6ae58;")));
    pictureNote_->hide();
    layout->addWidget(pictureNote_);
    input_ = new ChatInput{inputBox_};
    connect(input_, &ChatInput::picturesGiven, this, [this](const QMimeData& data) { showPictures(pictures_->add(data)); });
    input_->setObjectName(QStringLiteral("chatInput"));
    input_->setPlaceholderText(tl("Ask, or say what to draw. Enter sends it, Shift+Enter begins a new line."));
    input_->setStyleSheet(Theme::css(QStringLiteral("QPlainTextEdit { background: transparent; border: none; padding: 0; }")));
    input_->installEventFilter(this);
    connect(input_, &ChatInput::sent, this, &ChatPanel::send);
    connect(input_, &ChatInput::textChanged, this, [this] {
        send_->setEnabled(isAnswering() || canSend());
    });
    connect(input_, &ChatInput::escaped, this, [this] {
        if (isAnswering()) {
            stop();
        } else {
            emit leftWithEscape();
        }
    });
    layout->addWidget(input_);

    auto* row = new QHBoxLayout;
    row->setSpacing(2);
    model_ = flatButton("chatModel", inputBox_);
    model_->setPopupMode(QToolButton::InstantPopup);
    model_->setToolTip(tl("The model that answers"));
    effort_ = flatButton("chatEffort", inputBox_);
    effort_->setPopupMode(QToolButton::InstantPopup);
    effort_->setToolTip(tl("How much the model thinks before it answers. More takes longer and costs more."));
    for (auto* button : {model_, effort_}) {
        button->setStyleSheet(Theme::css(QStringLiteral("QToolButton::menu-indicator { image: none; }")));
        button->setMenu(new QMenu{button});
    }
    connect(model_->menu(), &QMenu::aboutToShow, this, &ChatPanel::fillModelMenu); // keys come and go
    send_ = flatButton("chatSend", inputBox_);
    send_->setIconSize({20, 20});
    connect(send_, &QToolButton::clicked, this, [this] {
        if (isAnswering()) {
            stop();
        } else {
            send();
        }
    });
    auto* attach = flatButton("chatAttach", inputBox_);
    attach->setIcon(CadIcons::icon(CadIconId::RasterImage, 16));
    attach->setToolTip(tl("Add a photo or a sketch with dimensions. You can also paste it or drag it here."));
    connect(attach, &QToolButton::clicked, this, &ChatPanel::choosePictures);
    row->addWidget(attach);
    row->addWidget(model_);
    row->addWidget(effort_);
    row->addStretch();
    row->addWidget(send_);
    layout->addLayout(row);
    return inputBox_;
}

void ChatPanel::fillModelMenu() {
    auto* menu = model_->menu();
    menu->clear();
    for (const auto& provider : services_.providers) {
        if (!services_.isReady(*provider)) {
            continue;
        }
        menu->addAction(provider->info().name)->setEnabled(false);
        for (const auto& model : provider->models()) {
            auto* action = menu->addAction(QStringLiteral("%1 \u2013 %2").arg(model.name, tl(model.about)));
            action->setCheckable(true);
            action->setChecked(choice_.provider == provider->info().id && choice_.model == model.id);
            connect(action, &QAction::triggered, this, [this, id = provider->info().id, model = model.id] {
                choose({id, model, choice_.effort});
            });
        }
        menu->addSeparator();
    }
    connect(menu->addAction(tl("Other Providers...")), &QAction::triggered, this, &ChatPanel::settingsRequested);
}

void ChatPanel::fillEffortMenu() {
    auto* menu = effort_->menu();
    menu->clear();
    const auto efforts = services_.provider(choice_.provider).efforts(choice_.model);
    effort_->setVisible(!efforts.empty());
    for (const auto& effort : efforts) {
        auto* action = menu->addAction(tl(effort.title));
        action->setCheckable(true);
        action->setChecked(effort.id == choice_.effort);
        if (action->isChecked()) {
            effort_->setText(action->text() + kArrow);
        }
        connect(action, &QAction::triggered, this, [this, id = effort.id] { choose({choice_.provider, choice_.model, id}); });
    }
}

void ChatPanel::choose(const assistant::ChatChoice& choice) {
    setChoice(choice);
    emit choiceMade(choice_);
}

void ChatPanel::setChoice(const assistant::ChatChoice& choice) {
    wanted_ = choice;
    settleChoice();
    refresh();
}

void ChatPanel::settleChoice() {
    choice_ = services_.valid(wanted_);
    const auto& chosen = services_.provider(choice_.provider);
    // Never from a model on this computer to one that gets the chat over the internet.
    if (chosen.info().needsKey && !services_.isReady(chosen)) {
        const auto other = std::ranges::find_if(services_.providers, [this](const auto& some) { return services_.isReady(*some); });
        if (other != services_.providers.end()) {
            choice_ = (*other)->valid({{}, {}, wanted_.effort});
        }
    }
    model_->setText(nameOfModel(choice_.model) + kArrow);
    fillEffortMenu();
}

QString ChatPanel::nameOfModel(const QString& id) const {
    for (const auto& provider : services_.providers) {
        for (const auto& model : provider->models()) {
            if (model.id == id) {
                return model.name;
            }
        }
    }
    return id;
}

bool ChatPanel::isReady() const { return on_ && services_.isReady(services_.provider(choice_.provider)); }

bool ChatPanel::isAnswering() const { return asked_ != nullptr && asked_->isAnswering(); }

void ChatPanel::stop() {
    if (isAnswering()) {
        asked_->stop();
    }
}

QString ChatPanel::whatIsMissing() const {
    if (!on_) {
        return tl("Tell a language model what to draw, or ask about MicroCAD, calculations and standards. AI Chat is off, and nothing is sent anywhere until you turn it on.");
    }
    const auto& info = services_.provider(choice_.provider).info();
    return info.needsKey ? tl("Choose a provider in the settings and enter your API key to begin.")
                         : tl("No model was found in Ollama. Start it and download a model, or choose another provider in the settings.");
}

void ChatPanel::setOn(bool on) {
    if (std::exchange(on_, on) == on) {
        return;
    }
    if (!on) {
        stop();
        if (services_.tools) {
            services_.tools->discard(); // there would be nowhere to decide
        }
    }
    refresh();
}

void ChatPanel::refresh() {
    if (isVisible()) {
        showState();
    }
}

void ChatPanel::showEvent(QShowEvent* event) {
    QDockWidget::showEvent(event);
    showState();
    if (on_) {
        for (const auto& provider : services_.providers) {
            provider->refreshModels();
        }
    }
}

void ChatPanel::showState() {
    settleChoice();
    const bool ready = isReady();
    const bool answering = isAnswering();
    if (!ready) {
        setupText_->setText(whatIsMissing());
        pages_->setCurrentWidget(setupPage_);
    } else if (recentShown_) {
        fillRecent();
        pages_->setCurrentWidget(recentPage_);
    } else {
        pages_->setCurrentWidget(chatPage_);
    }
    history_->setEnabled(ready);
    history_->setChecked(recentShown_ && allShown_);
    new_->setEnabled(ready);
    inputBox_->setVisible(ready);
    send_->setIcon(CadIcons::icon(answering ? CadIconId::ChatStop : CadIconId::ChatSend, 20));
    send_->setToolTip(answering ? tl("Stop (Esc)") : tl("Send (Enter)"));
    showPictures({});
    showUsage();
    waiting_->setVisible(answering);
    showDraft();
}

void ChatPanel::showUsage() {
    const auto usage = chat_.usage();
    usage_->setText(tl("Whole chat") + kDot + usageText(usage));
    usage_->setVisible(pages_->currentWidget() == chatPage_ && usage.tokens() > 0);
}

QString ChatPanel::footOf(std::size_t message) const {
    const auto name = nameOfModel(chat_.messages[message].model);
    const auto usage = chat_.usageSinceQuestion(message);
    return usage.tokens() == 0 ? name : name + kDot + usageText(usage);
}

void ChatPanel::showDraft() {
    if (draft_ != nullptr) {
        draft_->showWaiting(isAnswering() || running_);
    }
}

void ChatPanel::fillRecent() {
    const auto entries = services_.history.entries();
    recent_->clear();
    const auto shown = allShown_ ? entries.size() : std::min<std::size_t>(entries.size(), kFewChats);
    for (std::size_t i = 0; i < shown; ++i) {
        auto* item = new QTreeWidgetItem{recent_, {entries[i].title, ageOf(entries[i].changed)}};
        item->setData(0, kIdRole, entries[i].id);
        item->setToolTip(0, entries[i].title);
        item->setForeground(1, QColor{Shade{0xff868a91}});
    }
    recentTitle_->setText(entries.empty() ? tl("There are no chats yet.") : tl("Recent chats"));
    showAll_->setVisible(entries.size() > kFewChats);
    showAll_->setText(allShown_ ? tl("Show Fewer") : tl("Show All"));
}

void ChatPanel::removeChosenChat() {
    const auto* item = recent_->currentItem();
    if (item == nullptr) {
        return;
    }
    const auto id = item->data(0, kIdRole).toString();
    if (id == chat_.id) {
        newChat(); // first, as an answer that is stopped is saved
        allShown_ = true;
    }
    services_.history.remove(id);
    showState();
}

void ChatPanel::forgetAllChats() {
    newChat();
    services_.history.removeAll();
    refresh();
}

void ChatPanel::newChat() {
    stop();
    chat_ = assistant::Conversation::begin({});
    recentShown_ = true;
    allShown_ = false;
    showMessages();
    showState();
    focusInput();
}

void ChatPanel::openChat(const QString& id) {
    if (id != chat_.id) {
        stop();
        auto chat = services_.history.load(id);
        if (!chat) {
            showState(); // removed in the meantime, e.g. by another window
            return;
        }
        chat_ = std::move(*chat);
        showMessages();
    }
    recentShown_ = false;
    showState();
    focusInput();
}

void ChatPanel::showMessages() {
    for (auto* view : chatPage_->widget()->findChildren<ChatMessageView*>(Qt::FindDirectChildrenOnly)) {
        view->hide();
        view->deleteLater();
    }
    coming_ = nullptr;
    for (std::size_t i = 0; i < chat_.messages.size(); ++i) {
        addView(chat_.messages[i], footOf(i));
    }
    followsEnd_ = true;
    showProblem(chat_.endsWithQuestion() ? tl("This question has no answer.") : QString{});
}

ChatMessageView* ChatPanel::addView(const assistant::ChatMessage& message, const QString& foot) {
    if (message.text.isEmpty() && !message.calls.empty()) {
        return nullptr; // the results tell what it was
    }
    const bool steps = !message.results.empty();
    auto* view = new ChatMessageView{steps ? assistant::Author::Assistant : message.author, chatPage_->widget()};
    if (steps) {
        view->showSteps(stepsOf(message));
    } else {
        view->showMessage(message, foot);
    }
    views_->insertWidget(views_->indexOf(waiting_), view);
    view->show();
    return view;
}

void ChatPanel::showProblem(const QString& problem) {
    problemText_->setText(problem);
    problem_->setVisible(!problem.isEmpty());
}

bool ChatPanel::canSend() const {
    if (pictures_->isEmpty()) {
        return !input_->toPlainText().trimmed().isEmpty();
    }
    return services_.provider(choice_.provider).seesPictures(choice_.model);
}

void ChatPanel::choosePictures() {
    const auto files = QFileDialog::getOpenFileNames(this, tl("Add Pictures"), {}, imageFilter());
    showPictures(pictures_->add(files));
    focusInput();
}

void ChatPanel::showPictures(const QString& problem) {
    const bool blind = !pictures_->isEmpty() && !services_.provider(choice_.provider).seesPictures(choice_.model);
    const auto note = problem.isEmpty() && blind ? tl("This model does not see pictures. Choose another one.") : problem;
    pictureNote_->setText(note);
    pictureNote_->setVisible(!note.isEmpty());
    send_->setEnabled(isAnswering() || canSend());
}

void ChatPanel::dragEnterEvent(QDragEnterEvent* event) {
    if (isReady() && hasPictures(*event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void ChatPanel::dropEvent(QDropEvent* event) {
    event->setDropAction(Qt::CopyAction);
    event->accept();
    showPictures(pictures_->add(*event->mimeData()));
    focusInput();
}

void ChatPanel::send() {
    const auto question = input_->toPlainText().trimmed();
    if (!canSend() || isAnswering() || !isReady()) {
        return;
    }
    if (chat_.messages.empty()) {
        chat_.instructions = instructions_();
        if (services_.tools) {
            chat_.tools = services_.tools->specs();
        }
    }
    const bool draws = services_.tools && !chat_.tools.empty();
    chat_.add({.text = question, .context = draws ? services_.tools->beginTurn() : QString{}, .pictures = pictures_->take()});
    if (chat_.title.isEmpty()) {
        chat_.title = tl("Picture");
    }
    addView(chat_.messages.back());
    input_->clear();
    ask();
}

void ChatPanel::askAgain() {
    if (isAnswering() || !isReady() || chat_.messages.empty()) {
        return;
    }
    if (auto& last = chat_.messages.back(); last.author == assistant::Author::Assistant) {
        last.leftOut = true; // the half that came gives way to the new answer
    }
    ask();
}

void ChatPanel::ask() {
    rounds_ = 0;
    askedAt_.start();
    asked_ = &services_.provider(choice_.provider);
    askedChoice_ = choice_;
    recentShown_ = false;
    followsEnd_ = true;
    request();
}

void ChatPanel::request() {
    save();
    showProblem({});
    arrived_.clear();
    coming_ = nullptr;
    showWorking();
    waitTimer_->start();
    asked_->ask(chat_, askedChoice_, services_.keys->read(askedChoice_.provider));
    showState();
}

void ChatPanel::showWorking() {
    static const std::array kStars{QChar{0x00b7}, QChar{0x2722}, QChar{0x2733}, QChar{0x2736}, QChar{0x273b}, QChar{0x273d}, QChar{0x273b}, QChar{0x2736}, QChar{0x2733}, QChar{0x2722}};
    const auto seconds = askedAt_.elapsed() / 1000;
    QStringList parts{(arrived_.isEmpty() ? tl("Thinking... %1 s") : tl("Writing... %1 s")).arg(seconds)};
    if (const auto usage = chat_.messages.empty() ? assistant::ChatUsage{} : chat_.usageSinceQuestion(chat_.messages.size() - 1); usage.tokens() > 0) {
        parts.append(tl("tokens: %1").arg(programLocale().toString(usage.tokens())));
    }
    parts.append(tl("Esc stops"));
    waiting_->setText(QStringLiteral("<span style='color:#d97757'>%1</span>&nbsp; ").arg(kStars[tick_++ % kStars.size()]) + parts.join(kDot).toHtmlEscaped());
}

QString ChatPanel::detailOf(const assistant::ToolResult& result) const {
    if (result.failed) {
        return tl("did not work");
    }
    for (const auto& message : std::views::reverse(chat_.messages)) {
        const auto call = std::ranges::find(message.calls, result.id, &assistant::ToolCall::id);
        if (call != message.calls.end()) {
            return services_.tools ? services_.tools->detail(*call, result) : QString{};
        }
    }
    return {};
}

QString ChatPanel::stepsOf(const assistant::ChatMessage& message) const {
    QString rows;
    QString last;
    for (const auto& result : message.results) {
        const auto title = services_.tools ? services_.tools->title(result.name) : result.name;
        auto row = QStringLiteral("<tr><td style='color:%1; padding-top:%2px'>\u25cf&nbsp;&nbsp;</td><td style='padding-top:%2px'>%3</td></tr>")
                       .arg(Theme::css(result.failed ? QStringLiteral("#db5c5c") : QStringLiteral("#5fad65")), QString::number(rows.isEmpty() ? 0 : kStepSpace), title.toHtmlEscaped());
        const auto detail = detailOf(result);
        if (!detail.isEmpty()) {
            const auto lines = detail.toHtmlEscaped().replace(QLatin1Char{'\n'}, QStringLiteral("<br>"));
            row += Theme::css(QStringLiteral("<tr><td align='right' style='color:#6f737a'>\u2514&nbsp;</td><td style='color:#868a91'>%1</td></tr>")).arg(lines);
        }
        if (title + detail != last) { // the same thing many times is told once
            rows += row;
        }
        last = title + detail;
    }
    return QStringLiteral("<table cellspacing='0' cellpadding='0'>%1</table>").arg(rows);
}

void ChatPanel::runTools(const assistant::ChatMessage& answer) {
    const bool pictures = asked_->seesPictures(askedChoice_.model);
    assistant::ChatMessage done;
    running_ = true; // each call changes what waits for the user
    for (const auto& call : answer.calls) {
        done.results.push_back(services_.tools->run(call, pictures));
    }
    if (pictures) {
        services_.tools->showDrawn(answer.calls, done.results);
    }
    running_ = false;
    chat_.add(done);
    addView(done);
    if (++rounds_ < kMostRounds) {
        request();
        return;
    }
    services_.tools->endTurn();
    save();
    showProblem(tl("The model has taken many steps already and has not finished. Try again to let it go on."));
    showState();
}

void ChatPanel::showArrived() {
    if (arrived_.isEmpty()) {
        return;
    }
    if (coming_ == nullptr) {
        coming_ = addView({.author = assistant::Author::Assistant});
    }
    coming_->setVisible(true);
    coming_->showMessage({.author = assistant::Author::Assistant, .text = arrived_}, {});
}

void ChatPanel::finishAnswer(const assistant::ChatMessage& answer, const QString& problem) {
    drawTimer_->stop();
    waitTimer_->stop();
    arrived_.clear();
    const bool refused = answer.ending == assistant::Ending::Refused;
    if (!answer.text.isEmpty() || !answer.calls.empty() || refused) {
        chat_.add(answer);
        if (refused) {
            chat_.leaveOutLastQuestion();
        }
        if (coming_ == nullptr) {
            coming_ = addView(answer);
        }
        if (coming_ != nullptr) {
            coming_->showMessage(answer, footOf(chat_.messages.size() - 1));
        }
        save();
    } else if (!chat_.messages.empty() && answer.usage.tokens() > 0) {
        chat_.messages.back().usage += answer.usage; // paid for all the same
        save();
    }
    coming_ = nullptr;
    if (services_.tools && !answer.calls.empty()) {
        runTools(answer);
        return;
    }
    if (services_.tools) {
        services_.tools->endTurn();
    }
    showProblem(problem.isEmpty() && chat_.endsWithQuestion() ? tl("This question has no answer.") : problem);
    showState();
}

void ChatPanel::save() {
    if (!services_.history.save(chat_)) {
        setWindowTitle(tl("AI Chat (not saved)"));
        setToolTip(tl("The chat could not be saved on the disk."));
    }
}

void ChatPanel::followEnd() {
    if (followsEnd_) {
        auto* bar = chatPage_->verticalScrollBar();
        bar->setValue(bar->maximum());
    }
}

void ChatPanel::focusInput() {
    if (inputBox_->isVisible()) {
        activateWindow();
        input_->setFocus();
    }
}

bool ChatPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == input_ && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut || event->type() == QEvent::Polish)) {
        const auto color = event->type() == QEvent::FocusIn ? QStringLiteral("#3574f0") : QStringLiteral("#4e5157");
        inputBox_->setStyleSheet(Theme::css(QStringLiteral("#chatBox { background-color: #2b2d30; border: 1px solid %1; border-radius: 8px; }").arg(color)));
    }
    return QDockWidget::eventFilter(watched, event);
}

} // namespace microcad::ui
