#include <pongocad/ui/HistoryPanel.hpp>

#include "CodeColors.hpp"
#include "DifferenceList.hpp"
#include "DifferenceText.hpp"
#include "DockTitle.hpp"
#include "FileGroups.hpp"
#include "RepositoryHint.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/GitChanges.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QSettings>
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
#include <utility>

namespace pongocad::ui {

namespace {

using Kind = ChangedFile::Kind;

const QString kOnlyFileKey = QStringLiteral("history/onlyFile");
constexpr int kDescriptionLines = 4;

QString shownDate(const DrawingVersion& version) { return programLocale().toString(version.date, QLocale::ShortFormat); }

QString authorOf(const DrawingVersion& version) { return version.commit.isEmpty() ? tl("saved here") : version.author; }

QString textOf(const DrawingVersion& version) {
    QStringList about{shownDate(version), authorOf(version)};
    if (!version.commit.isEmpty()) {
        constexpr qsizetype kShort = 8;
        about << version.commit.left(kShort);
    }
    QStringList lines{version.description, about.join(QStringLiteral(", "))};
    if (!version.more.isEmpty()) {
        lines << QString{} << version.more;
    }
    return lines.join(QLatin1Char{'\n'});
}

QToolButton* buttonOf(QAction* action, QWidget* parent) {
    auto* button = new QToolButton{parent};
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setIconSize({16, 16});
    QObject::connect(action, &QAction::visibleChanged, button, [action, button] { button->setVisible(action->isVisible()); });
    return button;
}

} // namespace

/// What a version changed since the one before, or since the other chosen one.
struct HistoryPanel::Contents {
    QString trouble{};
    bool isDeleted{false};
    std::optional<DrawingVersion> older{}; ///< none: nothing to compare with
    core::model::Document before{};
    core::commands::Comparison comparison{};
    std::size_t objects{0}; ///< of the newer one
};

struct HistoryPanel::TextContents {
    QString trouble{};
    bool untilNow{false};
    QStringList before{};
    QStringList now{};
    std::vector<LineChange> changes{};
};

HistoryPanel::HistoryPanel(Actions actions, QWidget* parent) : QDockWidget{tl("History"), parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("HistoryPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
    pool_.setMaxThreadCount(1); // two large drawings are in memory at once already
    createActions();

    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(0, 0, 0, 0);
    hint_ = new RepositoryHint{
        QStringLiteral("history"), RepositoryHint::Look::List,
        {.save = [this] { actions_.saveFile(); }, .saveVersion = [this] { actions_.save(); }, .create = [this] { actions_.create(); }, .share = [this] { actions_.share(); }, .help = [this] { actions_.help(); }}, body
    };
    layout->addWidget(hint_);
    splitter_ = new QSplitter{body};
    layout->addWidget(splitter_);
    splitter_->setObjectName(QStringLiteral("historySplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->addWidget(createList());
    splitter_->addWidget(createFiles());
    splitter_->addWidget(createDetails());
    splitter_->setStretchFactor(0, 4);
    splitter_->setStretchFactor(1, 3);
    splitter_->setStretchFactor(2, 4);
    setWidget(body);
    setMinimumWidth(260);

    wait_ = new QTimer{this}; // going through the list with the arrow keys reads only the last one
    wait_->setSingleShot(true);
    wait_->setInterval(std::chrono::milliseconds{200});
    connect(wait_, &QTimer::timeout, this, &HistoryPanel::readChosen);
    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible && stale_) {
            read();
        }
        if (!visible) {
            changes_->drop();
        }
    });
    showState();
    choiceChanged();
}

HistoryPanel::~HistoryPanel() {
    askedContents_ = askedContents_ + 1;
    pool_.waitForDone();
}

void HistoryPanel::createActions() {
    const auto add = [this](CadIconId icon, const QString& text, const char* name) {
        auto* action = new QAction{CadIcons::icon(icon, 16), text, this};
        action->setObjectName(QLatin1String{name});
        return action;
    };
    save_ = add(CadIconId::FileVersion, tl("Save &Version..."), "historySave");
    compare_ = add(CadIconId::FileCompare, {}, "historyCompare");
    open_ = add(CadIconId::OpenFile, tl("Open as a Copy"), "historyOpen");
    remove_ = add(CadIconId::ModErase, tl("Delete Version..."), "historyRemove");
    connect(save_, &QAction::triggered, this, [this] { actions_.save(); });
    connect(compare_, &QAction::triggered, this, &HistoryPanel::compareChosen);
    connect(open_, &QAction::triggered, this, [this] {
        if (const auto wanted = subject(); wanted && wanted->newer) {
            actions_.open(wanted->path, *wanted->newer);
        }
    });
    connect(remove_, &QAction::triggered, this, [this] { actions_.remove(DrawingVersion{list_.versions[chosen().front()]}); });
}

QWidget* HistoryPanel::createList() {
    auto* side = new QWidget{this};
    auto* layout = new QVBoxLayout{side};
    layout->setContentsMargins(8, 6, 4, 8);
    layout->setSpacing(6);
    auto* top = new QHBoxLayout;
    top->setSpacing(2);
    search_ = new QLineEdit{side};
    search_->setObjectName(QStringLiteral("historySearch"));
    search_->setPlaceholderText(tl("Search versions"));
    search_->setClearButtonEnabled(true);
    top->addWidget(search_, 1);
    for (auto* action : {save_, compare_, open_, remove_}) {
        top->addWidget(buttonOf(action, side));
    }
    layout->addLayout(top);
    onlyFile_ = new QCheckBox{tl("Only this file"), side};
    onlyFile_->setObjectName(QStringLiteral("historyOnlyFile"));
    onlyFile_->setToolTip(tl("Only the versions of the open file, also those saved without git, in place of all commits of the repository"));
    onlyFile_->setChecked(QSettings{}.value(kOnlyFileKey, false).toBool());
    layout->addWidget(onlyFile_);
    connect(onlyFile_, &QCheckBox::clicked, this, [this](bool only) {
        QSettings{}.setValue(kOnlyFileKey, only);
        follow();
    });

    state_ = new QLabel{side};
    state_->setObjectName(QStringLiteral("historyState"));
    state_->setTextFormat(Qt::PlainText);
    state_->setWordWrap(true);
    layout->addWidget(state_);

    versions_ = new QTreeWidget{side};
    versions_->setObjectName(QStringLiteral("versions"));
    versions_->setHeaderLabels({tl("Description"), tl("Author"), tl("Date")});
    versions_->setRootIsDecorated(false);
    versions_->setUniformRowHeights(true);
    versions_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    versions_->header()->setStretchLastSection(false);
    versions_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    versions_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    versions_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    versions_->setContextMenuPolicy(Qt::ActionsContextMenu);
    versions_->addActions({compare_, open_, remove_});
    layout->addWidget(versions_, 1);

    connect(search_, &QLineEdit::textChanged, this, &HistoryPanel::filter);
    connect(versions_, &QTreeWidget::itemSelectionChanged, this, &HistoryPanel::choiceChanged);
    connect(versions_, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (!isWhole_) { // a commit has many files
            compareChosen();
        }
    });
    return side;
}

QWidget* HistoryPanel::createFiles() {
    auto* side = new QWidget{this};
    auto* layout = new QVBoxLayout{side};
    layout->setContentsMargins(4, 6, 4, 8);
    layout->setSpacing(6);
    fileList_ = createFileGroups(QStringLiteral("historyFiles"), side);
    layout->addWidget(fileList_, 1);
    description_ = new QPlainTextEdit{side};
    description_->setObjectName(QStringLiteral("historyDescription"));
    description_->setReadOnly(true);
    description_->setMinimumHeight((description_->fontMetrics().lineSpacing() * kDescriptionLines) + 12);
    layout->addWidget(description_);
    connect(fileList_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        const auto* file = fileOfRow(files_, row);
        if (file == nullptr) {
            return;
        }
        chosenFile_ = file->name;
        askedContents_ = askedContents_ + 1;
        contents_.reset();
        changes_->clear();
        lines_->clear();
        summary_->setText(tl("Reading the changes..."));
        updateActions();
        wait_->start();
    });
    connect(fileList_, &QTreeWidget::itemDoubleClicked, this, [this](const QTreeWidgetItem* row) {
        if (const auto* file = fileOfRow(files_, row); file != nullptr && (isDrawing(*file) || isScript(*file))) {
            if (const auto path = QDir{root_}.filePath(file->name); QFileInfo::exists(path)) {
                actions_.openFile(path);
            }
        }
    });
    return side;
}

QWidget* HistoryPanel::createDetails() {
    auto* side = new QWidget{this};
    auto* layout = new QVBoxLayout{side};
    layout->setContentsMargins(4, 6, 8, 8);
    layout->setSpacing(6);
    summary_ = new QLabel{side};
    summary_->setObjectName(QStringLiteral("historySummary"));
    summary_->setTextFormat(Qt::PlainText);
    summary_->setWordWrap(true);
    layout->addWidget(summary_);
    details_ = new QStackedWidget{side};
    lines_ = new DifferenceText{details_};
    lines_->setObjectName(QStringLiteral("historyLines"));
    auto* changes = new QTreeWidget{details_};
    changes->setObjectName(QStringLiteral("historyChanges"));
    changes_ = new PastDifferences{*changes, {
        .show = [this](PastChange change) {
            if (const auto wanted = subject()) {
                emit changeShown();
                actions_.show(wanted->path, std::move(change));
            }
        },
        .hide = actions_.hide,
    }};
    details_->addWidget(changes);
    details_->addWidget(lines_);
    layout->addWidget(details_, 1);
    return side;
}

void HistoryPanel::resizeEvent(QResizeEvent* event) {
    QDockWidget::resizeEvent(event);
    constexpr int kWide = 700;
    splitter_->setOrientation(width() < kWide ? Qt::Vertical : Qt::Horizontal);
}

void HistoryPanel::setFile(const QString& path) {
    if (path == path_) {
        return;
    }
    path_ = path;
    isScript_ = isScriptFile(path);
    if (const auto wanted = subject(); wanted && QFileInfo{path}.canonicalFilePath() != QFileInfo{wanted->path}.canonicalFilePath()) {
        changes_->forget(); // it was over that drawing
    }
    follow();
}

void HistoryPanel::follow() {
    root_ = path_.isEmpty() || !hasGit() ? QString{} : repositoryOf(path_);
    onlyFile_->setVisible(!root_.isEmpty());
    isWhole_ = !root_.isEmpty() && !onlyFile_->isChecked();
    save_->setVisible(!isWhole_ && !isScript_);
    remove_->setVisible(!isWhole_ && !isScript_);
    const QString source = isWhole_ ? root_ + QLatin1Char{'/'} : path_;
    if (source == source_) {
        updateActions();
        return;
    }
    source_ = source;
    fileList_->setVisible(isWhole_);
    description_->setMaximumHeight(isWhole_ ? description_->minimumHeight() : QWIDGETSIZE_MAX);
    chosenFile_.clear();
    showVersions({});
    choiceChanged();
    stale_ = true;
    if (isVisible()) {
        read();
    } else {
        showState();
    }
}

void HistoryPanel::refresh() {
    follow(); // there may be a repository now
    stale_ = true;
    if (isVisible()) {
        read();
    }
}

void HistoryPanel::waitUntilRead() {
    askedContents_ = askedContents_ + 1; // what has not begun yet is not worth it
    pool_.waitForDone();
    if (const auto count = chosen().size(); !contents_ && (count == 1 || count == 2)) {
        wait_->start(); // it was given up above
    }
}

void HistoryPanel::read() {
    stale_ = false;
    const int asked = ++asked_;
    reading_ = !path_.isEmpty();
    showState();
    if (!reading_) {
        return;
    }
    constexpr int kFirst = 1; // before the contents of versions
    pool_.start([this, asked, path = path_, root = isWhole_ ? root_ : QString{}] {
        VersionList read;
        if (root.isEmpty()) {
            read = allVersions(path);
        } else if (auto commits = repositoryVersions(root)) {
            read.versions = std::move(*commits);
        } else {
            read.troubles << commits.error();
        }
        QMetaObject::invokeMethod(this, [this, asked, list = std::move(read)]() mutable {
            if (asked == asked_) {
                reading_ = false;
                showVersions(std::move(list));
            }
        }, Qt::QueuedConnection);
    }, kFirst);
}

void HistoryPanel::showVersions(VersionList list) {
    if (list == list_) { // the choice stays
        showState();
        return;
    }
    std::vector<DrawingVersion> before;
    for (const auto at : chosen()) {
        before.push_back(list_.versions[at]);
    }
    list_ = std::move(list);
    {
        const QSignalBlocker quiet{versions_};
        versions_->clear();
        for (const auto& version : list_.versions) {
            auto* row = new QTreeWidgetItem{versions_, {version.description, authorOf(version), shownDate(version)}};
            row->setIcon(0, CadIcons::icon(version.commit.isEmpty() ? CadIconId::FileVersion : CadIconId::VersionCommit, 16));
            row->setToolTip(0, version.description.toHtmlEscaped());
            row->setSelected(std::ranges::contains(before, version));
        }
    }
    filter();
    choiceChanged();
}

void HistoryPanel::filter() {
    const auto wanted = search_->text().trimmed();
    for (std::size_t i = 0; i < list_.versions.size(); ++i) {
        const auto& version = list_.versions[i];
        auto* row = versions_->topLevelItem(static_cast<int>(i));
        const bool found = textOf(version).contains(wanted, Qt::CaseInsensitive) || version.commit.startsWith(wanted, Qt::CaseInsensitive);
        row->setHidden(!found);
        if (!found) {
            row->setSelected(false); // nobody would see what is compared or deleted
        }
    }
    showState();
}

void HistoryPanel::showState() {
    save_->setEnabled(!path_.isEmpty());
    QString text = list_.troubles.join(QLatin1Char{'\n'});
    if (path_.isEmpty()) {
        text = tl("Save the file first: its versions are kept beside it.");
    } else if (list_.versions.empty() && text.isEmpty()) {
        text = reading_ ? tl("Reading the versions...")
                        : isWhole_ ? tl("This repository has no commits yet. COMMIT makes the first one.")
                        : isScript_ ? tl("This script has no commits yet. COMMIT makes one.")
                        : tl("This drawing has no versions yet. Save one before a larger change, to compare it or bring parts of it back later.");
    }
    state_->setText(text);
    state_->setVisible(!text.isEmpty());
    showHint();
}

void HistoryPanel::showHint() {
    using Link = RepositoryHint::Link;
    // While reading, what was there stays, so that nothing flickers.
    const bool nothing = list_.versions.empty() && list_.troubles.isEmpty() && (!reading_ || !hint_->isHidden());
    const bool hinted = path_.isEmpty() || (nothing && !canHaveVersions(path_));
    if (path_.isEmpty()) {
        hint_->ask(tl("Save the file first: its versions are kept beside it."), {Link::Save, Link::Help});
    } else if (hinted) {
        const auto about = hasGit() ? tl("To keep the history of this file:") : tl("Git, which keeps the history of files, is not installed on this computer.");
        if (hasGit() && isScript_) {
            hint_->ask(about, {Link::Share, Link::Create, Link::Help});
        } else if (hasGit()) {
            hint_->ask(about, {Link::Share, Link::Create, Link::SaveVersion, Link::Help});
        } else if (isScript_) {
            hint_->ask(about, {Link::Download, Link::Help});
        } else {
            hint_->ask(about, {Link::Download, Link::SaveVersion, Link::Help});
        }
    }
    hint_->setVisible(hinted);
    splitter_->setVisible(!hinted);
}

std::vector<std::size_t> HistoryPanel::chosen() const {
    std::vector<std::size_t> out;
    for (int i = 0; i < versions_->topLevelItemCount(); ++i) {
        if (versions_->topLevelItem(i)->isSelected()) {
            out.push_back(static_cast<std::size_t>(i));
        }
    }
    return out;
}

std::optional<HistoryPanel::Subject> HistoryPanel::subject() const {
    const auto rows = chosen();
    if (path_.isEmpty() || rows.empty() || rows.size() > 2) {
        return std::nullopt;
    }
    const auto& newer = list_.versions[rows.front()];
    if (!isWhole_) {
        const std::size_t before = rows.size() > 1 ? rows.back() : rows.front() + 1;
        return Subject{path_, {path_}, before < list_.versions.size() ? std::optional{list_.versions[before]} : std::nullopt, newer};
    }
    const auto* file = fileOfRow(files_, fileList_->currentItem());
    if (file == nullptr) {
        return std::nullopt;
    }
    Subject out{QDir{root_}.filePath(file->name), *file, std::nullopt, std::nullopt};
    if (file->kind != Kind::New) {
        out.older = rows.size() > 1 ? list_.versions[rows.back()] : DrawingVersion{.commit = newer.commit + QLatin1Char{'^'}, .date = {}, .author = {}, .description = {}, .file = {}};
        out.older->file = file->before.isEmpty() ? file->name : file->before;
    }
    if (file->kind != Kind::Deleted) {
        out.newer = newer;
        out.newer->file = file->name;
    }
    return out;
}

void HistoryPanel::updateActions() {
    const auto rows = chosen();
    const bool two = rows.size() == 2;
    const auto wanted = subject();
    const bool drawing = wanted ? isDrawing(wanted->file) : !isScript_;
    const bool there = wanted && wanted->newer && rows.size() == 1;
    compare_->setEnabled((there && QFileInfo::exists(wanted->path)) || (two && drawing && !isWhole_)); // others are compared by choosing them
    compare_->setText(!drawing ? tl("Compare with the Present Text") : two ? tl("Compare Both Versions") : tl("Compare with the Drawing"));
    compare_->setToolTip(!drawing ? tl("Shows how the text as it is now differs from this version.")
                         : two    ? tl("Opens the newer of the two as a copy and shows how it differs from the older one.")
                                  : tl("Shows on the drawing what has changed since this version. Choose two versions to compare them with each other."));
    open_->setEnabled(there && (drawing || isScript(wanted->file)));
    remove_->setEnabled(there && !wanted->newer->saved.isEmpty());
    remove_->setToolTip(tl("Only versions saved here can be deleted, not those in git."));
}

void HistoryPanel::choiceChanged() {
    const auto rows = chosen();
    const bool some = rows.size() == 1 || rows.size() == 2;
    askedContents_ = askedContents_ + 1;
    contents_.reset();
    changes_->clear();
    lines_->clear();
    filesRead_ = false;
    files_.clear();
    {
        const QSignalBlocker quiet{fileList_};
        fileList_->clear();
    }
    QStringList texts;
    if (some) {
        for (const auto row : rows) {
            texts << textOf(list_.versions[row]);
        }
    }
    description_->setPlainText(texts.join(QStringLiteral("\n\n")));
    summary_->setText(some ? tl("Reading the changes...") : rows.empty() ? tl("Choose a version to see what it changed.") : QString{});
    updateActions();
    if (some) {
        wait_->start();
    } else {
        wait_->stop();
    }
}

void HistoryPanel::readChosen() {
    if (isWhole_ && !filesRead_) {
        readFiles();
    } else {
        readContents();
    }
}

void HistoryPanel::readFiles() {
    const auto rows = chosen();
    if (rows.empty()) {
        return;
    }
    const auto older = rows.size() > 1 ? list_.versions[rows.back()].commit : QString{};
    pool_.start([this, asked = askedContents_.load(), root = root_, commit = list_.versions[rows.front()].commit, older] {
        if (asked != askedContents_) {
            return;
        }
        QMetaObject::invokeMethod(this, [this, asked, files = filesOfVersion(root, commit, older)]() mutable {
            if (asked == askedContents_) {
                showFiles(std::move(files));
            }
        }, Qt::QueuedConnection);
    });
}

void HistoryPanel::showFiles(std::expected<std::vector<ChangedFile>, QString> files) {
    filesRead_ = true;
    if (!files) {
        summary_->setText(files.error());
        return;
    }
    files_ = std::move(*files);
    QTreeWidgetItem* first = nullptr;
    QTreeWidgetItem* same = nullptr; // as in the commit before, or the one at hand
    QTreeWidgetItem* here = nullptr;
    {
        const QSignalBlocker quiet{fileList_};
        fillFileGroups(*fileList_, files_, [&](QTreeWidgetItem& row, std::size_t i) {
            const auto& name = files_[i].name;
            first = first != nullptr ? first : &row;
            same = name == chosenFile_ ? &row : same;
            here = QDir{root_}.filePath(name) == QFileInfo{path_}.absoluteFilePath() ? &row : here;
        });
    }
    if (first == nullptr) {
        summary_->setText(tl("No files have changed."));
        return;
    }
    const auto wanted = chosenFile_; // only what the user has chosen is looked for again
    auto* row = same != nullptr ? same : here != nullptr ? here : first;
    row->parent()->setExpanded(true);
    fileList_->setCurrentItem(row);
    chosenFile_ = same != nullptr ? wanted : QString{};
    wait_->stop();
    readContents();
}

void HistoryPanel::readContents() {
    const auto wanted = subject();
    if (!wanted) {
        return;
    }
    const bool drawing = isDrawing(wanted->file);
    details_->setCurrentIndex(drawing ? 0 : 1);
    if (!drawing) {
        readLines(false);
        return;
    }
    pool_.start([this, asked = askedContents_.load(), path = wanted->path, newer = wanted->newer, older = wanted->older] {
        if (asked != askedContents_) {
            return;
        }
        auto out = std::make_shared<Contents>();
        out->older = older;
        out->isDeleted = !newer;
        if (newer) {
            const auto now = loadAnyVersion(path, *newer);
            auto then = older ? loadAnyVersion(path, *older) : std::expected<LoadedDrawing, QString>{};
            if (!now || !then) {
                out->trouble = now ? then.error() : now.error();
            } else {
                out->objects = now->document.entityCount();
                out->before = std::move(then->document);
                if (older) {
                    out->comparison = core::commands::compareDrawings(out->before, now->document);
                }
            }
        }
        QMetaObject::invokeMethod(this, [this, asked, contents = std::shared_ptr<const Contents>{std::move(out)}] {
            if (asked == askedContents_) {
                showContents(contents);
            }
        }, Qt::QueuedConnection);
    });
}

void HistoryPanel::showContents(std::shared_ptr<const Contents> contents) {
    contents_ = std::move(contents);
    if (!contents_->trouble.isEmpty()) {
        summary_->setText(contents_->trouble);
        return;
    }
    if (contents_->isDeleted) {
        summary_->setText(tl("This drawing was deleted."));
        return;
    }
    if (!contents_->older) {
        summary_->setText((isWhole_ ? tl("A new drawing. Objects: %1") : tl("The first version. Objects: %1")).arg(contents_->objects));
        return;
    }
    changes_->fill({contents_, &contents_->before}, contents_->comparison);
    QStringList lines;
    const auto count = contents_->comparison.changes.size();
    if (!contents_->older->date.isValid()) { // the commit before, of which only its files matter
        lines << (count == 0 ? tl("No objects have changed in this commit.") : tl("Objects changed in this commit: %1").arg(count));
    } else if (count == 0) {
        lines << tl("No objects have changed since the version of %1.").arg(shownDate(*contents_->older));
    } else {
        lines << tl("Changes since the version of %1: %2").arg(shownDate(*contents_->older)).arg(count);
    }
    lines << otherDifferences(contents_->comparison);
    summary_->setText(lines.join(QLatin1Char{'\n'}));
}

void HistoryPanel::readLines(bool untilNow) {
    const auto wanted = subject();
    if (!wanted) {
        return;
    }
    askedContents_ = askedContents_ + 1;
    const auto newer = untilNow ? std::nullopt : wanted->newer;
    const auto older = untilNow ? wanted->newer : wanted->older;
    pool_.start([this, asked = askedContents_.load(), path = wanted->path, newer, older, untilNow, open = untilNow ? actions_.text(wanted->path) : std::nullopt] {
        if (asked != askedContents_) {
            return;
        }
        auto out = std::make_shared<TextContents>();
        out->untilNow = untilNow;
        const auto take = [&](std::expected<QStringList, QString> text, QStringList& lines) {
            if (text) {
                lines = std::move(*text);
            } else {
                out->trouble = text.error();
            }
        };
        if (older) {
            take(versionOfFile(path, *older).and_then(shownLines), out->before);
        }
        if (newer) {
            take(versionOfFile(path, *newer).and_then(shownLines), out->now);
        }
        if (open) {
            out->now = linesOf(*open);
        } else if (untilNow) {
            QFile file{path};
            take(file.open(QIODevice::ReadOnly) ? shownLines(file.read(kLargestShown + 1)) : std::unexpected{file.errorString()}, out->now);
        }
        if (out->trouble.isEmpty()) {
            out->changes = differentLines(out->before, out->now);
        }
        QMetaObject::invokeMethod(this, [this, asked, contents = std::shared_ptr<const TextContents>{std::move(out)}] {
            if (asked == askedContents_) {
                showLines(*contents);
            }
        }, Qt::QueuedConnection);
    });
}

void HistoryPanel::showLines(const TextContents& contents) {
    lines_->fill(contents.before, contents.now, contents.changes);
    if (!contents.trouble.isEmpty()) {
        summary_->setText(contents.trouble);
        return;
    }
    const auto [added, removed] = countLines(contents.changes);
    summary_->setText((contents.untilNow ? tl("Since this version until now: lines added: %1, removed: %2") : tl("Lines added: %1, removed: %2")).arg(added).arg(removed));
}

void HistoryPanel::forgetChange() { changes_->forget(); }

void HistoryPanel::compareChosen() {
    // Copies: the list may be read again in the meantime.
    const auto rows = chosen();
    const auto wanted = subject();
    if (!wanted || !compare_->isEnabled()) {
        return;
    }
    if (!isDrawing(wanted->file)) {
        wait_->stop();
        details_->setCurrentIndex(1);
        readLines(true);
    } else if (rows.size() == 1) {
        actions_.compare(wanted->path, *wanted->newer);
    } else {
        actions_.compareBoth(DrawingVersion{list_.versions[rows.back()]}, DrawingVersion{list_.versions[rows.front()]});
    }
}

} // namespace pongocad::ui
