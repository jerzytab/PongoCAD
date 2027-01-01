// MainWindow: the drawings open at once, a tab for each.
//
// The shown drawing lives in document_, undoStack_ and their neighbours, so
// every tool and panel works on it. The others wait in drawings_.

#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Theme.hpp>

#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include "MergePage.hpp"

#include <pongocad/ui/DrawingDraft.hpp>
#include "MainWindowShared.hpp"
#include "ModelPanes.hpp"
#include "Translated.hpp"

#include <QAbstractButton>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>

#include <algorithm>
#include <functional>
#include <system_error>
#include <utility>

#include "LispDesk.hpp"
#include <pongocad/ui/ScriptEditorPage.hpp>

namespace pongocad::ui {

namespace {

/// Tabs can be dragged to another place, except for the start page, which stays the first.
class DrawingTabBar final : public QTabBar {
public:
    using QTabBar::QTabBar;
    /// QTabBar asks for room for its arrows even with a single short tab, which
    /// leaves a gap before the plus.
    [[nodiscard]] QSize minimumSizeHint() const override { return {1, sizeHint().height()}; }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        const int tab = tabAt(event->position().toPoint());
        const int last = count() - 1;
        setMovable(event->button() == Qt::LeftButton && last > 1 && tab >= 1 && tab <= last);
        if (isMovable()) {
            const auto x = event->position().x();
            least_ = x - (tabRect(tab).left() - tabRect(1).left());
            most_ = x + (tabRect(last).right() - tabRect(tab).right());
        }
        QTabBar::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (!isMovable() || !(event->buttons() & Qt::LeftButton)) {
            QTabBar::mouseMoveEvent(event);
            return;
        }
        const QPointF at{std::clamp(event->position().x(), least_, most_), event->position().y()};
        QMouseEvent within{event->type(), at, mapToGlobal(at), event->button(), event->buttons(), event->modifiers(), event->pointingDevice()};
        QTabBar::mouseMoveEvent(&within);
    }

private:
    qreal least_{0.0}; ///< where the cursor holds the dragged tab at the first place
    qreal most_{0.0};
};

/// "&" would mark a shortcut.
QString withoutMnemonics(QString text) {
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

} // namespace

// ---------------------------------------------------------------------------
// The tabs
// ---------------------------------------------------------------------------

QWidget* MainWindow::createDrawingTabs(QWidget* parent) {
    auto* bar = new QWidget{parent};
    bar->setFixedHeight(28);
    bar->setObjectName(QStringLiteral("drawingTabsRow"));
    bar->setStyleSheet(Theme::css(QStringLiteral(
        "#drawingTabsRow { background-color: #1e1f22; border-bottom: 1px solid #393b40; }"
        "QTabBar { background: transparent; border: none; }"
        "QTabBar::tab { background-color: transparent; color: #9da0a8; border: none; border-bottom: 2px solid transparent;"
        " padding: 0 10px; height: 24px; font-size: 12px; }"
        "QTabBar::tab:hover { color: #ffffff; background-color: #393b40; }"
        "QTabBar::tab:selected { color: #dfe1e5; background-color: #2b2d30; border-bottom: 2px solid #3574f0; }"
        // Opaque: the tabs go on under the arrows.
        "QTabBar::scroller { width: 44px; }"
        "QTabBar QToolButton { background-color: #1e1f22; color: #b4b8bf; border: none; border-radius: 0; margin: 0; }"
        "QTabBar QToolButton:hover { background-color: #393b40; }"
        "QToolButton { color: #b4b8bf; border: none; border-radius: 3px; }"
        "QToolButton:hover { color: #ffffff; background-color: #4e5157; }"
    )));
    auto* row = new QHBoxLayout{bar};
    row->setContentsMargins(6, 0, 6, 0);
    row->setSpacing(2);

    auto* menuButton = new QToolButton{bar};
    menuButton->setText(QStringLiteral("☰"));
    menuButton->setFixedSize(26, 22);
    menuButton->setToolTip(tl("List of open drawings"));
    connect(menuButton, &QToolButton::clicked, this, [this, menuButton] {
        QMenu menu{this};
        menu.setStyleSheet(popupMenuStyleSheet());
        fillDrawingList(&menu);
        closeWithButton(menu, *menuButton);
        menu.exec(menuButton->mapToGlobal(QPoint{0, menuButton->height()}));
    });
    row->addWidget(menuButton);

    drawingTabs_ = new DrawingTabBar{bar};
    connect(drawingTabs_, &QTabBar::tabMoved, this, &MainWindow::tabDragged);
    drawingTabs_->setObjectName(QStringLiteral("drawingTabs"));
    drawingTabs_->setExpanding(false);
    drawingTabs_->setDrawBase(false);
    drawingTabs_->setUsesScrollButtons(true);
    drawingTabs_->setElideMode(Qt::ElideNone);
    drawingTabs_->setFocusPolicy(Qt::NoFocus); // the keyboard is for the drawing
    drawingTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    drawingTabs_->addTab(tl("Start"));
    connect(drawingTabs_, &QTabBar::currentChanged, this, &MainWindow::showTab);
    connect(drawingTabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
        if (const int tab = drawingTabs_->tabAt(at); tab > 0 && tabOf(tab).kind == TabKind::Drawing) {
            showDrawingTabMenu(tabOf(tab).index, drawingTabs_->mapToGlobal(at));
        }
    });
    row->addWidget(drawingTabs_);

    auto* plus = new QToolButton{bar};
    plus->setObjectName(QStringLiteral("newDrawingTab"));
    plus->setText(QStringLiteral("+"));
    plus->setCursor(Qt::PointingHandCursor);
    followKeys(QStringLiteral("NEW"), [plus](const QString& keys) {
        plus->setToolTip(formatRichToolTip(withKeys(tl("New Drawing"), keys), tl("Starts an empty drawing in a new tab."), {}));
    });
    plus->setFixedSize(24, 22);
    connect(plus, &QToolButton::clicked, this, [this] { recordCommand(QStringLiteral("NEW")); });
    row->addWidget(plus);
    row->addStretch();

    keyHandlers_.emplace(QStringLiteral("go.nextDrawing"), [this] { switchToNextTab(1); });
    keyHandlers_.emplace(QStringLiteral("go.previousDrawing"), [this] { switchToNextTab(-1); });
    followKeys(QStringLiteral("CLOSE"), [this](const QString& keys) {
        for (int i = 1; i < drawingTabs_->count(); ++i) {
            drawingTabs_->tabButton(i, QTabBar::RightSide)->setToolTip(withKeys(tl("Close"), keys));
        }
    });
    refreshDrawingTabs();
    return bar;
}

MainWindow::TabOf MainWindow::tabOf(int tab) const {
    const auto at = tabOrder_.begin() + (tab - 1);
    return {*at, static_cast<int>(std::count(tabOrder_.begin(), at, *at))};
}

int MainWindow::tabFor(TabKind kind, int index) const {
    for (std::size_t i = 0; i < tabOrder_.size(); ++i) {
        if (tabOrder_[i] == kind && index-- == 0) {
            return static_cast<int>(i) + 1;
        }
    }
    return -1;
}

void MainWindow::showTab(int tab) {
    if (tab <= 0) {
        switchToStartTab();
        return;
    }
    const auto [kind, index] = tabOf(tab);
    switch (kind) {
        case TabKind::Drawing: switchToDrawingTab(index); break;
        case TabKind::Script: switchToScript(index); break;
        case TabKind::Settings: switchToSettingsTab(); break;
        case TabKind::Difference: switchToDifference(); break;
        case TabKind::Merge: switchToMerge(); break;
    }
}

void MainWindow::closeTab(int tab) {
    const auto [kind, index] = tabOf(tab);
    switch (kind) {
        case TabKind::Drawing: (void)closeDrawing(index); break;
        case TabKind::Script: scriptEditor_->closeFile(index); break;
        case TabKind::Settings: closeSettings(); break;
        case TabKind::Difference: closeDifference(); break;
        case TabKind::Merge: closeMerge(); break;
    }
}

void MainWindow::tabDragged(int from, int to) {
    const auto before = tabOf(from);
    tabOrder_.erase(tabOrder_.begin() + from - 1);
    tabOrder_.insert(tabOrder_.begin() + to - 1, before.kind);
    const auto after = tabOf(to);
    if (after.index == before.index) {
        return; // only past tabs of other kinds
    }
    if (after.kind == TabKind::Drawing) {
        moveDrawing(before.index, after.index);
    } else {
        scriptEditor_->moveFile(before.index, after.index);
    }
}

void MainWindow::addMissingTabs() {
    const auto fill = [this](TabKind kind, int wanted, TabKind orAfter) {
        for (auto have = static_cast<int>(std::ranges::count(tabOrder_, kind)); have < wanted; ++have) {
            const int beside = have > 0 ? tabFor(kind, have - 1) : tabFor(orAfter, static_cast<int>(std::ranges::count(tabOrder_, orAfter)) - 1);
            tabOrder_.insert(tabOrder_.begin() + std::max(0, beside), kind);
        }
    };
    fill(TabKind::Drawing, static_cast<int>(drawings_.size()), TabKind::Drawing);
    fill(TabKind::Script, scriptEditor_ != nullptr ? scriptEditor_->count() : 0, TabKind::Drawing);
    for (const auto& [kind, open] : {std::pair{TabKind::Settings, settingsOpen_}, std::pair{TabKind::Difference, differenceOpen_}, std::pair{TabKind::Merge, mergeOpen_}}) {
        const auto tab = std::ranges::find(tabOrder_, kind);
        if (open && tab == tabOrder_.end()) {
            tabOrder_.push_back(kind);
        } else if (!open && tab != tabOrder_.end()) {
            tabOrder_.erase(tab);
        }
    }
}

void MainWindow::refreshDrawingTabs() {
    if (drawingTabs_ == nullptr) {
        return;
    }
    const QSignalBlocker blocker{drawingTabs_};
    addMissingTabs();
    const int all = static_cast<int>(tabOrder_.size()) + 1;
    while (drawingTabs_->count() > all) {
        drawingTabs_->removeTab(drawingTabs_->count() - 1);
    }
    while (drawingTabs_->count() < all) {
        const int tab = drawingTabs_->addTab(QString{});
        auto* close = new QToolButton{drawingTabs_};
        close->setText(QStringLiteral("×"));
        close->setFixedSize(16, 16);
        close->setStyleSheet(Theme::css(QStringLiteral(
            "QToolButton { background: transparent; color: #868a91; border: none; border-radius: 3px; font-size: 13px; padding: 0; }"
            "QToolButton:hover { background-color: #4e5157; color: #ffffff; }"
        )));
        close->setToolTip(withKeys(tl("Close"), program_.shortcuts.text(QStringLiteral("CLOSE"))));
        connect(close, &QToolButton::clicked, this, [this, close] {
            for (int i = 1; i < drawingTabs_->count(); ++i) {
                if (drawingTabs_->tabButton(i, QTabBar::RightSide) == close) {
                    closeTab(i);
                    return;
                }
            }
        });
        drawingTabs_->setTabButton(tab, QTabBar::RightSide, close);
    }
    for (int tab = 1; tab < all; ++tab) {
        const auto text = tabText(tab);
        if (drawingTabs_->tabText(tab) != text) {
            drawingTabs_->setTabText(tab, text);
        }
        drawingTabs_->setTabToolTip(tab, tabTip(tab));
    }
    showPaneTitles();
    const bool onStart = centralStack_ == nullptr || centralStack_->currentWidget() == startPageWidget_;
    const int shown = isSettingsShown() ? tabFor(TabKind::Settings)
        : isDifferenceShown()           ? tabFor(TabKind::Difference)
        : isMergeShown()                ? tabFor(TabKind::Merge)
        : isScriptShown()               ? tabFor(TabKind::Script, scriptEditor_->current())
                                        : tabFor(TabKind::Drawing, activeDocTabIndex_);
    drawingTabs_->setCurrentIndex(onStart ? 0 : std::max(0, shown));
}

QString MainWindow::tabText(int tab) const {
    const auto [kind, index] = tabOf(tab);
    switch (kind) {
        case TabKind::Drawing: return withoutMnemonics(drawingName(index)) + (isDrawingModified(index) ? QStringLiteral("*") : QString{});
        case TabKind::Script: return withoutMnemonics(scriptEditor_->name(index)) + (scriptEditor_->isModified(index) ? QStringLiteral(" •") : QString{});
        case TabKind::Difference: return withoutMnemonics(tl("Changes: %1").arg(differencePage_->name()));
        case TabKind::Merge: return withoutMnemonics(tl("Merge: %1").arg(mergePage_->other()));
        case TabKind::Settings: break;
    }
    return tl("Settings");
}

QString MainWindow::tabTip(int tab) const {
    const auto [kind, index] = tabOf(tab);
    switch (kind) {
        case TabKind::Drawing: {
            const auto& path = drawingPath(index);
            return path ? QDir::toNativeSeparators(toQString(*path)) : tl("The drawing is not saved");
        }
        case TabKind::Script: return scriptEditor_->tip(index);
        case TabKind::Difference: return QDir::toNativeSeparators(differencePage_->path());
        case TabKind::Merge: return tl("Merging changes from the branch %1").arg(mergePage_->other());
        case TabKind::Settings: break;
    }
    return tl("Program settings");
}

void MainWindow::moveDrawing(int from, int to) {
    detachSideDrawing();
    const auto first = drawings_.begin();
    if (from < to) {
        std::rotate(first + from, first + from + 1, first + to + 1);
    } else {
        std::rotate(first + to, first + from, first + from + 1);
    }
    for (int* index : {&activeDocTabIndex_, &sideDrawing_}) {
        if (*index == from) {
            *index = to;
        } else if (from < *index && *index <= to) {
            --*index;
        } else if (to <= *index && *index < from) {
            ++*index;
        }
    }
    showSideDrawing();
}

void MainWindow::fillDrawingList(QMenu* menu) {
    auto* group = new QActionGroup{menu};
    const int current = drawingTabs_ != nullptr ? drawingTabs_->currentIndex() : 0;
    const auto add = [&](const QString& name, int tab) {
        auto* action = menu->addAction(QStringLiteral("&%1 %2").arg(tab + 1).arg(name));
        action->setCheckable(true);
        action->setChecked(tab == current);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, tab] { drawingTabs_->setCurrentIndex(tab); });
    };
    add(tl("Start"), 0);
    for (int tab = 1; tab < drawingTabs_->count(); ++tab) {
        add(tabText(tab), tab);
    }
}

void MainWindow::showDrawingTabMenu(int docIndex, const QPoint& globalPos) {
    QMenu menu{this};
    menu.setStyleSheet(popupMenuStyleSheet());
    const auto add = [&](const QString& text, std::function<void()> handler) {
        auto* action = menu.addAction(text);
        connect(action, &QAction::triggered, this, std::move(handler));
        return action;
    };
    const auto path = drawingPath(docIndex);
    add(tl("New"), [this] { newDrawing(); });
    add(tl("Open..."), [this] { openDrawing(); });
    menu.addSeparator();
    add(tl("Save"), [this, docIndex] {
        switchToDrawingTab(docIndex);
        (void)saveDrawing();
    });
    add(tl("Save As..."), [this, docIndex] {
        switchToDrawingTab(docIndex);
        (void)saveDrawingAs();
    });
    menu.addSeparator();
    add(tl("Close"), [this, docIndex] { closeDrawing(docIndex); });
    add(tl("Close Others"), [this, docIndex] { closeDrawingsExcept(docIndex); })
        ->setEnabled(drawings_.size() > 1);
    add(tl("Close All"), [this] { closeDrawingsExcept(-1); });
    menu.addSeparator();
    add(tl("Copy Path"), [path] {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(toQString(*path)));
    })->setEnabled(path.has_value());
    add(tl("Open Folder"), [path] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo{toQString(*path)}.absolutePath()));
    })->setEnabled(path.has_value());
    menu.exec(globalPos);
}

void MainWindow::switchToNextTab(int step) {
    const int count = drawingTabs_->count();
    drawingTabs_->setCurrentIndex((drawingTabs_->currentIndex() + step + count) % count);
}

// ---------------------------------------------------------------------------
// What each drawing is
// ---------------------------------------------------------------------------

const std::optional<std::filesystem::path>& MainWindow::drawingPath(int docIndex) const {
    return docIndex == activeDocTabIndex_ ? filePath_ : drawings_.at(static_cast<std::size_t>(docIndex)).filePath;
}

QString MainWindow::drawingName(int docIndex) const {
    if (docIndex < 0) {
        return {};
    }
    if (const auto& path = drawingPath(docIndex)) {
        return toQString(path->filename());
    }
    return docIndex == activeDocTabIndex_ ? untitledName_ : drawings_.at(static_cast<std::size_t>(docIndex)).untitledName;
}

bool MainWindow::isDrawingModified(int docIndex) const noexcept {
    if (docIndex < 0) {
        return false;
    }
    if (docIndex == activeDocTabIndex_) {
        return drawing().revision() != savedRevision_ || isBlockEditModified();
    }
    const auto& parked = drawings_[static_cast<std::size_t>(docIndex)];
    if (parked.blockEdit) {
        return parked.blockEdit->drawing.revision() != parked.savedRevision
            || parked.document.revision() != parked.blockEdit->savedRevision;
    }
    return parked.document.revision() != parked.savedRevision;
}

int MainWindow::findOpenDrawing(const std::filesystem::path& path) const {
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        const auto& open = drawingPath(i);
        std::error_code ec;
        if (open && (*open == path || std::filesystem::equivalent(*open, path, ec))) {
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Showing one of them
// ---------------------------------------------------------------------------

void MainWindow::parkDrawing() {
    if (activeDocTabIndex_ < 0) {
        return;
    }
    // Whatever is under way belongs to this drawing.
    if (lisp_ != nullptr) {
        lisp_->leave(true); // also when it is the program that opens another one
    }
    unitsDraft_.reset();
    blockDraft_.reset();
    arrayDraft_.reset();
    referenceDraft_.reset();
    imageDraft_.reset();
    selectedLayouts_.clear();
    canvasWidget_->finishTextEditing();
    canvasWidget_->leaveSheetView();
    canvasWidget_->cancelActiveTool();
    canvasWidget_->setTypedInput({});

    keepScreenParts();
    auto draft = chatDraft_->take(); // while the drawing is still here
    auto& settings = canvasWidget_->toolSettings();
    drawings_[static_cast<std::size_t>(activeDocTabIndex_)] = ParkedDrawing{
        .document = std::exchange(document_, {}),
        .undo = std::exchange(undoStack_, {}),
        .layerHistory = std::exchange(layerHistory_, {}),
        .blockEdit = std::exchange(blockEdit_, std::nullopt),
        .filePath = std::exchange(filePath_, std::nullopt),
        .savedRevision = savedRevision_,
        .autosavedRevision = autosavedRevision_,
        .autosaveFile = std::exchange(autosaveFile_, {}),
        .untitledName = std::exchange(untitledName_, {}),
        .modelSheet = std::exchange(modelSheet_, {}),
        .layerIsolation = std::exchange(settings.layerIsolation, {}),
        .insertBlock = std::exchange(settings.insertBlock, {}),
        .views = canvasWidget_->views(), // before the canvas gets all the space
        .division = modelPanes_->take(),
        .chatDraft = std::move(draft),
    };
    activeDocTabIndex_ = -1;
}

void MainWindow::unparkDrawing(int docIndex) {
    if (docIndex == sideDrawing_) {
        detachSideDrawing();
    }
    auto parked = std::exchange(drawings_[static_cast<std::size_t>(docIndex)], {});
    document_ = std::move(parked.document);
    undoStack_ = std::move(parked.undo);
    layerHistory_ = std::move(parked.layerHistory);
    blockEdit_ = std::move(parked.blockEdit);
    filePath_ = std::move(parked.filePath);
    savedRevision_ = parked.savedRevision;
    autosavedRevision_ = parked.autosavedRevision;
    autosaveFile_ = std::move(parked.autosaveFile);
    untitledName_ = std::move(parked.untitledName);
    modelSheet_ = std::move(parked.modelSheet);
    canvasWidget_->toolSettings().layerIsolation = std::move(parked.layerIsolation);
    canvasWidget_->toolSettings().insertBlock = std::move(parked.insertBlock);
    activeDocTabIndex_ = docIndex;

    showBlockEditBar();
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    modelPanes_->set(std::move(parked.division));
    canvasWidget_->setViews(std::move(parked.views));
    chatDraft_->restore(std::move(parked.chatDraft));
    onDocumentChanged();
}

void MainWindow::addDrawing(core::model::Document document, std::optional<std::filesystem::path> path, const QString& name) {
    parkDrawing();
    drawings_.emplace_back();
    activeDocTabIndex_ = static_cast<int>(drawings_.size()) - 1;
    replaceDocument(std::move(document), std::move(path), name);
    refreshCommandsNeedingDrawing();
}

bool MainWindow::closeDrawing(int docIndex) {
    if (docIndex < 0 || docIndex >= static_cast<int>(drawings_.size())) {
        return true;
    }
    const bool onStart = centralStack_->currentWidget() == startPageWidget_;
    const bool onSettings = isSettingsShown();
    const bool onScript = isScriptShown();
    const bool onDifference = isDifferenceShown();
    const bool onMerge = isMergeShown();
    int back = activeDocTabIndex_;
    if (docIndex == activeDocTabIndex_) {
        canvasWidget_->finishTextEditing(); // may be a change
    }
    if (isDrawingModified(docIndex)) {
        switchToDrawingTab(docIndex); // to see what the question is about
    }
    if (docIndex == activeDocTabIndex_) {
        if (!confirmDiscardChanges()) {
            return false;
        }
        discardAutosave();
        parkDrawing();
    } else {
        std::error_code ignored;
        std::filesystem::remove(drawings_[static_cast<std::size_t>(docIndex)].autosaveFile, ignored);
    }
    const QString name = drawingName(docIndex);
    detachSideDrawing();
    drawings_.erase(drawings_.begin() + docIndex);
    tabOrder_.erase(tabOrder_.begin() + tabFor(TabKind::Drawing, docIndex) - 1);
    if (sideDrawing_ == docIndex) {
        sideDrawing_ = -1;
    } else if (sideDrawing_ > docIndex) {
        --sideDrawing_;
    }

    const int count = static_cast<int>(drawings_.size());
    if (activeDocTabIndex_ >= 0) { // another one is shown all the time
        activeDocTabIndex_ -= activeDocTabIndex_ > docIndex ? 1 : 0;
        refreshDrawingTabs();
    } else if (count == 0) {
        undoStack_.setChangeListener([this] { onDocumentChanged(); });
        savedRevision_ = document_.revision();
        showBlockEditBar();
        canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
        onDocumentChanged();
        switchToStartTab();
        refreshCommandsNeedingDrawing();
    } else {
        back -= back > docIndex ? 1 : 0;
        unparkDrawing(std::clamp(back, 0, count - 1));
    }
    showSideDrawing();
    if (onStart) {
        switchToStartTab();
    } else if (onSettings) {
        switchToSettingsTab();
    } else if (onDifference) {
        switchToDifference();
    } else if (onMerge) {
        switchToMerge();
    } else if (onScript) {
        switchToScript(scriptEditor_->current());
    }
    appendHistory(tl("Drawing closed: %1").arg(name));
    return true;
}

bool MainWindow::closeDrawingsExcept(int docIndex) {
    for (int i = static_cast<int>(drawings_.size()) - 1; i >= 0; --i) {
        if (i != docIndex && !closeDrawing(i)) {
            return false;
        }
    }
    return true;
}

void MainWindow::refreshCommandsNeedingDrawing() {
    const auto refresh = [this](auto* control) {
        const auto command = control->property("pongoCommand");
        if (command.isValid() && isCommandAvailable(command.toString())) {
            control->setEnabled(isCommandUsable(command.toString()));
        }
    };
    for (auto* action : findChildren<QAction*>()) {
        refresh(action);
    }
    for (auto* button : findChildren<QAbstractButton*>()) {
        refresh(button);
    }
}

bool MainWindow::isCommandUsable(const QString& commandName) const {
    if (activeDocTabIndex_ >= 0) {
        return true;
    }
    const auto* info = tools::findCommand(tools::standardCommands(), commandName.trimmed().toUpper().toStdString());
    return info != nullptr && (info->name == "NEW" || info->name == "OPEN" || info->name == "ABOUT" || info->name == "SCRIPT"
                               || info->name == "SCRIPTEDITOR"
                               || info->name == "MARKETPLACE" || info->name == "OPTIONS" || info->name == "HELP" || info->name == "SEARCH"
                               || info->name == "SHORTCUTS" || info->name == "REPORTBUG" || info->name == "DRAWINGRECOVERY"
                               || info->name == "QUIT");
}

} // namespace pongocad::ui
