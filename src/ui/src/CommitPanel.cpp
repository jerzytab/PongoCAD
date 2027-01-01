#include <pongocad/ui/CommitPanel.hpp>

#include "CodeColors.hpp"
#include "DifferenceList.hpp"
#include "DifferenceText.hpp"
#include "DockTitle.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <expected>
#include <utility>

namespace pongocad::ui {

namespace {

using Kind = ChangedFile::Kind;

constexpr int kFileRole = Qt::UserRole; ///< the index in RepositoryState::files

bool isDrawing(const ChangedFile& file) { return formatForPath(toPath(file.name)).has_value(); }

bool isScript(const ChangedFile& file) { return isScriptFile(file.name); }

QString shownKind(Kind kind) {
    switch (kind) {
        case Kind::New: return tl("new file");
        case Kind::Changed: return tl("changed file");
        case Kind::Deleted: return tl("deleted file");
        case Kind::Unsaved: return tl("not saved yet");
    }
    return {};
}

QLabel* plainLabel(const char* name, QWidget* parent) {
    auto* label = new QLabel{parent};
    label->setObjectName(QLatin1String{name});
    label->setTextFormat(Qt::PlainText); // names and messages of others
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

} // namespace

/// How the drawing differs from the one in the last commit.
struct CommitPanel::Contents {
    QString trouble{};
    bool isNew{false};
    core::model::Document before{};
    core::commands::Comparison comparison{};
    std::size_t objects{0};
};

struct CommitPanel::TextContents {
    QString trouble{};
    QStringList before{};
    QStringList now{};
    std::vector<LineChange> changes{};
};

CommitPanel::CommitPanel(Actions actions, QWidget* parent) : QDockWidget{QStringLiteral("Commit"), parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("CommitPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    pool_.setMaxThreadCount(1);
    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);
    about_ = plainLabel("commitAbout", body);
    layout->addWidget(about_);
    create_ = new QPushButton{tl("Create Repository..."), body};
    create_->setObjectName(QStringLiteral("commitCreate"));
    layout->addWidget(create_, 0, Qt::AlignLeft);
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
    connect(create_, &QPushButton::clicked, this, [this] { actions_.create(); });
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
    stopSending_ = true;
    askedContents_ = askedContents_ + 1;
    pool_.waitForDone(); // a commit is not broken off
}

QWidget* CommitPanel::createFiles() {
    files_ = new QTreeWidget{this};
    files_->setObjectName(QStringLiteral("commitFiles"));
    files_->setHeaderHidden(true);
    files_->setColumnCount(2);
    files_->setUniformRowHeights(true);
    files_->header()->setStretchLastSection(false);
    files_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    files_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    files_->setTextElideMode(Qt::ElideMiddle);
    connect(files_, &QTreeWidget::itemChanged, this, &CommitPanel::tickChanged);
    connect(files_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        const auto* file = fileOf(row);
        chosen_ = file != nullptr ? file->name : QString{};
        choiceChanged();
    });
    connect(files_, &QTreeWidget::itemDoubleClicked, this, [this](const QTreeWidgetItem* row) {
        if (const auto* file = fileOf(row); file != nullptr && isScript(*file) && file->kind != Kind::Deleted) {
            actions_.openScript(pathOf(*file));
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
    result_ = plainLabel("commitResult", part);
    layout->addWidget(result_);
    showResult({});
    branch_ = plainLabel("commitBranch", part);
    layout->addWidget(branch_);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    const auto add = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, part};
        button->setObjectName(QLatin1String{name});
        row->addWidget(button);
        return button;
    };
    send_ = add({}, "commitSend");
    commitAndSend_ = add(tl("Commit and Send"), "commitAndSend");
    commit_ = add(QStringLiteral("Commit"), "commitButton");
    layout->addLayout(row);
    connect(message_, &QPlainTextEdit::textChanged, this, &CommitPanel::updateButtons);
    connect(commit_, &QPushButton::clicked, this, [this] { commit(false); });
    connect(commitAndSend_, &QPushButton::clicked, this, [this] { commit(true); });
    connect(send_, &QPushButton::clicked, this, [this] {
        if (sending_) {
            stopSending_ = true;
        } else {
            sendWaiting();
        }
    });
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
                return; // another drawing in the meantime
            }
            if (path == path_ || again_) {
                trouble_ = state ? QString{} : state.error();
                showRepository(state ? std::move(*state) : RepositoryState{});
            }
            if (again_) {
                read();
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
    const bool othersOpen = files_->topLevelItemCount() > 0 && files_->topLevelItem(files_->topLevelItemCount() - 1)->isExpanded();
    files_->clear();
    QTreeWidgetItem* current = nullptr;
    const auto addGroup = [&](const QString& title, auto belongs, std::optional<CadIconId> icon) {
        QList<QTreeWidgetItem*> rows;
        for (std::size_t i = 0; i < state_.files.size(); ++i) {
            const auto& file = state_.files[i];
            if (!belongs(file)) {
                continue;
            }
            auto* row = new QTreeWidgetItem{{QDir::toNativeSeparators(file.name), shownKind(file.kind)}};
            const auto tick = ticks_.find(file.name);
            row->setCheckState(0, (tick != ticks_.end() ? tick->second : isTickedAtFirst(file)) ? Qt::Checked : Qt::Unchecked);
            row->setData(0, kFileRole, static_cast<int>(i));
            row->setToolTip(0, QDir::toNativeSeparators(file.name).toHtmlEscaped());
            if (icon) {
                row->setIcon(0, CadIcons::icon(*icon, 16));
            }
            current = file.name == chosen_ ? row : current;
            rows << row;
        }
        if (rows.isEmpty()) {
            return;
        }
        auto* heading = new QTreeWidgetItem{files_, {title.arg(rows.size())}};
        heading->setFlags(Qt::ItemIsEnabled);
        heading->addChildren(rows);
        heading->setExpanded(icon || othersOpen);
        heading->setFirstColumnSpanned(true);
    };
    addGroup(tl("Drawings: %1"), isDrawing, CadIconId::FileDrawing);
    addGroup(tl("Scripts: %1"), isScript, CadIconId::ScriptEditor);
    addGroup(tl("Other files: %1"), [](const auto& file) { return !isDrawing(file) && !isScript(file); }, std::nullopt);
    files_->setCurrentItem(current);
    chosen_ = current != nullptr ? chosen_ : QString{};
}

void CommitPanel::showState() {
    const bool ready = !state_.root.isEmpty();
    QString text = trouble_;
    bool canCreate = false;
    if (path_.isEmpty()) {
        text = tl("Save the file first: a commit is made of files.");
    } else if (!hasGit()) {
        text = tl("Git is not installed on this computer. HISTORY can keep versions of the drawing without it.");
    } else if (!canHaveVersions(path_)) {
        canCreate = true;
        text = tl("This file is not in a git repository. A repository keeps the history of all files of a folder.");
    } else if (!ready && text.isEmpty()) {
        text = tl("Looking for changes...");
    } else if (state_.merging) {
        text = tl("Branches are being merged. Finish that in the program where it began.");
    } else if (ready && state_.files.empty()) {
        text = tl("Nothing has changed since the last commit.");
    }
    about_->setText(text);
    about_->setVisible(!text.isEmpty());
    create_->setVisible(canCreate);
    main_->setVisible(ready);
    QStringList branch{tl("Branch: %1").arg(state_.branch)};
    if (state_.unsent > 0) {
        branch << tl("commits to send: %1").arg(state_.unsent);
    }
    branch_->setText(branch.join(QStringLiteral(", ")));
    updateButtons();
}

QString CommitPanel::pathOf(const ChangedFile& file) const { return QDir{state_.root}.filePath(file.name); }

const ChangedFile* CommitPanel::fileOf(const QTreeWidgetItem* row) const {
    const auto at = row != nullptr ? row->data(0, kFileRole) : QVariant{};
    return at.isValid() ? &state_.files[static_cast<std::size_t>(at.toInt())] : nullptr;
}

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
    commitAndSend_->setVisible(!state_.server.isEmpty());
    if (sending_) {
        send_->setText(tl("Stop"));
        send_->setToolTip({});
        send_->setEnabled(true);
    } else if (state_.server.isEmpty()) {
        send_->setText(tl("Add Server..."));
        send_->setToolTip(tl("Where the commits are to be sent, for example a repository on GitHub."));
        send_->setEnabled(!committing_);
    } else {
        send_->setText(tl("Send"));
        send_->setToolTip(tl("Sends the commits that are not on the server yet."));
        send_->setEnabled(!committing_ && onBranch && state_.unsent > 0);
    }
}

void CommitPanel::choiceChanged() {
    askedContents_ = askedContents_ + 1;
    const auto* file = fileOf(files_->currentItem());
    const bool drawn = file != nullptr && isDrawing(*file);
    details_->setCurrentIndex(file == nullptr || drawn ? 0 : 1);
    if (!drawn || file->kind == Kind::Deleted) {
        contents_.reset();
        changes_->clear();
    }
    if (file == nullptr || (drawn && file->kind == Kind::Deleted)) {
        wait_->stop();
        summary_->setText(file == nullptr ? tl("Choose a file to see what has changed in it.") : QString{});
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
    pool_.start([this, asked = askedContents_.load(), path, isNew = file->kind == Kind::New, open = actions_.document(path)]() mutable {
        if (asked != askedContents_) {
            return;
        }
        auto out = std::make_shared<Contents>();
        out->isNew = isNew;
        auto now = open ? std::expected<LoadedDrawing, QString>{LoadedDrawing{.document = std::move(*open)}} : loadDrawing(toPath(path));
        auto then = isNew ? std::expected<LoadedDrawing, QString>{} : loadCommitted(path);
        if (!now || !then) {
            out->trouble = now ? then.error() : now.error();
        } else {
            out->objects = now->document.entityCount();
            out->before = std::move(then->document);
            if (!isNew) {
                out->comparison = core::commands::compareDrawings(out->before, now->document);
            }
        }
        QMetaObject::invokeMethod(this, [this, asked, contents = std::shared_ptr<const Contents>{std::move(out)}] {
            if (asked == askedContents_) {
                showContents(contents);
            }
        }, Qt::QueuedConnection);
    });
}

void CommitPanel::showContents(std::shared_ptr<const Contents> contents) {
    contents_ = std::move(contents);
    if (contents_->isNew || !contents_->trouble.isEmpty()) {
        changes_->clear();
        summary_->setText(contents_->trouble.isEmpty() ? tl("A new drawing. Objects: %1").arg(contents_->objects) : contents_->trouble);
        return;
    }
    changes_->fill({contents_, &contents_->before}, contents_->comparison);
    const auto count = contents_->comparison.changes.size();
    QStringList lines{count == 0 ? tl("No objects have changed since the last commit.") : tl("Changes since the last commit: %1").arg(count)};
    lines << otherDifferences(contents_->comparison);
    summary_->setText(lines.join(QLatin1Char{'\n'}));
}

void CommitPanel::readText(const ChangedFile& file) {
    askedContents_ = askedContents_ + 1;
    const auto path = pathOf(file);
    pool_.start([this, asked = askedContents_.load(), path, kind = file.kind, open = actions_.text(path)] {
        if (asked != askedContents_) {
            return;
        }
        constexpr qint64 kLargest = 5'000'000;
        auto out = std::make_shared<TextContents>();
        const auto take = [&](const QByteArray& bytes, QStringList& lines) {
            if (bytes.size() > kLargest || bytes.contains('\0')) {
                out->trouble = tl("The changes of this file cannot be shown: it is not a text, or it is too large.");
            } else {
                lines = linesOf(decodedText(bytes).text);
            }
        };
        if (open) {
            out->now = linesOf(*open);
        } else if (kind != Kind::Deleted) {
            if (QFile now{path}; now.open(QIODevice::ReadOnly)) {
                take(now.read(kLargest + 1), out->now);
            } else {
                out->trouble = now.errorString();
            }
        }
        if (kind != Kind::New) {
            if (const auto then = committedFile(path)) {
                take(*then, out->before);
            } else {
                out->trouble = then.error();
            }
        }
        if (out->trouble.isEmpty()) {
            out->changes = differentLines(out->before, out->now);
        }
        QMetaObject::invokeMethod(this, [this, asked, contents = std::shared_ptr<const TextContents>{std::move(out)}] {
            if (asked == askedContents_) {
                showText(*contents);
            }
        }, Qt::QueuedConnection);
    });
}

void CommitPanel::showText(const TextContents& contents) {
    lines_->fill(contents.before, contents.now, contents.changes);
    if (!contents.trouble.isEmpty()) {
        summary_->setText(contents.trouble);
        return;
    }
    int added = 0;
    int removed = 0;
    for (const auto& change : contents.changes) {
        added += change.added;
        removed += change.removed;
    }
    summary_->setText(contents.changes.empty() ? tl("No lines have changed since the last commit.") : tl("Lines added: %1, removed: %2").arg(added).arg(removed));
}

void CommitPanel::forgetChange() { changes_->forget(); }

void CommitPanel::showResult(const QString& text) {
    result_->setText(text);
    result_->setVisible(!text.isEmpty());
}

void CommitPanel::commit(bool andSend) {
    if (committing_) {
        return;
    }
    committing_ = true; // the questions let other events in
    updateButtons();
    if (!beginCommit(andSend)) {
        committing_ = false;
        updateButtons();
    }
}

bool CommitPanel::beginCommit(bool andSend) {
    const auto files = ticked();
    const auto description = message_->toPlainText().trimmed();
    if (files.empty() || description.isEmpty()) {
        return false;
    }
    const auto state = state_;
    bool trusted = actions_.isTrusted(state.root);
    if (!trusted && !state.runs.isEmpty()) {
        const auto allowed = actions_.allowPrograms(state);
        if (!allowed) {
            return false;
        }
        trusted = *allowed;
    }
    // Asked before the commit, so that it does not end halfway.
    if (andSend && !actions_.isTrusted(state.root) && !state.sendingRuns.isEmpty() && !actions_.allowSending(state)) {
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
    showResult(tl("Committing..."));
    pool_.start([this, state, files, description, trusted, andSend] {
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

void CommitPanel::sendWaiting() {
    if (state_.root.isEmpty() || committing_) {
        return; // the panel tells about it
    }
    if (state_.server.isEmpty()) {
        actions_.addServer(state_.root);
    } else if (state_.unsent == 0) {
        showResult(tl("There are no commits to send."));
    } else if (send_->isEnabled()) {
        send();
    }
}

void CommitPanel::askForServer() {
    if (state_.server.isEmpty() && !state_.root.isEmpty()) {
        actions_.addServer(state_.root);
    } else if (!state_.server.isEmpty()) {
        showResult(tl("This repository has a server already: %1").arg(state_.server));
    }
}

void CommitPanel::send() {
    if (committing_) {
        return;
    }
    committing_ = true;
    const auto state = state_;
    if (!actions_.isTrusted(state.root) && !state.sendingRuns.isEmpty() && !actions_.allowSending(state)) {
        committing_ = false;
        refresh();
        updateButtons();
        return;
    }
    sending_ = true;
    stopSending_ = false;
    updateButtons();
    showResult(tl("Sending..."));
    pool_.start([this, state] {
        QMetaObject::invokeMethod(this, [this, done = sendCommits(state, &stopSending_)] { sent(done); }, Qt::QueuedConnection);
    });
}

void CommitPanel::sent(const std::expected<void, QString>& done) {
    committing_ = false;
    sending_ = false;
    showResult(done ? tl("The commits are on the server.") : done.error().isEmpty() ? tl("Sending was stopped.") : done.error());
    refresh();
    updateButtons();
}

} // namespace pongocad::ui
