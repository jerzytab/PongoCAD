// MainWindow: the drawings open at once, a tab for each.
//
// The shown drawing lives in document_, undoStack_ and their neighbours, so
// every tool and panel works on it. The others wait in drawings_.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include "MainWindowShared.hpp"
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
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>

#include <algorithm>
#include <system_error>
#include <utility>

namespace microcad::ui {

namespace {

/// QTabBar asks for room for its arrows even with a single short tab, which
/// leaves a gap before the plus.
class DrawingTabBar final : public QTabBar {
public:
    using QTabBar::QTabBar;
    [[nodiscard]] QSize minimumSizeHint() const override { return {1, sizeHint().height()}; }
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
    bar->setStyleSheet(QStringLiteral(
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
    ));
    auto* row = new QHBoxLayout{bar};
    row->setContentsMargins(6, 0, 6, 0);
    row->setSpacing(2);

    auto* menuButton = new QToolButton{bar};
    menuButton->setText(QStringLiteral("☰"));
    menuButton->setFixedSize(26, 22);
    menuButton->setToolTip(QStringLiteral("Lista otwartych rysunków"));
    connect(menuButton, &QToolButton::clicked, this, [this, menuButton] {
        QMenu menu{this};
        menu.setStyleSheet(darkPopupMenuStyleSheet());
        fillDrawingList(&menu);
        menu.exec(menuButton->mapToGlobal(QPoint{0, menuButton->height()}));
    });
    row->addWidget(menuButton);

    drawingTabs_ = new DrawingTabBar{bar};
    drawingTabs_->setObjectName(QStringLiteral("drawingTabs"));
    drawingTabs_->setExpanding(false);
    drawingTabs_->setDrawBase(false);
    drawingTabs_->setUsesScrollButtons(true);
    drawingTabs_->setElideMode(Qt::ElideNone);
    drawingTabs_->setFocusPolicy(Qt::NoFocus); // the keyboard is for the drawing
    drawingTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    drawingTabs_->addTab(QStringLiteral("Początek"));
    connect(drawingTabs_, &QTabBar::currentChanged, this, [this](int tab) {
        if (tab == 0) {
            switchToStartTab();
        } else if (tab > static_cast<int>(drawings_.size())) {
            switchToSettingsTab();
        } else if (tab > 0) {
            switchToDrawingTab(tab - 1);
        }
    });
    connect(drawingTabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
        if (const int tab = drawingTabs_->tabAt(at); tab > 0 && tab <= static_cast<int>(drawings_.size())) {
            showDrawingTabMenu(tab - 1, drawingTabs_->mapToGlobal(at));
        }
    });
    row->addWidget(drawingTabs_);

    auto* plus = new QToolButton{bar};
    plus->setObjectName(QStringLiteral("newDrawingTab"));
    plus->setText(QStringLiteral("+"));
    plus->setCursor(Qt::PointingHandCursor);
    plus->setToolTip(formatRichToolTip(
        QStringLiteral("Nowy rysunek"), QStringLiteral("Zaczyna pusty rysunek w nowej zakładce (Ctrl+N)."), {}
    ));
    plus->setFixedSize(24, 22);
    connect(plus, &QToolButton::clicked, this, [this] { recordCommand(QStringLiteral("NOWY")); });
    row->addWidget(plus);
    row->addStretch();

    connect(new QShortcut{QKeySequence{Qt::CTRL | Qt::Key_Tab}, this}, &QShortcut::activated, this, [this] {
        switchToNextTab(1);
    });
    connect(new QShortcut{QKeySequence{Qt::CTRL | Qt::SHIFT | Qt::Key_Tab}, this}, &QShortcut::activated, this, [this] {
        switchToNextTab(-1);
    });
    refreshDrawingTabs();
    return bar;
}

void MainWindow::refreshDrawingTabs() {
    if (drawingTabs_ == nullptr) {
        return;
    }
    const QSignalBlocker blocker{drawingTabs_};
    const int count = static_cast<int>(drawings_.size());
    const int all = count + 1 + (settingsOpen_ ? 1 : 0);
    while (drawingTabs_->count() > all) {
        drawingTabs_->removeTab(drawingTabs_->count() - 1);
    }
    while (drawingTabs_->count() < all) {
        const int tab = drawingTabs_->addTab(QString{});
        auto* close = new QToolButton{drawingTabs_};
        close->setText(QStringLiteral("×"));
        close->setFixedSize(16, 16);
        close->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; color: #868a91; border: none; border-radius: 3px; font-size: 13px; padding: 0; }"
            "QToolButton:hover { background-color: #4e5157; color: #ffffff; }"
        ));
        close->setToolTip(QStringLiteral("Zamknij (Ctrl+F4)"));
        connect(close, &QToolButton::clicked, this, [this, close] {
            for (int i = 1; i < drawingTabs_->count(); ++i) {
                if (drawingTabs_->tabButton(i, QTabBar::RightSide) == close) {
                    i > static_cast<int>(drawings_.size()) ? closeSettings() : void(closeDrawing(i - 1));
                    return;
                }
            }
        });
        drawingTabs_->setTabButton(tab, QTabBar::RightSide, close);
    }
    for (int i = 0; i < count; ++i) {
        const QString name = withoutMnemonics(drawingName(i)) + (isDrawingModified(i) ? QStringLiteral("*") : QString{});
        if (drawingTabs_->tabText(i + 1) != name) {
            drawingTabs_->setTabText(i + 1, name);
        }
        const auto& path = drawingPath(i);
        drawingTabs_->setTabToolTip(
            i + 1, path ? QDir::toNativeSeparators(toQString(*path)) : QStringLiteral("Rysunek niezapisany")
        );
    }
    if (settingsOpen_) {
        drawingTabs_->setTabText(count + 1, QStringLiteral("Ustawienia"));
        drawingTabs_->setTabToolTip(count + 1, QStringLiteral("Ustawienia programu"));
    }
    const bool onStart = centralStack_ == nullptr || centralStack_->currentWidget() == startPageWidget_;
    drawingTabs_->setCurrentIndex(onStart ? 0 : isSettingsShown() ? count + 1 : activeDocTabIndex_ + 1);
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
    add(QStringLiteral("Początek"), 0);
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        add(withoutMnemonics(drawingName(i)) + (isDrawingModified(i) ? QStringLiteral("*") : QString{}), i + 1);
    }
    if (settingsOpen_) {
        add(QStringLiteral("Ustawienia"), static_cast<int>(drawings_.size()) + 1);
    }
}

void MainWindow::showDrawingTabMenu(int docIndex, const QPoint& globalPos) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());
    const auto add = [&](const QString& text, std::function<void()> handler) {
        auto* action = menu.addAction(text);
        connect(action, &QAction::triggered, this, std::move(handler));
        return action;
    };
    const auto path = drawingPath(docIndex);
    add(QStringLiteral("Nowy"), [this] { newDrawing(); });
    add(QStringLiteral("Otwórz..."), [this] { openDrawing(); });
    menu.addSeparator();
    add(QStringLiteral("Zapisz"), [this, docIndex] {
        switchToDrawingTab(docIndex);
        (void)saveDrawing();
    });
    add(QStringLiteral("Zapisz jako..."), [this, docIndex] {
        switchToDrawingTab(docIndex);
        (void)saveDrawingAs();
    });
    menu.addSeparator();
    add(QStringLiteral("Zamknij"), [this, docIndex] { closeDrawing(docIndex); });
    add(QStringLiteral("Zamknij pozostałe"), [this, docIndex] { closeDrawingsExcept(docIndex); })
        ->setEnabled(drawings_.size() > 1);
    add(QStringLiteral("Zamknij wszystkie"), [this] { closeDrawingsExcept(-1); });
    menu.addSeparator();
    add(QStringLiteral("Kopiuj ścieżkę"), [path] {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(toQString(*path)));
    })->setEnabled(path.has_value());
    add(QStringLiteral("Otwórz folder"), [path] {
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
    unitsDraft_.reset();
    blockDraft_.reset();
    referenceDraft_.reset();
    imageDraft_.reset();
    canvasWidget_->finishTextEditing();
    canvasWidget_->leaveSheetView();
    canvasWidget_->cancelActiveTool();
    canvasWidget_->setTypedInput({});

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
        .views = canvasWidget_->views(),
    };
    activeDocTabIndex_ = -1;
}

void MainWindow::unparkDrawing(int docIndex) {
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
    canvasWidget_->setViews(std::move(parked.views));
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
    drawings_.erase(drawings_.begin() + docIndex);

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
    if (onStart) {
        switchToStartTab();
    } else if (onSettings) {
        switchToSettingsTab();
    }
    appendHistory(tl("Zamknięto rysunek: %1").arg(name));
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
        const auto command = control->property("mcadCommand");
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
    return info != nullptr && (info->name == "NOWY" || info->name == "OTWÓRZ" || info->name == "O_PROGRAMIE" || info->name == "SKRYPT"
                               || info->name == "MARKETPLACE" || info->name == "OPCJE");
}

} // namespace microcad::ui
