#include <pongocad/ui/CommitPanel.hpp>

#include "DifferenceList.hpp"
#include "DifferenceText.hpp"
#include "DockTitle.hpp"
#include "FileDifference.hpp"
#include "FileGroups.hpp"
#include "GitMerge.hpp"
#include "MainWindowShared.hpp"
#include "RepositoryHint.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/GitBranches.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <expected>
#include <iterator>
#include <utility>

namespace pongocad::ui {

namespace {

using Kind = ChangedFile::Kind;

QLabel* plainLabel(const char* name, QWidget* parent) {
    auto* label = new QLabel{parent};
    label->setObjectName(QLatin1String{name});
    label->setTextFormat(Qt::PlainText); // names and messages of others
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

} // namespace

CommitPanel::CommitPanel(Actions actions, QWidget* parent) : QDockWidget{QStringLiteral("Commit"), parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("CommitPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    pool_.setMaxThreadCount(1);
    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);
    tools_ = createTools();
    layout->addWidget(tools_);
    about_ = plainLabel("commitAbout", body);
    layout->addWidget(about_);
    news_ = createNews();
    layout->addWidget(news_);
    hint_ = new RepositoryHint{
        QStringLiteral("commit"), RepositoryHint::Look::Centred,
        {.save = [this] { actions_.saveFile(); }, .saveVersion = [] {}, .create = [this] { actions_.create(); }, .share = [] {}, .help = [this] { actions_.help(); }, .clone = [this] { actions_.clone(); }}, body
    };
    layout->addWidget(hint_, 1);
    auto* parts = new QSplitter{Qt::Vertical, body};
    parts->setChildrenCollapsible(false);
    parts->addWidget(createFiles());
    parts->addWidget(createDetails());
    parts->addWidget(createMessage());
    parts->setStretchFactor(0, 3);
    parts->setStretchFactor(1, 3);
    parts->setStretchFactor(2, 1);
    main_ = parts;
    layout->addWidget(main_, 1);
    layout->addStretch(0);
    setWidget(body);
    setMinimumWidth(260);

    wait_ = new QTimer{this}; // while the user draws or goes through the list
    wait_->setSingleShot(true);
    wait_->setInterval(std::chrono::milliseconds{300});
    connect(wait_, &QTimer::timeout, this, &CommitPanel::readContents);
    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) {
            refresh();
            choiceChanged();
        } else {
            changes_->drop();
        }
    });
    showState();
}

CommitPanel::~CommitPanel() {
    stop_ = true;
    stopTalking_ = true;
    askedContents_ = askedContents_ + 1;
    pool_.waitForDone(); // a commit is not broken off
}

QWidget* CommitPanel::createTools() {
    auto* tools = new QWidget{this};
    auto* layout = new QHBoxLayout{tools};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    const auto add = [&](CadIconId icon, const QString& tip, const char* name) {
        auto* button = new QToolButton{tools};
        button->setObjectName(QLatin1String{name});
        button->setIcon(CadIcons::icon(icon, 16));
        button->setIconSize({16, 16});
        button->setAutoRaise(true);
        button->setToolTip(tip);
        layout->addWidget(button);
        return button;
    };
    connect(add(CadIconId::Refresh, tl("Look for changes again"), "commitRefresh"), &QToolButton::clicked, this, [this] {
        showResult({});
        refresh();
    });
    rollBack_ = add(CadIconId::RollBack, tl("Roll back: makes files as they are in the last commit"), "commitRollBack");
    connect(rollBack_, &QToolButton::clicked, this, &CommitPanel::rollBack);
    difference_ = add(CadIconId::FileCompare, tl("Shows the changes of the file in a tab, beside the last commit (double click)"), "commitDifference");
    connect(difference_, &QToolButton::clicked, this, &CommitPanel::showDifference);
    const auto addTalk = [&](CadIconId icon, const char* name, Talk talk, void (CommitPanel::*work)()) {
        auto* button = add(icon, {}, name);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        connect(button, &QToolButton::clicked, this, [this, talk, work] {
            if (talk_ == talk) {
                stopTalking_ = true;
            } else {
                (this->*work)();
            }
        });
        return button;
    };
    get_ = addTalk(CadIconId::Fetch, "commitGet", Talk::Getting, &CommitPanel::getCommits);
    send_ = addTalk(CadIconId::Push, "commitSend", Talk::Sending, &CommitPanel::sendWaiting);
    layout->addStretch(1);
    merge_ = add(CadIconId::Merge, tl("Merge: adds the changes from another branch to this one"), "commitMerge");
    connect(merge_, &QToolButton::clicked, this, &CommitPanel::mergeBranches);
    branch_ = add(CadIconId::Branch, {}, "commitBranch");
    branch_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    branch_->setPopupMode(QToolButton::InstantPopup);
    auto* branches = new QMenu{branch_};
    branches->setStyleSheet(popupMenuStyleSheet());
    branch_->setMenu(branches);
    connect(branches, &QMenu::aboutToShow, this, &CommitPanel::fillBranches);
    return tools;
}

QWidget* CommitPanel::createNews() {
    auto* part = new QWidget{this};
    auto* row = new QHBoxLayout{part};
    row->setContentsMargins(0, 0, 0, 0);
    newsText_ = plainLabel("commitNews", part);
    row->addWidget(newsText_, 1);
    getNews_ = new QPushButton{tl("Get and Merge"), part};
    getNews_->setObjectName(QStringLiteral("commitGetNews"));
    row->addWidget(getNews_);
    connect(getNews_, &QPushButton::clicked, this, &CommitPanel::getCommits);
    return part;
}

void CommitPanel::fillBranches() {
    auto* menu = branch_->menu();
    menu->clear();
    const auto add = [&](const QString& name) {
        auto* action = menu->addAction(QString{name}.replace(QLatin1Char{'&'}, QStringLiteral("&&")));
        connect(action, &QAction::triggered, this, [this, name] { switchTo(name); });
        return action;
    };
    connect(menu->addAction(CadIcons::icon(CadIconId::Branch, 16), tl("New Branch...")), &QAction::triggered, this, &CommitPanel::addBranch);
    connect(menu->addAction(CadIcons::icon(CadIconId::Merge, 16), tl("Merge Changes...")), &QAction::triggered, this, &CommitPanel::mergeBranches);
    if (!state_.beforeMerge.isEmpty()) {
        connect(menu->addAction(CadIcons::icon(CadIconId::RollBack, 16), tl("Withdraw the Merge")), &QAction::triggered, this, &CommitPanel::withdrawMerge);
    }
    menu->addSeparator();
    for (const auto& name : state_.branches) {
        auto* action = add(name);
        action->setCheckable(true);
        action->setChecked(name == state_.branch);
    }
    if (!state_.serverBranches.isEmpty()) {
        menu->addSection(tl("Only on the server"));
        std::ranges::for_each(state_.serverBranches, add);
    }
}

QWidget* CommitPanel::createFiles() {
    files_ = createFileGroups(QStringLiteral("commitFiles"), this);
    connect(files_, &QTreeWidget::itemChanged, this, &CommitPanel::tickChanged);
    connect(files_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        const auto* file = fileOf(row);
        chosen_ = file != nullptr ? file->name : QString{};
        choiceChanged();
    });
    connect(files_, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (!ticked_.isValid() || ticked_.hasExpired(QApplication::doubleClickInterval())) { // not two quick clicks on the box
            showDifference();
        }
    });
    return files_;
}

QWidget* CommitPanel::createDetails() {
    auto* part = new QWidget{this};
    auto* layout = new QVBoxLayout{part};
    layout->setContentsMargins(0, 0, 0, 0);
    summary_ = plainLabel("commitSummary", part);
    layout->addWidget(summary_);
    details_ = new QStackedWidget{part};
    lines_ = new DifferenceText{details_};
    lines_->setObjectName(QStringLiteral("commitLines"));
    auto* changes = new QTreeWidget{details_};
    changes->setObjectName(QStringLiteral("commitChanges"));
    changes_ = new PastDifferences{*changes, {
        .show = [this](PastChange change) {
            if (const auto* file = fileOf(files_->currentItem())) {
                actions_.show(pathOf(*file), std::move(change));
            }
        },
        .hide = actions_.hide,
    }};
    details_->addWidget(changes);
    details_->addWidget(lines_);
    layout->addWidget(details_, 1);
    return part;
}

QWidget* CommitPanel::createMessage() {
    auto* part = new QWidget{this};
    auto* layout = new QVBoxLayout{part};
    layout->setContentsMargins(0, 0, 0, 0);
    message_ = new QPlainTextEdit{part};
    message_->setObjectName(QStringLiteral("commitMessage"));
    message_->setPlaceholderText(tl("What has changed, for example “windows moved by 20 cm”"));
    message_->setTabChangesFocus(true);
    message_->setMinimumHeight(message_->fontMetrics().lineSpacing() * 3);
    layout->addWidget(message_, 1);
    signOff_ = new QCheckBox{tl("Sign off"), part};
    signOff_->setObjectName(QStringLiteral("commitSignOff"));
    signOff_->setToolTip(tl("Adds a line with your name and e-mail address to the description. With it you say that you may share what you commit. Many open source projects ask for it. Remembered for this repository."));
    connect(signOff_, &QCheckBox::toggled, this, &CommitPanel::setSignsOff);
    layout->addWidget(signOff_);
    result_ = plainLabel("commitResult", part);
    layout->addWidget(result_);
    showResult({});
    auto* row = new QHBoxLayout;
    const auto add = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, part};
        button->setObjectName(QLatin1String{name});
        row->addWidget(button);
        return button;
    };
    commit_ = add(QStringLiteral("Commit"), "commitButton");
    commitAndSend_ = add(tl("Commit and Push"), "commitAndSend");
    row->addStretch(1);
    layout->addLayout(row);
    connect(message_, &QPlainTextEdit::textChanged, this, &CommitPanel::updateButtons);
    connect(commit_, &QPushButton::clicked, this, [this] { commit(false); });
    connect(commitAndSend_, &QPushButton::clicked, this, [this] { commit(true); });
    return part;
}

void CommitPanel::setFile(const QString& path, const QStringList& unsaved) {
    if (path == path_ && unsaved == unsaved_) {
        if (const auto* file = fileOf(files_->currentItem()); isVisible() && file != nullptr && unsaved_.contains(path_) && !committing_) {
            wait_->start(); // it may have been drawn on
        }
        return;
    }
    path_ = path;
    unsaved_ = unsaved;
    if (const auto* file = fileOf(files_->currentItem()); file != nullptr && QFileInfo{path}.canonicalFilePath() != pathOf(*file)) {
        changes_->forget(); // it was over that drawing
    }
    refresh();
}

void CommitPanel::refresh() {
    if (path_.isEmpty() || !canHaveVersions(path_)) {
        askedContents_ = askedContents_ + 1;
        trouble_.clear();
        showRepository({});
        return;
    }
    if (reading_) {
        again_ = true;
        return;
    }
    read();
}

void CommitPanel::waitUntilRead() {
    askedContents_ = askedContents_ + 1; // what has not begun yet is not worth it
    pool_.waitForDone();
    choiceChanged();
}

void CommitPanel::read() {
    reading_ = true;
    again_ = false;
    showState();
    const auto root = state_.root;
    constexpr int kFirst = 1; // before the contents of drawings
    // The root is known only after the first reading; until then nothing is trusted.
    pool_.start([this, path = path_, unsaved = unsaved_, trusted = !root.isEmpty() && actions_.isTrusted(root)] {
        auto state = readRepository(path, unsaved, trusted, &stop_);
        QMetaObject::invokeMethod(this, [this, path, state = std::move(state)]() mutable {
            reading_ = false;
            if (path_.isEmpty() || !canHaveVersions(path_)) {
                next_ = {};
                return; // another drawing in the meantime
            }
            if (path == path_ || again_) {
                trouble_ = state ? QString{} : state.error();
                showRepository(state ? std::move(*state) : RepositoryState{});
            }
            if (again_) {
                read();
            } else if (const auto next = std::exchange(next_, {})) {
                next();
            }
        }, Qt::QueuedConnection);
    }, kFirst);
}

void CommitPanel::showRepository(RepositoryState state) {
    if (state != state_) {
        if (state.root != state_.root) {
            ticks_.clear();
            showResult({});
        }
        state_ = std::move(state);
        fillFiles();
        const QSignalBlocker quiet{signOff_};
        signOff_->setChecked(state_.signsOff);
    }
    showState();
    actions_.waiting(std::ranges::any_of(state_.files, [](const auto& file) { return isDrawing(file) || isScript(file); }));
    choiceChanged(); // the drawing may have been saved with other contents
}

bool CommitPanel::isTickedAtFirst(const ChangedFile& file) const {
    // Nothing goes with a commit by accident: new files only when they are what is being worked on.
    const bool followed = file.kind == Kind::Changed || file.kind == Kind::Unsaved;
    return (isDrawing(file) || isScript(file)) && (followed || (file.kind == Kind::New && QFileInfo{path_}.canonicalFilePath() == pathOf(file)));
}

void CommitPanel::fillFiles() {
    const QSignalBlocker quiet{files_};
    QTreeWidgetItem* current = nullptr;
    fillFileGroups(*files_, state_.files, [&](QTreeWidgetItem& row, std::size_t i) {
        const auto& file = state_.files[i];
        const auto tick = ticks_.find(file.name);
        row.setCheckState(0, (tick != ticks_.end() ? tick->second : isTickedAtFirst(file)) ? Qt::Checked : Qt::Unchecked);
        current = file.name == chosen_ ? &row : current;
    });
    files_->setCurrentItem(current);
    chosen_ = current != nullptr ? chosen_ : QString{};
}

void CommitPanel::showState() {
    const bool ready = !state_.root.isEmpty();
    QString text = trouble_;
    using Link = RepositoryHint::Link;
    const bool hinted = path_.isEmpty() || !canHaveVersions(path_);
    if (path_.isEmpty()) {
        hint_->ask(tl("Save the file first: a commit is made of files."), {Link::Save, Link::Clone, Link::Help});
    } else if (!hasGit()) {
        hint_->ask(tl("Git is not installed on this computer. HISTORY can keep versions of the drawing without it."), {Link::Download, Link::Help});
    } else if (hinted) {
        hint_->ask(tl("This file is not in a git repository. A repository keeps the history of all files of a folder."), {Link::Create, Link::Clone, Link::Help});
    } else if (!ready && text.isEmpty()) {
        text = tl("Looking for changes...");
    } else if (state_.merging) {
        text = tl("Branches are being merged. Finish that in the program where it began.");
    } else if (ready && state_.files.empty()) {
        text = tl("Nothing has changed since the last commit.");
    }
    about_->setText(text);
    about_->setVisible(!hinted && !text.isEmpty());
    hint_->setVisible(hinted);
    newsText_->setText(tl("New commits on the server: %1").arg(state_.waiting));
    news_->setVisible(ready && state_.waiting > 0 && !state_.merging);
    main_->setVisible(ready);
    tools_->setVisible(ready);
    const bool onBranch = !state_.branch.startsWith(QLatin1Char{'('}); // or "(detached)"
    const auto name = onBranch ? state_.branch : tl("no branch");
    constexpr int kWidest = 150;
    branch_->setText(branch_->fontMetrics().elidedText(name, Qt::ElideMiddle, kWidest));
    branch_->setToolTip(tl("Branch: %1").arg(name).toHtmlEscaped());
    updateButtons();
}

QString CommitPanel::pathOf(const ChangedFile& file) const { return QDir{state_.root}.filePath(file.name); }

const ChangedFile* CommitPanel::fileOf(const QTreeWidgetItem* row) const { return fileOfRow(state_.files, row); }

std::vector<ChangedFile> CommitPanel::ticked() const {
    std::vector<ChangedFile> out;
    for (int i = 0; i < files_->topLevelItemCount(); ++i) {
        const auto* heading = files_->topLevelItem(i);
        for (int j = 0; j < heading->childCount(); ++j) {
            if (heading->child(j)->checkState(0) == Qt::Checked) {
                out.push_back(*fileOf(heading->child(j)));
            }
        }
    }
    return out;
}

void CommitPanel::tickChanged(QTreeWidgetItem* row) {
    if (const auto* file = fileOf(row)) {
        ticked_.start();
        ticks_.insert_or_assign(file->name, row->checkState(0) == Qt::Checked);
        updateButtons();
    }
}

void CommitPanel::updateButtons() {
    const auto count = ticked().size();
    const bool canCommit = !committing_ && !state_.merging && count > 0 && !message_->toPlainText().trimmed().isEmpty();
    const bool onBranch = !state_.branch.startsWith(QLatin1Char{'('}); // or "(detached)": nowhere to send it
    commit_->setEnabled(canCommit);
    commit_->setToolTip(tl("Files to be committed: %1. Files with changes are saved first.").arg(count));
    commitAndSend_->setEnabled(canCommit && onBranch);
    commitAndSend_->setToolTip(tl("The same, and then the commits go to the server."));
    rollBack_->setEnabled(!committing_ && !state_.merging && std::ranges::any_of(state_.files, [](const auto& file) { return file.kind != Kind::New; }));
    branch_->setEnabled(!committing_ && !state_.merging);
    merge_->setEnabled(!committing_ && !state_.merging && onBranch && state_.hasCommits);
    difference_->setEnabled(fileOf(files_->currentItem()) != nullptr);
    const auto showTalk = [this](QToolButton& button, CadIconId icon, Talk talk, int count, const QString& tip) {
        const bool now = talk_ == talk;
        button.setIcon(CadIcons::icon(now ? CadIconId::ChatStop : icon, 16));
        button.setText(!now && count > 0 ? QString::number(count) : QString{});
        button.setToolTip(now ? tl("Stop") : tip);
    };
    showTalk(
        *send_, CadIconId::Push, Talk::Sending, state_.unsent,
        state_.unsent > 0 ? tl("Push: sends the commits that are not on the server yet. There are: %1").arg(state_.unsent) : tl("Push: sends the commits that are not on the server yet.")
    );
    showTalk(*get_, CadIconId::Fetch, Talk::Getting, state_.waiting, tl("Get and merge: looks for new commits on the server and adds them to this branch"));
    const bool canTalk = !committing_ && onBranch && state_.hasCommits;
    send_->setEnabled(talk_ == Talk::Sending || (canTalk && (state_.unsent > 0 || state_.server.isEmpty())));
    get_->setEnabled(talk_ == Talk::Getting || (canTalk && !state_.merging));
    getNews_->setEnabled(canTalk);
}

void CommitPanel::choiceChanged() {
    askedContents_ = askedContents_ + 1;
    const auto* file = fileOf(files_->currentItem());
    difference_->setEnabled(file != nullptr);
    const bool drawn = file != nullptr && isDrawing(*file);
    details_->setCurrentIndex(file == nullptr || drawn ? 0 : 1);
    if (!drawn || file->kind == Kind::Deleted) {
        contents_.reset();
        changes_->clear();
    }
    if (file == nullptr || (drawn && file->kind == Kind::Deleted)) {
        wait_->stop();
        summary_->setText(file == nullptr ? tl("Choose a file to see what has changed in it.") : tl("This drawing was deleted."));
        return;
    }
    if (isVisible() && !committing_) { // the old list stays until there is a new one
        wait_->start();
    }
}

void CommitPanel::readContents() {
    const auto* file = fileOf(files_->currentItem());
    if (file == nullptr || committing_) {
        return;
    }
    if (!isDrawing(*file)) {
        readText(*file);
        return;
    }
    if (!contents_) {
        summary_->setText(tl("Reading the changes..."));
    }
    askedContents_ = askedContents_ + 1;
    const auto path = pathOf(*file);
    pool_.start([this, asked = askedContents_.load(), path, kind = file->kind, open = actions_.document(path)]() mutable {
        if (asked != askedContents_) {
            return;
        }
        auto read = std::make_shared<const DrawingDifference>(differenceOfDrawing(path, kind, std::move(open)));
        QMetaObject::invokeMethod(this, [this, asked, contents = std::move(read)] {
            if (asked == askedContents_) {
                showDrawing(contents);
            }
        }, Qt::QueuedConnection);
    });
}

void CommitPanel::showDrawing(std::shared_ptr<const DrawingDifference> contents) {
    contents_ = std::move(contents);
    if (contents_->kind == Kind::New || !contents_->trouble.isEmpty()) {
        changes_->clear();
    } else {
        changes_->fill({contents_, &contents_->before}, contents_->comparison);
    }
    summary_->setText(summaryOf(*contents_));
}

void CommitPanel::readText(const ChangedFile& file) {
    askedContents_ = askedContents_ + 1;
    const auto path = pathOf(file);
    pool_.start([this, asked = askedContents_.load(), path, kind = file.kind, open = actions_.text(path)] {
        if (asked != askedContents_) {
            return;
        }
        auto read = std::make_shared<const LinesDifference>(differenceOfLines(path, kind, open));
        QMetaObject::invokeMethod(this, [this, asked, contents = std::move(read)] {
            if (asked == askedContents_) {
                showText(*contents);
            }
        }, Qt::QueuedConnection);
    });
}

void CommitPanel::showText(const LinesDifference& contents) {
    lines_->fill(contents.before, contents.now, contents.changes);
    summary_->setText(summaryOf(contents));
}

void CommitPanel::showDifference() {
    if (const auto* file = fileOf(files_->currentItem())) {
        actions_.showDifference(state_.root, ChangedFile{*file}); // the list may be filled again
    }
}

void CommitPanel::forgetChange() { changes_->forget(); }

void CommitPanel::showResult(const QString& text) {
    result_->setText(text);
    result_->setVisible(!text.isEmpty());
}

void CommitPanel::begin(const std::function<bool()>& work) {
    if (committing_) {
        return;
    }
    committing_ = true;
    updateButtons();
    if (!work()) {
        committing_ = false;
        updateButtons();
    }
}

std::optional<bool> CommitPanel::askForPrograms(bool canDoWithout) {
    const bool trusted = actions_.isTrusted(state_.root);
    return trusted || state_.runs.isEmpty() ? std::optional{trusted} : actions_.allowPrograms(RepositoryState{state_}, canDoWithout);
}

void CommitPanel::setSignsOff(bool on) {
    if (const auto done = ui::setSignsOff(state_.root, on); !done) {
        showResult(done.error());
        const QSignalBlocker quiet{signOff_};
        signOff_->setChecked(state_.signsOff);
        return;
    }
    state_.signsOff = on;
    refresh(); // what is being read now may still have the old answer
}

void CommitPanel::commit(bool andSend) {
    begin([&] { return beginCommit(andSend); });
}

bool CommitPanel::beginCommit(bool andSend) {
    auto files = ticked();
    const auto description = message_->toPlainText().trimmed();
    if (files.empty() || description.isEmpty()) {
        return false;
    }
    // Asked before the commit, so that it does not end halfway.
    if (andSend && state_.server.isEmpty()) {
        addServerAnd([this] { commit(true); });
        return false;
    }
    const auto state = state_;
    const auto trusted = askForPrograms(true);
    if (!trusted) {
        return false;
    }
    if (andSend && !actions_.isTrusted(state.root) && !state.serverRuns.isEmpty() && !actions_.allowServer(state)) {
        return false;
    }
    if (!actions_.askAuthor(state.root)) {
        return false;
    }
    QStringList paths;
    for (const auto& file : files) {
        paths << QDir{state.root}.filePath(file.name);
    }
    if (!actions_.save(paths)) {
        return false;
    }
    if (const auto large = tooLargeForServers(state, files, *trusted); !large.empty()) {
        const auto answer = actions_.askAboutLarge(large);
        if (answer == LargeFiles::LeaveOut) {
            std::erase_if(files, [&](const ChangedFile& file) { return std::ranges::contains(large, file); });
        }
        if (answer == LargeFiles::Cancel || files.empty()) {
            return false;
        }
    }
    showResult(tl("Committing..."));
    pool_.start([this, state, files, description, trusted = *trusted, andSend] {
        QMetaObject::invokeMethod(this, [this, andSend, done = commitFiles(state, files, description, trusted)] { committed(done, andSend); }, Qt::QueuedConnection);
    });
    return true;
}

void CommitPanel::committed(const std::expected<void, QString>& done, bool andSend) {
    committing_ = false;
    if (done) {
        showResult(tl("Committed: %1").arg(message_->toPlainText().trimmed().section(QLatin1Char{'\n'}, 0, 0)));
        message_->clear();
        ticks_.clear();
        actions_.committed();
    } else {
        showResult(done.error());
    }
    if (done && andSend) {
        send(); // reads the changes when it ends
        return;
    }
    refresh();
    updateButtons();
}

void CommitPanel::rollBack() {
    begin([this] {
        std::vector<ChangedFile> files;
        std::ranges::copy_if(state_.files, std::back_inserter(files), [](const auto& file) { return file.kind != Kind::New; });
        const auto state = state_;
        files = actions_.chooseForRollBack(files, chosen_);
        if (files.empty()) {
            return false;
        }
        const auto trusted = askForPrograms(!needsPrograms(state));
        if (!trusted) {
            return false;
        }
        QStringList paths;
        for (const auto& file : files) {
            paths << QDir{state.root}.filePath(file.name);
        }
        changeFiles(
            state, *trusted, [files](const RepositoryState& from, bool mayRun) { return ui::rollBack(from, files, mayRun); },
            {.done = tl("Files rolled back: %1").arg(files.size()), .given = paths}
        );
        return true;
    });
}

void CommitPanel::switchTo(const QString& branch) {
    if (branch == state_.branch) {
        return;
    }
    begin([&] {
        const auto trusted = askForPrograms(!needsPrograms(state_));
        if (!trusted || !actions_.saveAll(state_.root)) {
            return false;
        }
        changeFiles(
            state_, *trusted, [branch](const RepositoryState& from, bool mayRun) { return switchBranch(from, branch, mayRun); }, {.done = tl("Now on the branch: %1").arg(branch)}
        );
        return true;
    });
}

void CommitPanel::addBranch() {
    begin([this] {
        const auto trusted = askForPrograms(!needsPrograms(state_));
        const auto name = trusted ? actions_.nameBranch(state_) : std::nullopt;
        if (!name) {
            return false;
        }
        changeFiles(
            state_, *trusted, [name = *name](const RepositoryState& from, bool mayRun) { return createBranch(from, name, mayRun); }, {.done = tl("Now on the branch: %1").arg(*name)}
        );
        return true;
    });
}

void CommitPanel::changeFiles(const RepositoryState& state, bool trusted, Work work, Said said) {
    showResult(tl("Git is working..."));
    actions_.filesMayChange();
    pool_.start([this, state, trusted, work = std::move(work), said = std::move(said)] {
        QMetaObject::invokeMethod(this, [this, said, done = work(state, trusted)] {
            committing_ = false;
            showResult(done ? said.done : done.error());
            actions_.filesChanged(done ? said.given : QStringList{});
            actions_.committed(); // another branch has other commits
            refresh();
            updateButtons();
            if (said.then) {
                said.then(done);
            }
        }, Qt::QueuedConnection);
    });
}

void CommitPanel::mergeBranches() {
    if (state_.root.isEmpty() || !merge_->isEnabled()) {
        return; // the panel tells about it
    }
    if (state_.branches.size() + state_.serverBranches.size() < 2) {
        showResult(tl("There is only one branch here, so there is nothing to merge. You make another one with New Branch."));
        return;
    }
    mergeFrom({});
}

void CommitPanel::mergeFrom(const QString& other) {
    begin([&] {
        const auto trusted = askForPrograms(!needsPrograms(state_));
        if (!trusted || !actions_.saveAll(state_.root)) {
            return false;
        }
        showResult({});
        auto merge = actions_.chooseMerge(state_, *trusted, other);
        if (!merge) {
            refresh(); // files may have been saved
            return false;
        }
        if (merge->questions() > 0) {
            actions_.askAboutMerge(std::move(merge));
            return false;
        }
        return beginMerge(std::move(merge), {});
    });
}

void CommitPanel::finishMerge(std::shared_ptr<const BranchMerge> merge, MergeAnswers answers) {
    if (committing_) {
        actions_.notMerged(tl("Git is working..."));
        return;
    }
    begin([&] { return beginMerge(std::move(merge), std::move(answers)); });
    if (!committing_) {
        actions_.notMerged({});
    }
}

bool CommitPanel::beginMerge(std::shared_ptr<const BranchMerge> merge, MergeAnswers answers) {
    if (!actions_.saveAll(merge->state.root) || (!merge->forward && !actions_.askAuthor(merge->state.root))) {
        return false;
    }
    const auto text = merge->isFromServer() && !merge->forward ? tl("Changes from %1 are in %2. Now you can push yours.") : tl("Changes from %1 are in %2.");
    const auto said = text.arg(merge->other, merge->state.branch);
    changeFiles(
        merge->state, merge->trusted, [merge, answers = std::move(answers)](const RepositoryState&, bool) { return ui::finishMerge(*merge, answers); },
        {.done = said, .then = [this, merge](const auto& done) { done ? actions_.merged(merge) : actions_.notMerged(done.error()); }}
    );
    return true;
}

void CommitPanel::withdrawMerge() {
    if (reading_) {
        next_ = [this] { withdrawMerge(); };
        return;
    }
    if (state_.root.isEmpty() || committing_) {
        return;
    }
    begin([this] {
        if (!state_.beforeMerge.isEmpty() && !actions_.mayWithdrawMerge()) {
            return false;
        }
        const auto trusted = askForPrograms(!needsPrograms(state_));
        if (!trusted || !actions_.saveAll(state_.root)) {
            return false;
        }
        changeFiles(
            state_, *trusted, [](const RepositoryState& from, bool mayRun) { return ui::withdrawMerge(from, mayRun); },
            {.done = tl("The merge was withdrawn."), .then = [this](const auto& done) {
                if (done) {
                    actions_.mergeWithdrawn();
                }
            }}
        );
        return true;
    });
}

void CommitPanel::addServerAnd(std::function<void()> next) {
    const auto root = state_.root;
    if (!actions_.addServer(root)) {
        return;
    }
    next_ = [this, root, next = std::move(next)] {
        if (state_.root == root && !state_.server.isEmpty()) {
            next();
        }
    };
    refresh();
}

void CommitPanel::sendWaiting() {
    if (state_.root.isEmpty() || committing_) {
        return; // the panel tells about it
    }
    if (!state_.hasCommits || (!state_.server.isEmpty() && state_.unsent == 0)) {
        showResult(tl("There are no commits to push."));
    } else if (state_.server.isEmpty()) {
        addServerAnd([this] { sendWaiting(); });
    } else if (send_->isEnabled()) {
        send();
    }
}

void CommitPanel::askForServer() {
    if (state_.server.isEmpty() && !state_.root.isEmpty()) {
        (void)actions_.addServer(state_.root);
    } else if (!state_.server.isEmpty()) {
        showResult(tl("This repository has a server already: %1").arg(state_.server));
    }
}

bool CommitPanel::beginTalk(Talk talk, const QString& text) {
    committing_ = true;
    if (!actions_.isTrusted(state_.root) && !state_.serverRuns.isEmpty() && !actions_.allowServer(RepositoryState{state_})) {
        committing_ = false;
        refresh();
        updateButtons();
        return false;
    }
    talk_ = talk;
    stopTalking_ = false;
    updateButtons();
    showResult(text);
    return true;
}

void CommitPanel::endTalk(const QString& text) {
    committing_ = false;
    talk_ = Talk::None;
    showResult(text);
    refresh();
    updateButtons();
}

void CommitPanel::send() {
    const auto state = state_; // the questions let other events in
    if (committing_ || !beginTalk(Talk::Sending, tl("Pushing..."))) {
        return;
    }
    pool_.start([this, state] {
        QMetaObject::invokeMethod(this, [this, done = sendCommits(state, &stopTalking_)] { sent(done); }, Qt::QueuedConnection);
    });
}

void CommitPanel::sent(const std::expected<void, SendingTrouble>& done) {
    if (!done && done.error().behind) {
        next_ = [this, root = state_.root] {
            if (state_.root == root && actions_.mayGetCommits()) {
                getCommits();
            }
        };
    }
    endTalk(done ? tl("The commits are on the server.") : done.error().text.isEmpty() ? tl("Pushing was stopped.") : done.error().text);
}

void CommitPanel::getCommits() {
    if (state_.root.isEmpty() || committing_) {
        return; // the panel tells about it
    }
    if (!state_.hasCommits) {
        showResult(tl("There are no commits here yet, so there is nothing to merge with. Make the first one."));
        return;
    }
    if (!get_->isEnabled()) {
        return;
    }
    if (state_.server.isEmpty()) {
        addServerAnd([this] { getCommits(); });
        return;
    }
    const auto state = state_;
    if (!beginTalk(Talk::Getting, tl("Looking for new commits on the server..."))) {
        return;
    }
    pool_.start([this, state] {
        QMetaObject::invokeMethod(this, [this, done = ui::getCommits(state, &stopTalking_)] { got(done); }, Qt::QueuedConnection);
    });
}

void CommitPanel::got(const std::expected<void, QString>& done) {
    if (!done) {
        endTalk(done.error().isEmpty() ? tl("Getting commits was stopped.") : done.error());
        return;
    }
    next_ = [this, root = state_.root] {
        if (state_.root != root) {
            return;
        }
        if (state_.waiting == 0) {
            showResult(tl("There are no new commits on the server."));
        } else if (get_->isEnabled()) {
            mergeFrom(state_.upstream);
        }
    };
    endTalk({});
}

} // namespace pongocad::ui
