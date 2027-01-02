#include <pongocad/automation/ScriptRun.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/AboutDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/CompareDialog.hpp>

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/LayerCombo.hpp>
#include <pongocad/ui/LayerManagerDialog.hpp>
#include <pongocad/ui/LayerStateDialog.hpp>
#include <pongocad/ui/LayerWalkDialog.hpp>
#include <pongocad/ui/DimensionStyleDialog.hpp>
#include <pongocad/ui/GradientDialog.hpp>
#include <pongocad/ui/HatchDialog.hpp>
#include <pongocad/ui/HelpView.hpp>
#include <pongocad/ui/InsertBlockDialog.hpp>
#include <pongocad/ui/LinetypeDialog.hpp>
#include <pongocad/ui/UnitsDialog.hpp>
#include <pongocad/ui/CalculatorPanel.hpp>
#include <pongocad/ui/ChatPanel.hpp>
#include <pongocad/ui/LibraryPanel.hpp>
#include <pongocad/ui/PropertiesPanel.hpp>
#include <pongocad/ui/FilterDialog.hpp>
#include <pongocad/ui/GroupsDialog.hpp>
#include <pongocad/ui/QuickPropertiesPanel.hpp>
#include <pongocad/ui/QuickSelectDialog.hpp>
#include <pongocad/ui/TableDialog.hpp>
#include <pongocad/ui/TableStyleDialog.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/Suggestions.hpp>
#include <pongocad/tools/QuickSelect.hpp>
#include <pongocad/ui/TextStyleDialog.hpp>
#include <pongocad/ui/Theme.hpp>
#include <pongocad/tools/CommandCatalog.hpp>

#include "LispDesk.hpp"

#include <pongocad/ui/ScriptEditorPage.hpp>
#include <QColorDialog>
#include <QFileDialog>
#include <QPlainTextEdit>
#include <QGuiApplication>
#include <QDialogButtonBox>
#include <QClipboard>
#include <QAbstractButton>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QAbstractSpinBox>
#include <QTextEdit>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>
#include <QWidgetAction>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <pongocad/ui/DrawingDraft.hpp>
#include "LineStyleWidgets.hpp"
#include "SuggestionBar.hpp"
#include "Translated.hpp"
#include "MainWindowShared.hpp"
#include "ModelPanes.hpp"

namespace pongocad::ui {

namespace {

// Colour combo: index 0 = ByLayer, 1 = ByBlock, then the seven AutoCAD
// index colours in combo order.
constexpr std::array<core::model::ColorRgb, 7> kIndexColors{{
    {255, 70, 70},   // 1 Czerwony
    {255, 220, 50},  // 2 Yellow
    {70, 225, 95},   // 3 Zielony
    {0, 220, 255},   // 4 Cyjan
    {75, 145, 255},  // 5 Niebieski
    {235, 85, 235},  // 6 Magenta
    {235, 240, 246}, // 7 White
}};
constexpr int kFirstIndexColorItem = 2;
static_assert(kColorItems == kFirstIndexColorItem + static_cast<int>(kIndexColors.size()));

} // namespace

std::array<std::pair<QString, QColor>, kColorItems> colorItems() {
    return {{
        {tl("ByLayer"), Qt::white},
        {tl("ByBlock"), Qt::lightGray},
        {tl("1 Red"), Qt::red},
        {tl("2 Yellow"), Qt::yellow},
        {tl("3 Green"), Qt::green},
        {tl("4 Cyan"), Qt::cyan},
        {tl("5 Blue"), Qt::blue},
        {QStringLiteral("6 Magenta"), Qt::magenta},
        {tl("7 White"), Qt::white},
    }};
}

QString nameOfOtherColor(const core::model::ColorRgb& color) {
    return QStringLiteral("%1, %2, %3").arg(color.r).arg(color.g).arg(color.b);
}

core::model::ColorRgb colorForComboIndex(int idx) {
    if (idx == 1) {
        return core::model::ColorRgb::fromByBlock();
    }
    const int colorSlot = idx - kFirstIndexColorItem;
    if (colorSlot < 0 || colorSlot >= static_cast<int>(kIndexColors.size())) {
        return core::model::ColorRgb::fromByLayer();
    }
    return kIndexColors[static_cast<std::size_t>(colorSlot)];
}

int colorComboIndexFor(const core::model::ColorRgb& color) {
    if (color.byLayer) {
        return 0;
    }
    if (color.byBlock) {
        return 1;
    }
    for (std::size_t i = 0; i < kIndexColors.size(); ++i) {
        if (kIndexColors[i] == color) {
            return kFirstIndexColorItem + static_cast<int>(i);
        }
    }
    return 0;
}


namespace {

class ButtonOfPopup final : public QObject {
public:
    ButtonOfPopup(QWidget& popup, const QWidget& button) : QObject{&popup}, button_{&button} { popup.installEventFilter(this); }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::MouseButtonPress && button_ != nullptr) {
            const auto at = button_->mapFromGlobal(static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
            static_cast<QWidget*>(watched)->setAttribute(Qt::WA_NoMouseReplay, button_->rect().contains(at));
        }
        return false;
    }

private:
    QPointer<const QWidget> button_;
};

/// Keys typed there are its own, and not for the drawing.
bool isWrittenIn(const QWidget* field) {
    if (const auto* text = qobject_cast<const QPlainTextEdit*>(field)) {
        return !text->isReadOnly();
    }
    if (const auto* text = qobject_cast<const QTextEdit*>(field)) {
        return !text->isReadOnly();
    }
    return qobject_cast<const QLineEdit*>(field) != nullptr || qobject_cast<const QAbstractSpinBox*>(field) != nullptr;
}

} // namespace

void closeWithButton(QWidget& popup, const QWidget& button) {
    new ButtonOfPopup{popup, button}; // the popup owns it
}

QString popupMenuStyleSheet() {
    return Theme::css(QStringLiteral(R"(
        QMenu {
            background-color: #393b40;
            color: #dfe1e5;
            border: 1px solid #5a5d63;
            padding: 4px 0px;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }
        QMenu::icon {
            padding-left: 4px;
        }
        QMenu::item {
            padding: 4px 20px 4px 6px;
            color: #dfe1e5;
            background-color: transparent;
        }
        QMenu::item:selected {
            background-color: #2e436e;
            color: #ffffff;
        }
        QMenu::item:disabled {
            color: #868a91;
        }
        QMenu::separator {
            height: 1px;
            background: #4e5157;
            margin: 4px 1px;
        }
    )"));
}


MainWindow::~MainWindow() {
    // Scripts end before the panels that would be told about it.
    qDeleteAll(findChildren<automation::ScriptRun*>(Qt::FindDirectChildrenOnly));
    // Panels hide as they go, when nobody is left to rearrange the others.
    for (const auto* dock : findChildren<QDockWidget*>()) {
        disconnect(dock, &QDockWidget::visibilityChanged, nullptr, nullptr);
    }
    // An answer that is stopped now still looks at the drawing, which goes before the widgets.
    const std::unique_ptr<ChatPanel> first{std::exchange(chatPanel_, nullptr)};
    const std::unique_ptr<LispDesk> second{std::exchange(lisp_, nullptr)}; // so does a program that still runs
}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow{parent} {

    resize(1440, 860);
    // The style sheet is application-wide: Theme::apply() in main().

    setDockOptions(
        QMainWindow::AnimatedDocks |
        QMainWindow::AllowNestedDocks |
        QMainWindow::AllowTabbedDocks
    );

    // Handlers first: bindCommand() greys out controls without one.
    registerCommandHandlers();
    registerFileCommands();
    registerMapCommands();
    registerLayoutCommands();
    registerAnnotationCommands();
    registerBlockCommands();
    registerUtilityCommands();
    registerReferenceCommands();
    registerImageCommands();
    setupSettings();
    readOwnHatchPatterns();

    setupTopToolbarsRow1();
    addToolBarBreak(Qt::TopToolBarArea);
    setupTopToolbarsRow2();
    setupUcsToolbar(); // ends the second row
    setupLeftDrawToolbar();
    setupRightModifyToolbar();
    setupCentralWorkspace();
    setupCommandDock();
    setupPropertiesPanel();
    setupLibrary();
    setupCalculator();
    setupHelp();
    setupChat();
    setupHistory();
    setupScriptEditor();
    setupCommit();
    setupMap();
    arrangePanels();
    setupMenuBar();
    setupStatusBar();

    switchToStartTab(); // nothing is open yet

    undoStack_.setChangeListener([this] { onDocumentChanged(); });
    refreshLayerControls();
    refreshColorControl();
    refreshLineControls();
    refreshTextStyles();
    refreshDimensionStyles();
    refreshTableStyles();
    refreshLeaderStyles();
    setupScripts();
    setupShortcuts();

    if (qApp) {
        qApp->installEventFilter(this);
    }
}

void MainWindow::onDocumentChanged() {
    updateDocumentTitle();
    refreshPropertiesPanel();
    refreshLayerControls();
    refreshColorControl();
    refreshLineControls();
    refreshTextStyles();
    refreshDimensionStyles();
    refreshTableStyles();
    refreshLeaderStyles();
    refreshUcsControls();
    if (const auto broken = undoStack_.takeLetGo(); broken > 0) {
        appendHistory(tl("Constraints removed, because the change goes against them: %1").arg(broken));
    }
    if (canvasWidget_) {
        canvasWidget_->syncWithDocument();
    }
    if (chatDraft_) {
        chatDraft_->drawingChanged();
    }
    if (auto* compared = findChild<CompareDialog*>()) {
        compared->drawingChanged();
    }
    if (canvasWidget_ && canvasWidget_->showsPastChange() && document_.revision() != pastChangeRevision_) {
        hidePastChange(); // the user draws on
        forgetPastChange();
    }
    refreshLayoutTabs();
    refreshBlockLooks();
    onCursorWorldPositionChanged(cursorWorld_.x, cursorWorld_.y); // perhaps in other units
}

void MainWindow::restorePreviousLayers() {
    auto before = layerHistory_.takePrevious(document_);
    if (!before) {
        appendHistory(tl("LAYERP There is no previous layer state."));
        return;
    }
    undoStack_.executeAndPush(
        std::make_unique<core::commands::SetLayersCommand>(
            document_.layers(), document_.activeLayerId(), std::move(before->layers), before->active, "LAYERP"
        ),
        document_
    );
    appendHistory(tl("LAYERP The previous layer state was restored."));
}

void MainWindow::refreshLayerControls() {
    layerHistory_.note(document_);
    if (!layerCombo_) {
        return;
    }
    const QSignalBlocker blocker{layerCombo_};
    layerCombo_->setLayers(document_.layers(), document_.activeLayerId(), layersFrozenInView());
}

std::optional<std::vector<core::model::LayerId>> MainWindow::layersFrozenInView() const {
    const auto* view = currentSheetView();
    return view != nullptr ? std::optional{view->frozenLayers} : std::nullopt;
}

const core::model::SheetView* MainWindow::currentSheetView() const {
    const auto id = canvasWidget_ != nullptr ? canvasWidget_->currentSheetView() : std::nullopt;
    const auto* entity = id ? document_.findEntity(*id) : nullptr;
    return entity != nullptr ? std::get_if<core::model::SheetView>(&entity->geometry) : nullptr;
}

void MainWindow::addViewLayers(core::commands::CompositeCommand& change, const core::model::SheetView& edited) const {
    const auto* now = currentSheetView();
    if (now == nullptr || (now->frozenLayers == edited.frozenLayers && now->looks == edited.looks)) {
        return;
    }
    const auto before = *document_.findEntity(*canvasWidget_->currentSheetView());
    auto after = before;
    auto& view = std::get<core::model::SheetView>(after.geometry);
    view.frozenLayers = edited.frozenLayers;
    view.looks = edited.looks;
    change.add(std::make_unique<core::commands::ModifyEntitiesCommand>(std::vector{before}, std::vector{std::move(after)}, "Layers in viewport"));
}

void MainWindow::addLayerListChanges(core::commands::CompositeCommand& change) {
    auto edited = layerCombo_ != nullptr ? layerCombo_->takeChanges() : std::nullopt;
    if (!edited) {
        return;
    }
    if (edited->layers != document_.layers()) {
        const auto active = document_.activeLayerId();
        change.add(std::make_unique<core::commands::SetLayersCommand>(
            document_.layers(), active, std::move(edited->layers), active
        ));
    }
    if (const auto* now = currentSheetView(); now != nullptr && edited->frozenInView) {
        auto view = *now;
        view.frozenLayers = std::move(*edited->frozenInView);
        addViewLayers(change, view);
    }
}

void MainWindow::applyLayerListChanges() {
    auto change = std::make_unique<core::commands::CompositeCommand>("Layer change from the list");
    addLayerListChanges(*change);
    if (change->empty()) {
        return;
    }
    undoStack_.executeAndPush(std::move(change), document_);
    const auto active = document_.activeLayerId();
    if (const auto* layer = document_.findLayer(active); layer != nullptr && !layer->visible) {
        appendHistory(tl("The current layer “%1” is off: new objects will not be visible.")
                          .arg(QString::fromStdString(layer->name)));
    }
}

void MainWindow::chooseLayerColor(core::model::LayerId layerId) {
    const auto* layer = document_.findLayer(layerId);
    if (layer == nullptr) {
        return;
    }
    const auto chosen = QColorDialog::getColor(
        QColor{layer->color.r, layer->color.g, layer->color.b}, this,
        tl("Color of layer “%1”").arg(QString::fromStdString(layer->name))
    );
    if (!chosen.isValid()) {
        return;
    }
    auto layers = document_.layers();
    const auto changed = std::ranges::find(layers, layerId, &core::model::Layer::id);
    changed->color = {
        static_cast<std::uint8_t>(chosen.red()), static_cast<std::uint8_t>(chosen.green()),
        static_cast<std::uint8_t>(chosen.blue()), false
    };
    const auto active = document_.activeLayerId();
    undoStack_.executeAndPush(
        std::make_unique<core::commands::SetLayersCommand>(document_.layers(), active, std::move(layers), active, "Layer color"),
        document_
    );
}

void MainWindow::refreshColorControl() {
    if (!colorCombo_) {
        return;
    }
    const QSignalBlocker blocker{colorCombo_};
    const auto color = document_.activeColor();
    while (colorCombo_->count() > kColorItems) {
        colorCombo_->removeItem(kColorItems);
    }
    int index = colorComboIndexFor(color);
    if (index == 0 && !color.byLayer) {
        index = kColorItems;
        colorCombo_->addItem(CadIcons::colorSwatchIcon(QColor{color.r, color.g, color.b}), nameOfOtherColor(color));
    }
    colorCombo_->setCurrentIndex(index);
}

void MainWindow::applyCurrentLayer(core::model::LayerId layerId) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Current layer");
    const auto isFrozen = [&](const auto& layers) {
        const auto it = std::ranges::find(layers, layerId, &core::model::Layer::id);
        return it != layers.end() && it->frozen;
    };
    const bool frozen = isFrozen(layerCombo_ != nullptr ? layerCombo_->layers() : document_.layers());
    if (frozen) {
        const auto* layer = document_.findLayer(layerId);
        appendHistory(tl("Layer “%1” is frozen, so it cannot be current.")
                          .arg(QString::fromStdString(layer != nullptr ? layer->name : std::string{})));
    }
    const bool foreign = core::model::isReferenceLayer(document_, layerId);
    if (foreign) {
        appendHistory(tl("This layer belongs to an underlay, so it cannot be current."));
    }
    const bool usable = !frozen && !foreign;
    addLayerListChanges(*change);
    if (!change->empty() && canvasWidget_ && canvasWidget_->currentSheetView()) {
        // The view may change here and its layer below: one after the other.
        undoStack_.executeAndPush(std::exchange(change, std::make_unique<core::commands::CompositeCommand>("Current layer")), document_);
    }
    if (usable && layerId != document_.activeLayerId()) {
        change->add(std::make_unique<core::commands::SetActiveLayerCommand>(layerId));
    }
    if (usable && canvasWidget_ && !canvasWidget_->isInSheetView()) { // else only the view itself is selected
        change->add(canvasWidget_->makeSelectionLayerChange(layerId));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    } else {
        refreshLayerControls(); // back to the current one
    }
}

void MainWindow::applyCurrentColor(core::model::ColorRgb color) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Current color");
    if (color != document_.activeColor()) {
        change->add(std::make_unique<core::commands::SetActiveColorCommand>(color));
    }
    if (canvasWidget_) {
        change->add(canvasWidget_->makeSelectionColorChange(color));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::refreshLineControls() {
    if (!linetypeCombo_ || !lineweightCombo_) {
        return;
    }
    const QSignalBlocker blockType{linetypeCombo_};
    const QSignalBlocker blockWeight{lineweightCombo_};
    const auto& settings = document_.lineSettings();
    // "ByLayer" is the one extra item. Another drawing may have other ones, or
    // the same under other ids.
    const auto& linetypes = document_.linetypes();
    bool current = linetypeCombo_->count() == static_cast<int>(linetypes.size()) + 1;
    for (std::size_t i = 0; current && i < linetypes.size(); ++i) {
        const int item = static_cast<int>(i) + 1;
        current = linetypeCombo_->itemText(item) == QString::fromStdString(linetypes[i].name)
            && linetypeOfItem(linetypeCombo_, item) == linetypes[i].id;
    }
    if (!current) {
        fillLinetypeCombo(linetypeCombo_, document_);
    }
    selectLinetype(linetypeCombo_, settings.linetype);
    selectLineweight(lineweightCombo_, settings.lineweight);
}

void MainWindow::applyCurrentLinetype(core::model::LinetypeId linetype) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Linetype");
    if (auto settings = document_.lineSettings(); settings.linetype != linetype) {
        settings.linetype = linetype;
        change->add(std::make_unique<core::commands::SetLineSettingsCommand>(settings));
    }
    if (canvasWidget_) {
        change->add(canvasWidget_->makeSelectionLinetypeChange(linetype));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::applyCurrentLineweight(core::model::Lineweight weight) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Lineweight");
    if (auto settings = document_.lineSettings(); settings.lineweight != weight) {
        settings.lineweight = weight;
        change->add(std::make_unique<core::commands::SetLineSettingsCommand>(settings));
    }
    if (canvasWidget_) {
        change->add(canvasWidget_->makeSelectionLineweightChange(weight));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openLinetypeDialog(bool editScale) {
    LinetypeDialog dialog{document_, this};
    connect(&dialog, &LinetypeDialog::loadRequested, this, [this, &dialog] {
        const auto loaded = loadLinetypes(&dialog);
        if (!loaded.empty()) {
            dialog.refresh(document_, loaded);
        }
    });
    if (editScale) {
        dialog.focusScale();
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto chosen = dialog.settings();
    const auto& current = document_.lineSettings();
    if (chosen.linetype != current.linetype
        || !core::geometry::isClose(chosen.linetypeScale, current.linetypeScale, 1e-12)) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetLineSettingsCommand>(chosen), document_);
    }
}

void MainWindow::showListing(const QString& text) {
    if (listingWindow_ == nullptr) {
        listingWindow_ = new QDialog{this};
        listingWindow_->setObjectName(QStringLiteral("listing"));
        listingWindow_->setWindowTitle(tl("List"));
        listingWindow_->resize(460, 520);
        auto* layout = new QVBoxLayout{listingWindow_};
        auto* edit = new QPlainTextEdit{listingWindow_};
        edit->setReadOnly(true);
        layout->addWidget(edit);
        auto* buttons = new QDialogButtonBox{listingWindow_};
        auto* copy = buttons->addButton(tl("Copy"), QDialogButtonBox::ActionRole);
        auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
        close->setDefault(true);
        layout->addWidget(buttons);
        connect(copy, &QPushButton::clicked, edit, [edit] { QGuiApplication::clipboard()->setText(edit->toPlainText()); });
        connect(buttons, &QDialogButtonBox::rejected, listingWindow_, &QDialog::hide);
    }
    listingWindow_->findChild<QPlainTextEdit*>()->setPlainText(text);
    listingWindow_->show();
    listingWindow_->raise();
}

void MainWindow::openUnitsDialog(const std::optional<core::model::DrawingUnits>& draft) {
    if (blockEdit_) {
        appendHistory(tl("UNITS Close the block editor first: units belong to the whole drawing."));
        return;
    }
    UnitsDialog dialog{draft.value_or(document_.units()), this};
    const int result = dialog.exec();
    if (result == UnitsDialog::kPickDirection && canvasWidget_) {
        canvasWidget_->startDrawTool(ActiveDrawTool::PickDirection);
        unitsDraft_ = dialog.units();
    } else if (result == QDialog::Accepted && dialog.units() != document_.units()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetUnitsCommand>(dialog.units()), document_);
    }
}

void MainWindow::refreshTextStyles() {
    if (!textStyleCombo_) {
        return;
    }
    const QSignalBlocker block{textStyleCombo_};
    textStyleCombo_->clear();
    for (const auto& style : document_.textStyles().styles) {
        textStyleCombo_->addItem(QString::fromStdString(style.name));
    }
    textStyleCombo_->setCurrentIndex(static_cast<int>(document_.textStyles().current));
}

void MainWindow::applyTextStyle(const QString& name) {
    const auto styleName = name.toStdString();
    auto change = std::make_unique<core::commands::CompositeCommand>("Text style");
    auto table = document_.textStyles();
    const auto chosen = std::ranges::find(table.styles, styleName, &core::geometry::TextStyle::name);
    if (chosen == table.styles.end()) {
        return;
    }
    const auto index = static_cast<std::size_t>(chosen - table.styles.begin());
    if (index != table.current) {
        table.current = index;
        change->add(std::make_unique<core::commands::SetTextStylesCommand>(std::move(table)));
    }
    if (canvasWidget_) {
        std::vector<core::model::EntityId> texts;
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity != nullptr && tools::takesTextStyle(entity->geometry)) {
                texts.push_back(id);
            }
        }
        change->add(tools::makePropertyChange(document_, texts, "text_style", styleName));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openTextStyleDialog() {
    TextStyleDialog dialog{document_, this, blockEdit_ ? StyleNames::Locked : StyleNames::Editable};
    if (dialog.exec() == QDialog::Accepted && dialog.styles() != document_.textStyles()) {
        undoStack_.executeAndPush(
            std::make_unique<core::commands::SetTextStylesCommand>(dialog.styles(), "STYLE", dialog.renames()), document_
        );
    }
}

void MainWindow::refreshDimensionStyles() {
    if (!dimStyleCombo_) {
        return;
    }
    const QSignalBlocker block{dimStyleCombo_};
    dimStyleCombo_->clear();
    for (const auto& style : document_.dimensionStyles().styles) {
        dimStyleCombo_->addItem(QString::fromStdString(style.name));
    }
    dimStyleCombo_->setCurrentIndex(static_cast<int>(document_.dimensionStyles().current));
}

void MainWindow::applyDimensionStyle(const QString& name) {
    const auto styleName = name.toStdString();
    auto change = std::make_unique<core::commands::CompositeCommand>("Dimension style");
    auto table = document_.dimensionStyles();
    const auto chosen = std::ranges::find(table.styles, styleName, &core::geometry::DimensionStyle::name);
    if (chosen == table.styles.end()) {
        return;
    }
    const auto index = static_cast<std::size_t>(chosen - table.styles.begin());
    if (index != table.current) {
        table.current = index;
        change->add(std::make_unique<core::commands::SetDimensionStylesCommand>(std::move(table)));
    }
    if (canvasWidget_) {
        std::vector<core::model::EntityId> dimensions;
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity != nullptr && tools::takesDimensionStyle(entity->geometry)) {
                dimensions.push_back(id);
            }
        }
        change->add(tools::makePropertyChange(document_, dimensions, "dim_style", styleName));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openDimensionStyleDialog() {
    DimensionStyleDialog dialog{document_, this, blockEdit_ ? StyleNames::Locked : StyleNames::Editable};
    if (dialog.exec() == QDialog::Accepted && dialog.styles() != document_.dimensionStyles()) {
        undoStack_.executeAndPush(
            std::make_unique<core::commands::SetDimensionStylesCommand>(dialog.styles(), "DIMSTYLE", dialog.renames()), document_
        );
    }
}

void MainWindow::refreshTableStyles() {
    if (!tableStyleCombo_) {
        return;
    }
    const QSignalBlocker block{tableStyleCombo_};
    tableStyleCombo_->clear();
    for (const auto& style : document_.tableStyles().styles) {
        tableStyleCombo_->addItem(QString::fromStdString(style.name));
    }
    tableStyleCombo_->setCurrentIndex(static_cast<int>(document_.tableStyles().current));
}

void MainWindow::applyTableStyle(const QString& name) {
    const auto styleName = name.toStdString();
    auto change = std::make_unique<core::commands::CompositeCommand>("Table style");
    auto table = document_.tableStyles();
    const auto chosen = std::ranges::find(table.styles, styleName, &core::geometry::TableStyle::name);
    if (chosen == table.styles.end()) {
        return;
    }
    const auto index = static_cast<std::size_t>(chosen - table.styles.begin());
    if (index != table.current) {
        table.current = index;
        change->add(std::make_unique<core::commands::SetTableStylesCommand>(std::move(table)));
    }
    if (canvasWidget_) {
        std::vector<core::model::EntityId> tables;
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity != nullptr && tools::takesTableStyle(entity->geometry)) {
                tables.push_back(id);
            }
        }
        change->add(tools::makePropertyChange(document_, tables, "table_style", styleName));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openTableStyleDialog() {
    TableStyleDialog dialog{document_, this, blockEdit_ ? StyleNames::Locked : StyleNames::Editable};
    if (dialog.exec() == QDialog::Accepted && dialog.styles() != document_.tableStyles()) {
        undoStack_.executeAndPush(
            std::make_unique<core::commands::SetTableStylesCommand>(dialog.styles(), "TABLESTYLE", dialog.renames()), document_
        );
    }
}

void MainWindow::connectPatternFiles(HatchDialog& dialog) {
    connect(&dialog, &HatchDialog::loadRequested, this, [this, &dialog] {
        const auto loaded = loadHatchPatterns(&dialog);
        if (!loaded.empty()) {
            dialog.refresh(loaded);
        }
    });
    connect(&dialog, &HatchDialog::removeRequested, this, [this, &dialog](const QString& name) {
        removeHatchPattern(name, &dialog);
        dialog.refresh(core::geometry::hatchPatterns().front().name);
    });
}

void MainWindow::startHatching() {
    if (!canvasWidget_) {
        return;
    }
    HatchDialog dialog{canvasWidget_->toolSettings(), this, document_.units()};
    connectPatternFiles(dialog);
    if (dialog.exec() == QDialog::Accepted) {
        canvasWidget_->toolSettings() = dialog.settings();
        canvasWidget_->startDrawTool(ActiveDrawTool::Hatch);
    }
}

void MainWindow::startGradient() {
    if (!canvasWidget_) {
        return;
    }
    GradientDialog dialog{canvasWidget_->toolSettings(), this, document_.units()};
    if (dialog.exec() == QDialog::Accepted) {
        canvasWidget_->toolSettings() = dialog.settings();
        canvasWidget_->startDrawTool(ActiveDrawTool::Gradient);
    }
}

void MainWindow::startInsertingBlock() {
    if (!canvasWidget_) {
        return;
    }
    canvasWidget_->toolSettings().insertSource.reset();
    const bool any = std::ranges::any_of(document_.blocks(), [](const auto& b) {
        return !b->name.starts_with('*') && !core::model::isReference(*b);
    });
    if (any) {
        InsertBlockDialog dialog{
            document_.blocks(), canvasWidget_->toolSettings(),
            [this](const core::model::BlockPtr& block, const QSize& size) {
                return canvasWidget_->blockPreview(block, size, devicePixelRatioF());
            },
            this, document_.units()
        };
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        canvasWidget_->toolSettings() = dialog.settings();
    }
    canvasWidget_->startDrawTool(ActiveDrawTool::InsertBlock); // says so when there are no blocks
}

void MainWindow::startInsertingTable() {
    if (!canvasWidget_) {
        return;
    }
    auto& settings = canvasWidget_->toolSettings();
    core::geometry::Table table;
    if (settings.table) {
        // The last one without its texts.
        table = *settings.table;
        table.rotation = {};
        std::ranges::for_each(table.cells, [](std::string& cell) { cell.clear(); });
        table.fields.clear();
        const auto* style = document_.findTableStyle(table.style.name);
        table.style = style != nullptr ? *style : document_.currentTableStyle();
    } else {
        const auto& style = document_.currentTableStyle();
        const double height = settings.textHeight;
        table = core::geometry::Table::make(3, 4, 16.0 * height, 2.0 * height);
        table.scale = height / style.dataHeight;
        table.style = style;
        table.title = table.header = true;
    }
    openTableDialog(std::move(table), std::nullopt);
}

void MainWindow::openTableDialog(
    core::geometry::Table table, std::optional<core::model::EntityId> id, const std::optional<core::geometry::CellField>& draft
) {
    TableDialog dialog{document_, std::move(table), id ? TableDialog::Purpose::Edit : TableDialog::Purpose::Place, this};
    if (!blockEdit_) {
        dialog.offerFields(fieldFacts(filePath_), draft);
    }
    const int result = dialog.exec();
    if (result == TableDialog::kPickObject) {
        canvasWidget_->requestObject(tl("Select the object"), [this, id, table = dialog.table(), field = dialog.fieldDraft()](auto object) mutable {
            field.field.object = object ? object->value : field.field.object;
            // Not from within the click on the object.
            QMetaObject::invokeMethod(this, [this, id, table, field] { openTableDialog(table, id, field); }, Qt::QueuedConnection);
        });
        return;
    }
    if (result != QDialog::Accepted) {
        return;
    }
    if (!id) {
        canvasWidget_->toolSettings().table = std::make_shared<const core::geometry::Table>(dialog.table());
        canvasWidget_->startDrawTool(ActiveDrawTool::Table);
        return;
    }
    const auto* entity = document_.findEntity(*id);
    const auto* before = entity != nullptr ? std::get_if<core::geometry::Table>(&entity->geometry) : nullptr;
    if (before == nullptr || dialog.table() == *before) {
        return;
    }
    auto after = *entity;
    after.geometry = dialog.table();
    undoStack_.executeAndPush(
        std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{*entity}, std::vector{std::move(after)}, "TABLEDIT"
        ),
        document_
    );
}

void MainWindow::editTable(core::model::EntityId id) {
    const auto* entity = document_.findEntity(id);
    const auto* table = entity != nullptr ? std::get_if<core::geometry::Table>(&entity->geometry) : nullptr;
    if (table != nullptr) {
        openTableDialog(*table, id);
    }
}

void MainWindow::editSelectedText() {
    if (canvasWidget_) {
        const auto ids = canvasWidget_->selectedEntityIds();
        const std::vector<core::model::EntityId> selected(ids.begin(), ids.end());
        if (std::ranges::any_of(selected, [this](auto id) { return canvasWidget_->editText(id); })) {
            return;
        }
    }
    appendHistory(tl("TEXTEDIT Select a text or double-click it."));
}

void MainWindow::editSelectedTable() {
    if (canvasWidget_) {
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
                editTable(id);
                return;
            }
        }
    }
    appendHistory(tl("TABLEDIT Select a table or double-click it."));
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event && event->type() == QEvent::KeyPress) {
        // A QShortcut of this window does not work over a dialog.
        auto* dialog = QApplication::activeModalWidget();
        const QKeySequence keys{static_cast<QKeyEvent*>(event)->keyCombination()};
        if (dialog != nullptr && QApplication::activePopupWidget() == nullptr
            && program_.shortcuts.actionWith(keys) == QLatin1String{"HELP"}) {
            toggleHelpOver(*dialog);
            return true;
        }
        if (centralStack_ &&
            centralStack_->currentWidget() == drawingPageWidget_ &&
            canvasWidget_ &&
            QWidget::keyboardGrabber() == nullptr && // e.g. a layout tab being dragged
            QApplication::activePopupWidget() == nullptr &&
            QApplication::activeModalWidget() == nullptr) {
            QWidget* focused = QApplication::focusWidget();
            auto* keyEvent = static_cast<QKeyEvent*>(event);
            if (commandDock_ && (focused == commandDock_->input() || watched == commandDock_->input())) {
                const bool escape = keyEvent->key() == Qt::Key_Escape;
                // Clicked, but the user went back to the drawing: so does the typing.
                if (!escape && (!commandDock_->input()->text().isEmpty() || !canvasWidget_->underMouse())) {
                    return QMainWindow::eventFilter(watched, event);
                }
                commandDock_->input()->clear();
                giveKeyboardToDrawing();
                focused = canvasWidget_;
            }
            // Do not hijack keys if the user is in a field, e.g. of the properties
            const bool inChat = focused != nullptr && chatPanel_ != nullptr && chatPanel_->isAncestorOf(focused);
            auto* target = qobject_cast<QWidget*>(watched);
            const bool inQuick = target != nullptr && (target == quickProperties_ || quickProperties_->isAncestorOf(target));
            if (!inChat && !inQuick && !isWrittenIn(focused) && watched != canvasWidget_) {
                if (canvasWidget_->handleDynamicKeyPress(keyEvent)) {
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QString MainWindow::formatRichToolTip(
    const QString& title,
    const QString& summary,
    const QString& details,
    const QString& commandName
) {
    QString html = QStringLiteral(
        "<div style='max-width: 310px; color: #dfe1e5;'>"
        "<div style='font-weight: bold; font-size: 12px; color: #ffffff; margin-bottom: 6px;'>%1</div>"
        "<div style='font-size: 12px; margin-bottom: 8px;'>%2</div>"
    ).arg(title.toHtmlEscaped(), summary.toHtmlEscaped());

    if (!details.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 11px; color: #ced0d6; line-height: 1.35;'>%1</div>"
        ).arg(details.toHtmlEscaped());
    }
    if (!commandName.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 10px; color: #9da0a8; margin-top: 6px;'>%1</div>"
        ).arg(tl("Command: <b>%1</b>").arg(shownCommand(commandName).toHtmlEscaped()));
    }
    html += QStringLiteral("</div>");
    return Theme::css(html);
}

void MainWindow::recordCommand(const QString& commandName) {
    if (commandName.isEmpty() || runBesideTool(commandName)) {
        return;
    }
    lastCommand_ = commandName;
    recentCommands_.removeAll(commandName);
    recentCommands_.prepend(commandName);
    while (recentCommands_.size() > 8) {
        recentCommands_.removeLast();
    }
    if (commandDock_) {
        commandDock_->triggerCommand(commandName);
    }
    if (canvasWidget_) {
        canvasWidget_->finishTextEditing();
    }
    runCommand(commandName);
}

void MainWindow::switchToStartTab() {
    if (!centralStack_ || !startPageWidget_) {
        return;
    }
    if (canvasWidget_) {
        canvasWidget_->finishTextEditing();
    }
    refreshStartPage();
    centralStack_->setCurrentWidget(startPageWidget_);
    showDrawingControls(false);
    updateDocumentTitle();
}

void MainWindow::switchToDrawingTab(int docIndex) {
    if (!centralStack_ || !drawingPageWidget_ || docIndex < 0 || docIndex >= static_cast<int>(drawings_.size())) {
        return;
    }
    if (docIndex != activeDocTabIndex_) {
        const int left = activeDocTabIndex_;
        const bool wasBeside = docIndex == sideDrawing_;
        parkDrawing();
        unparkDrawing(docIndex);
        if (wasBeside) {
            sideDrawing_ = left;
            swapPanes();
        }
        showSideDrawing();
    }
    centralStack_->setCurrentWidget(drawingPageWidget_);
    showDrawingControls(true);
    updateDocumentTitle();
    giveKeyboardToDrawing();
}

/// The start page has only the Plik, Okno and Pomoc menus.
void MainWindow::showDrawingControls(bool shown) {
    for (QAction* act : drawingOnlyMenuActions_) {
        if (act) {
            act->setVisible(shown);
        }
    }
    if (statusBar()) {
        statusBar()->setVisible(shown);
    }
    drawingShown_ = shown;
    showParts();
    if (shown && std::exchange(libraryWaits_, false)) {
        showLibrary();
    }
}

void MainWindow::setupCentralWorkspace() {
    auto* wrapper = new QWidget{this};
    auto* vLayout = new QVBoxLayout{wrapper};
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    auto* docTabsBar = createDrawingTabs(wrapper);

    centralStack_ = new QStackedWidget{wrapper};
    startPageWidget_ = createStartPageWidget(centralStack_);

    drawingPageWidget_ = new QWidget{centralStack_};
    auto* grid = new QGridLayout{drawingPageWidget_};
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);

    canvasWidget_ = new CanvasWidget{drawingPageWidget_};
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    connectPreferences();
    connect(
        canvasWidget_,
        &CanvasWidget::cursorWorldPositionChanged,
        this,
        &MainWindow::onCursorWorldPositionChanged
    );
    connect(
        canvasWidget_,
        &CanvasWidget::canvasContextMenuRequested,
        this,
        &MainWindow::showCanvasContextMenu
    );
    connect(canvasWidget_, &CanvasWidget::snapMenuRequested, this, &MainWindow::showSnapOnceMenu);
    connect(canvasWidget_, &CanvasWidget::hyperlinkRequested, this, [this](core::model::EntityId id) {
        if (const auto* entity = document_.findEntity(id); entity != nullptr && entity->hyperlink) {
            openHyperlink(core::model::Hyperlink{*entity->hyperlink}); // it may close this drawing
        }
    }, Qt::QueuedConnection);
    connect(canvasWidget_, &CanvasWidget::viewTurned, this, [this] { updateDocumentTitle(); });
    connect(canvasWidget_, &CanvasWidget::ucsMenuRequested, this, [this](const QPoint& at) {
        auto* menu = new QMenu{this};
        menu->setAttribute(Qt::WA_DeleteOnClose);
        fillUcsMenu(menu, true);
        menu->popup(at);
    });
    connect(
        canvasWidget_,
        &CanvasWidget::dynamicCommandSubmitted,
        this,
        [this](const QString& cmd) {
            if (runBesideTool(cmd)) {
                return;
            }
            if (commandDock_ && !cmd.isEmpty()) {
                commandDock_->clearPrompt();
                commandDock_->appendHistory(tl("Command: %1").arg(cmd));
            }
            onCommandSubmitted(cmd);
        }
    );
    connect(canvasWidget_, &CanvasWidget::consoleMessageRequested, this, &MainWindow::appendHistory);
    connect(canvasWidget_, &CanvasWidget::toolInputTyped, this, [this](const QString& text) {
        if (commandDock_) {
            commandDock_->setAnswer(text);
        }
    });
    connect(canvasWidget_, &CanvasWidget::toolEnded, this, [this] {
        if (commandDock_ && canvasWidget_->activeDrawTool() == ActiveDrawTool::None) {
            commandDock_->clearPrompt();
            canvasWidget_->setPromptOptions({});
        }
    });

    connect(canvasWidget_, &CanvasWidget::blockEditRequested, this, [this](const QString& name) {
        editBlock(name.toStdString());
    });
    connect(canvasWidget_, &CanvasWidget::tableEditRequested, this, &MainWindow::editTable);
    connect(canvasWidget_, &CanvasWidget::groupRequested, this, &MainWindow::chooseGroup);
    connect(canvasWidget_, &CanvasWidget::fieldRequested, this, &MainWindow::insertField);

    auto* vScroll = new QScrollBar{Qt::Vertical, drawingPageWidget_};
    vScroll->setRange(-2000, 2000);
    vScroll->setValue(0);
    auto lastV = std::make_shared<int>(0);
    connect(vScroll, &QScrollBar::valueChanged, this, [this, lastV](int val) {
        const int delta = val - *lastV;
        *lastV = val;
        if (canvasWidget_) {
            canvasWidget_->panByScreenDelta(0.0, static_cast<double>(-delta * 6));
        }
    });

    auto* hScroll = new QScrollBar{Qt::Horizontal, drawingPageWidget_};
    hScroll->setRange(-2000, 2000);
    hScroll->setValue(0);
    auto lastH = std::make_shared<int>(0);
    connect(hScroll, &QScrollBar::valueChanged, this, [this, lastH](int val) {
        const int delta = val - *lastH;
        *lastH = val;
        if (canvasWidget_) {
            canvasWidget_->panByScreenDelta(static_cast<double>(-delta * 6), 0.0);
        }
    });

    auto* cornerBox = new QWidget{drawingPageWidget_};
    cornerBox->setStyleSheet(Theme::css(QStringLiteral("background-color: #2b2d30;")));

    grid->addWidget(createBlockEditBar(drawingPageWidget_), 0, 0, 1, 2);
    grid->addWidget(createDrawingPanes(drawingPageWidget_), 1, 0);
    grid->addWidget(vScroll, 1, 1);
    grid->addWidget(hScroll, 2, 0);
    grid->addWidget(cornerBox, 2, 1);
    grid->setRowStretch(1, 1);
    grid->setColumnStretch(0, 1);

    centralStack_->addWidget(startPageWidget_);
    centralStack_->addWidget(drawingPageWidget_);

    vLayout->addWidget(docTabsBar);
    vLayout->addWidget(centralStack_, 1);

    setCentralWidget(wrapper);
    centralStack_->setCurrentWidget(startPageWidget_);
}

void MainWindow::setupCommandDock() {
    commandDock_ = new CommandLineDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, commandDock_);
    connect(commandDock_, &CommandLineDock::commandSubmitted, this, [this](const QString& text) {
        // Coordinates, options and text belong to the running command.
        if (canvasWidget_ == nullptr || !canvasWidget_->submitToolInput(text)) {
            if (runBesideTool(text)) {
                return;
            }
            if (!text.isEmpty()) {
                commandDock_->clearPrompt();
                commandDock_->appendHistory(tl("Command: %1").arg(text));
            }
            onCommandSubmitted(text);
        }
        giveKeyboardToDrawing();
    });
    connect(commandDock_, &CommandLineDock::inputEntered, this, [this] {
        if (canvasWidget_) {
            const QString text = commandDock_->input()->text(); // stays, to be typed on
            canvasWidget_->setTypedInput({});
            commandDock_->setTyped(text);
        }
    });
    if (canvasWidget_) {
        connect(canvasWidget_, &CanvasWidget::typedInputChanged, commandDock_, &CommandLineDock::setTyped);
        canvasWidget_->setTypedInputAtCursor(false);
        connect(commandDock_, &QDockWidget::visibilityChanged, canvasWidget_, [this](bool visible) {
            canvasWidget_->setTypedInputAtCursor(!visible); // without a console there is nowhere else
        });
    }
    connect(commandDock_, &CommandLineDock::optionChosen, this, [this](const QString& key) {
        if (canvasWidget_ == nullptr) {
            return;
        }
        if (key.isEmpty()) {
            canvasWidget_->finishActiveTool();
        } else {
            canvasWidget_->submitToolInput(key);
        }
        giveKeyboardToDrawing();
    });
    giveKeyboardToDrawing();
}

void MainWindow::giveKeyboardToDrawing() {
    // A text being edited keeps it.
    if (canvasWidget_ && canvasWidget_->textEditor() == nullptr) {
        canvasWidget_->setFocus();
    }
}

void MainWindow::registerToolAction(
    QToolBar* toolbar,
    int iconId,
    const QString& title,
    const QString& summary,
    const QString& details,
    const QString& commandName
) {
    auto* action = toolbar->addAction(
        CadIcons::icon(static_cast<CadIconId>(iconId), 20),
        title
    );
    action->setToolTip(formatRichToolTip(title, summary, details, commandName));
    bindCommand(action, commandName);
}

void MainWindow::onCursorWorldPositionChanged(double worldX, double worldY) {
    cursorWorld_ = {worldX, worldY};
    if (coordsLabel_) {
        const auto shown = [&](double value) {
            return QString::fromStdString(core::model::formatLength(document_.units(), value));
        };
        const auto inUcs = document_.ucs().fromWorld(cursorWorld_);
        coordsLabel_->setText(QStringLiteral("%1, %2, %3").arg(shown(inUcs.x), shown(inUcs.y), shown(0.0)));
    }
}

void MainWindow::onCommandSubmitted(const QString& commandText) {
    if (canvasWidget_) {
        canvasWidget_->finishTextEditing();
    }
    if (runLisp(commandText)) {
        return;
    }
    QString upper = commandText.trimmed().toUpper();
    if (upper.isEmpty()) {
        if (canvasWidget_ && canvasWidget_->activeDrawTool() != ActiveDrawTool::None) {
            canvasWidget_->finishActiveTool();
            return;
        }
        if (lastCommand_.isEmpty()) {
            return;
        }
        upper = lastCommand_;
        if (commandDock_) {
            commandDock_->triggerCommand(upper);
        }
    } else {
        const auto commands = tools::standardCommands();
        const auto name = upper.toStdString();
        if (const auto* typed = tools::findTypedCommand(commands, name)) {
            upper = QString::fromUtf8(typed->name.data(), static_cast<qsizetype>(typed->name.size())); // E is not the same in both languages
        } else if (const auto* known = tools::findCommand(commands, name)) {
            appendHistory(
                (core::text::language() == core::text::Language::English
                     ? tl("“%1” is the Polish name of a command. Type %2.")
                     : tl("“%1” is the English name of a command. Type %2 or _%1."))
                    .arg(upper, shownCommand(*known))
            );
            return;
        }
        lastCommand_ = upper;
        recentCommands_.removeAll(upper);
        recentCommands_.prepend(upper);
    }
    runCommand(upper);
}

void MainWindow::runCommand(const QString& upper) {
    leaveLisp();
    const auto* info = tools::findCommand(tools::standardCommands(), upper.toStdString());
    if (info != nullptr) {
        const auto handler = commandHandlers_.find(std::string{info->name});
        if (handler != commandHandlers_.end()) {
            if (!isCommandUsable(upper)) {
                return; // no drawing, and no console to say so
            }
            if (info->name == "UNDO" && canvasWidget_->undoInCommand()) {
                return; // the command goes on
            }
            if (commandDock_) {
                commandDock_->setCommand(shownCommand(*info));
            }
            if (info->name == "HELP") {
                handler->second(); // about the command that goes on
                return;
            }
            const QString name = QString::fromLatin1(info->name.data(), static_cast<qsizetype>(info->name.size()));
            const QString outer = std::exchange(startingCommand_, name);
            handler->second();
            startingCommand_ = outer;
            toolCommand_ = canvasWidget_->activeDrawTool() != ActiveDrawTool::None ? name : QString{};
            if (!toolCommand_.isEmpty() && helpView_->isAncestorOf(QApplication::focusWidget())) {
                giveKeyboardToDrawing(); // a button of a toolbar leaves it in the help
            }
            return;
        }
    }
    if (info == nullptr && runScriptCommand(upper)) {
        return;
    }
    appendHistory(tl("Unknown command “%1”. Type the name of a command, e.g. LINE or L.").arg(upper));
}

bool MainWindow::isCommandAvailable(const QString& commandName) const {
    const auto* info = tools::findCommand(tools::standardCommands(), commandName.trimmed().toUpper().toStdString());
    return info != nullptr && commandHandlers_.contains(std::string{info->name});
}

QString MainWindow::comingSoonToolTip(const QString& title) {
    return formatRichToolTip(
        title.isEmpty() ? tl("Coming soon") : title,
        tl("Coming soon in PongoCAD"),
        tl("This feature is not available yet.")
    );
}

QString plainTitle(QString text) {
    text.remove(QLatin1Char('&'));
    if (text.endsWith(QStringLiteral("..."))) {
        text.chop(3);
    }
    return text.trimmed();
}

void MainWindow::bindCommand(QAction* action, const QString& commandName) {
    action->setProperty("pongoCommand", commandName);
    if (!isCommandAvailable(commandName)) {
        action->setEnabled(false);
        action->setToolTip(comingSoonToolTip(plainTitle(action->text())));
        action->setStatusTip(tl("Coming soon in PongoCAD"));
        if (auto* menu = qobject_cast<QMenu*>(action->parent())) {
            menu->setToolTipsVisible(true);
        }
        return;
    }
    showKeys(action);
    action->setEnabled(isCommandUsable(commandName));
    connect(action, &QAction::triggered, this, [this, commandName] { recordCommand(commandName); });
}

void MainWindow::bindCommand(QAbstractButton* button, const QString& commandName) {
    button->setProperty("pongoCommand", commandName);
    if (!isCommandAvailable(commandName)) {
        button->setEnabled(false);
        button->setToolTip(comingSoonToolTip(plainTitle(button->text())));
        return;
    }
    button->setEnabled(isCommandUsable(commandName));
    connect(button, &QAbstractButton::clicked, this, [this, commandName] { recordCommand(commandName); });
}

void MainWindow::openLayerManager() {
    const LayerManagerDialog* opened = nullptr;
    const auto* current = currentSheetView();
    LayerManagerDialog dialog{
        document_,
        [this, &opened](const std::vector<core::model::Layer>& layers, core::model::LayerId active) {
            auto change = std::make_unique<core::commands::CompositeCommand>("Layers");
            if (layers != document_.layers() || active != document_.activeLayerId()) {
                change->add(std::make_unique<core::commands::SetLayersCommand>(document_.layers(), document_.activeLayerId(), layers, active));
            }
            if (opened->view()) {
                addViewLayers(*change, *opened->view());
            }
            if (!change->empty()) {
                undoStack_.executeAndPush(std::move(change), document_);
            }
        },
        this,
        current != nullptr ? std::optional{*current} : std::nullopt,
    };
    opened = &dialog;
    dialog.exec();
}

void MainWindow::appendHistory(const QString& line) {
    if (commandDock_) {
        commandDock_->showMessage(line);
        if (canvasWidget_) {
            canvasWidget_->setPromptOptions(commandDock_->prompt().options());
        }
    }
}

void MainWindow::registerCommandHandlers() {
    // Starts a canvas tool and optionally prints its first prompt.
    const auto tool = [this](ActiveDrawTool kind, QString prompt = {}) {
        return [this, kind, prompt] {
            if (canvasWidget_) {
                canvasWidget_->startDrawTool(kind);
            }
            if (!prompt.isEmpty()) {
                appendHistory(prompt);
            }
        };
    };
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        // Only names from tools::standardCommands(): the catalog is the one list.
        Q_ASSERT_X(tools::findCommand(tools::standardCommands(), name) != nullptr, "registerCommandHandlers", "command missing from CommandCatalog");
        commandHandlers_.emplace(std::string{name}, std::move(handler));
    };

    on("SCRIPT", [this] {
        loadScripts(QFileDialog::getOpenFileNames(this, tl("Load Script"), {}, tl("Scripts (*.py *.lsp)")));
    });
    on("LINE", tool(ActiveDrawTool::Line, tl("LINE Specify the first point:")));
    on("CIRCLE", tool(ActiveDrawTool::Circle));
    on("PLINE", tool(ActiveDrawTool::Polyline, tl("PLINE Specify the start point:")));
    on("XLINE", tool(ActiveDrawTool::ConstructionLine));
    on("RAY", tool(ActiveDrawTool::Ray));
    on("POLYGON", tool(ActiveDrawTool::Polygon));
    on("RECTANG", tool(ActiveDrawTool::Rectangle));
    on("ARC", tool(ActiveDrawTool::Arc));
    on("POINT", tool(ActiveDrawTool::Point));
    on("MULTIPLE", tool(ActiveDrawTool::PointMultiple));
    on("ELLIPSE", tool(ActiveDrawTool::Ellipse));
    on("ELC", tool(ActiveDrawTool::EllipseCenter));
    on("ELA", tool(ActiveDrawTool::EllipseArc));
    on("SPLINE", tool(ActiveDrawTool::Spline));
    on("REVCLOUD", tool(ActiveDrawTool::RevisionCloud));
    on("DONUT", tool(ActiveDrawTool::Donut));
    on("SOLID", tool(ActiveDrawTool::Solid));
    on("MLINE", tool(ActiveDrawTool::Multiline));
    on("WIPEOUT", tool(ActiveDrawTool::Wipeout));
    on("TEXT", tool(ActiveDrawTool::TextSingle));
    on("MTEXT", tool(ActiveDrawTool::TextMultiline));
    on("ATTDEF", tool(ActiveDrawTool::DefineAttribute));
    on("HATCH", [this] { startHatching(); });
    on("GRADIENT", [this] { startGradient(); });
    on("BOUNDARY", tool(ActiveDrawTool::Boundary));
    on("SLOPE", [this] {
        canvasWidget_->toolSettings().insertSource.reset(); // the Library may have left a sign there
        canvasWidget_->startDrawTool(ActiveDrawTool::Slope);
    });
    on("DIVIDE", tool(ActiveDrawTool::Divide));
    on("MEASURE", tool(ActiveDrawTool::Measure));
    on("MEASUREGEOM", tool(ActiveDrawTool::MeasureGeometry));
    on("DIST", tool(ActiveDrawTool::Distance));
    on("AREA", tool(ActiveDrawTool::Area));
    on("MEASURERADIUS", tool(ActiveDrawTool::MeasureRadius));
    on("MEASUREANGLE", tool(ActiveDrawTool::MeasureAngle));
    on("ID", tool(ActiveDrawTool::PointCoordinates));
    on("LIST", tool(ActiveDrawTool::List));
    on("DRAWORDER", tool(ActiveDrawTool::DrawOrder));
    on("BRINGTOFRONT", tool(ActiveDrawTool::BringToFront));
    on("SENDTOBACK", tool(ActiveDrawTool::SendToBack));
    on("BRINGABOVE", tool(ActiveDrawTool::BringAbove));
    on("SENDUNDER", tool(ActiveDrawTool::SendBelow));
    on("REGION", tool(ActiveDrawTool::MakeRegion));
    on("UNION", tool(ActiveDrawTool::UniteRegions));
    on("SUBTRACT", tool(ActiveDrawTool::SubtractRegions));
    on("INTERSECT", tool(ActiveDrawTool::IntersectRegions));
    on("BLOCK", [this] { openMakeBlockDialog(); });
    on("INSERT", [this] { startInsertingBlock(); });
    on("TABLE", [this] { startInsertingTable(); });
    on("TABLEDIT", [this] { editSelectedTable(); });
    on("TEXTEDIT", [this] { withSelected([this] { editSelectedText(); }); });
    on("FIELD", [this] { insertField(core::geometry::TextField{core::geometry::TextFieldKind::Object}); });
    on("UPDATEFIELD", [this] {
        canvasWidget_->finishTextEditing();
        appendHistory(tl("UPDATEFIELD Texts with new values: %1.").arg(updateFields(fieldFacts(filePath_))));
    });
    on("MVIEW", tool(ActiveDrawTool::SheetView));
    on("VPORTS", tool(ActiveDrawTool::Views));
    on("VPORTS1", [this] {
        if (canvasWidget_->isPaperSpace()) {
            canvasWidget_->startDrawTool(ActiveDrawTool::SheetView);
            return;
        }
        canvasWidget_->cancelActiveTool();
        modelPanes_->divide(1, core::model::ViewArrangement::Grid);
        appendHistory(tl("VPORTS The model is shown in one part."));
    });
    on("VPORTS2", tool(ActiveDrawTool::TwoSheetViews));
    on("VPORTS3", tool(ActiveDrawTool::ThreeSheetViews));
    on("VPORTS4", tool(ActiveDrawTool::FourSheetViews));
    on("DIM", tool(ActiveDrawTool::Dimension));
    on("DIMLINEAR", tool(ActiveDrawTool::DimLinear));
    on("DIMALIGNED", tool(ActiveDrawTool::DimAligned));
    on("DIMRADIUS", tool(ActiveDrawTool::DimRadius));
    on("DIMDIAMETER", tool(ActiveDrawTool::DimDiameter));
    on("DIMANGULAR", tool(ActiveDrawTool::DimAngular));
    on("MLEADER", tool(ActiveDrawTool::Leader));
    on("DIMBASELINE", tool(ActiveDrawTool::DimBaseline));
    on("DIMCONTINUE", tool(ActiveDrawTool::DimContinue));
    on("DIMARC", tool(ActiveDrawTool::DimArcLength));
    on("DIMORDINATE", tool(ActiveDrawTool::DimOrdinate));
    on("DIMJOGGED", tool(ActiveDrawTool::DimJogged));
    on("QDIM", tool(ActiveDrawTool::QuickDimension));
    on("DIMCENTER", tool(ActiveDrawTool::CenterMark));
    on("DIMSPACE", tool(ActiveDrawTool::DimSpace));
    on("DIMBREAK", tool(ActiveDrawTool::DimBreak));
    on("DIMOBLIQUE", tool(ActiveDrawTool::DimOblique));
    on("DIMTEXTHOME", tool(ActiveDrawTool::DimTextHome));
    on("DIMTEXTANGLE", tool(ActiveDrawTool::DimTextAngle));
    on("DIMTEXTLEFT", tool(ActiveDrawTool::DimTextLeft));
    on("DIMTEXTCENTER", tool(ActiveDrawTool::DimTextCenter));
    on("DIMTEXTRIGHT", tool(ActiveDrawTool::DimTextRight));
    on("DIMUPDATE", tool(ActiveDrawTool::DimUpdate));
    on("DIMREASSOCIATE", tool(ActiveDrawTool::DimReassociate));
    on("DIMDISASSOCIATE", tool(ActiveDrawTool::DimDisassociate));
    on("ABOUT", [this] { AboutDialog{this}.exec(); });
    on("REPORTBUG", [] { QDesktopServices::openUrl(QUrl{QStringLiteral("https://github.com/jerzytab/PongoCAD/issues")}); });
    on("STYLE", [this] { openTextStyleDialog(); });
    on("TABLESTYLE", [this] { openTableStyleDialog(); });
    on("DIMSTYLE", [this] { openDimensionStyleDialog(); });
    on("MOVE", tool(ActiveDrawTool::Move));
    on("COPY", tool(ActiveDrawTool::Copy));
    on("ROTATE", tool(ActiveDrawTool::Rotate));
    on("SCALE", tool(ActiveDrawTool::Scale));
    on("OFFSET", tool(ActiveDrawTool::Offset));
    on("MIRROR", tool(ActiveDrawTool::Mirror));
    on("TRIM", tool(ActiveDrawTool::Trim));
    on("EXTEND", tool(ActiveDrawTool::Extend));
    on("LENGTHEN", tool(ActiveDrawTool::Lengthen));
    on("FILLET", tool(ActiveDrawTool::Fillet));
    on("CHAMFER", tool(ActiveDrawTool::Chamfer));
    on("BLEND", tool(ActiveDrawTool::Blend));
    on("BREAK", tool(ActiveDrawTool::Break));
    on("BREAKATPOINT", tool(ActiveDrawTool::BreakAtPoint));
    on("JOIN", tool(ActiveDrawTool::Join));
    on("PEDIT", tool(ActiveDrawTool::PolylineEdit));
    on("MLEDIT", [this] { chooseMultilineEdit(); });
    on("SPLINEDIT", tool(ActiveDrawTool::SplineEdit));
    on("SETBYLAYER", tool(ActiveDrawTool::SetByLayer));
    on("ALIGN", tool(ActiveDrawTool::AlignObjects));
    on("TEXTALIGN", tool(ActiveDrawTool::AlignTexts));
    on("FS", tool(ActiveDrawTool::SelectTouching));
    on("HIDEOBJECTS", tool(ActiveDrawTool::HideObjects));
    on("ISOLATEOBJECTS", tool(ActiveDrawTool::IsolateObjects));
    on("UNISOLATEOBJECTS", tool(ActiveDrawTool::ShowObjects));
    on("GROUP", tool(ActiveDrawTool::Group));
    on("UNGROUP", tool(ActiveDrawTool::Ungroup));
    on("CLASSICGROUP", [this] { openGroups(); });
    on("PICKSTYLE", [this] {
        const bool whole = !canvasWidget_->selectsWholeGroups();
        canvasWidget_->setSelectsWholeGroups(whole);
        appendHistory(whole ? tl("PICKSTYLE A click selects the whole group.") : tl("PICKSTYLE A click selects one object of a group."));
    });
    on("WBLOCK", [this] { openWriteBlock(); });
    on("SCALETEXT", tool(ActiveDrawTool::ScaleText));
    on("JUSTIFYTEXT", tool(ActiveDrawTool::JustifyText));
    on("MLEADERALIGN", tool(ActiveDrawTool::AlignLeaders));
    on("AIMLEADEREDITADD", tool(ActiveDrawTool::AddLeaderLine));
    on("AIMLEADEREDITREMOVE", tool(ActiveDrawTool::RemoveLeaderLine));
    on("MLEADERCOLLECT", tool(ActiveDrawTool::CollectLeaders));
    on("VPCLIP", tool(ActiveDrawTool::ClipView));
    on("XCLIPFRAME", tool(ActiveDrawTool::ReferenceFrames));
    on("CHSPACE", tool(ActiveDrawTool::ChangeSpace));
    on("STRETCH", tool(ActiveDrawTool::Stretch));
    on("MATCHPROP", tool(ActiveDrawTool::MatchProperties));
    on("ARRAY", tool(ActiveDrawTool::Array));
    on("ARRAYCLASSIC", [this] { openArrayDialog(); });
    // While a text is typed there is nothing of the drawing to copy.
    const auto clip = [this](ActiveDrawTool kind) {
        return [this, kind] {
            if (canvasWidget_ && !canvasWidget_->isTypingText()) {
                canvasWidget_->startDrawTool(kind);
            }
        };
    };
    const auto paste = [this](CanvasWidget::PasteMode mode) {
        return [this, mode] {
            if (canvasWidget_) {
                canvasWidget_->pasteFromClipboard(mode);
            }
        };
    };
    on("COPYCLIP", clip(ActiveDrawTool::CopyClip));
    on("CUTCLIP", clip(ActiveDrawTool::CutClip));
    on("COPYBASE", clip(ActiveDrawTool::CopyBase));
    on("PASTECLIP", paste(CanvasWidget::PasteMode::AtPoint));
    on("PASTEBLOCK", paste(CanvasWidget::PasteMode::AsBlock));
    on("PASTEORIG", paste(CanvasWidget::PasteMode::InPlace));

    on("LAYER", [this] { openLayerManager(); });
    on("LAYERP", [this] { restorePreviousLayers(); });
    on("LAYMCUR", tool(ActiveDrawTool::LayerMakeCurrent));
    on("LAYOFF", tool(ActiveDrawTool::LayerOff));
    on("LAYON", tool(ActiveDrawTool::LayersOn));
    on("LAYFRZ", tool(ActiveDrawTool::LayerFreeze));
    on("LAYTHW", tool(ActiveDrawTool::LayersThaw));
    on("LAYLCK", tool(ActiveDrawTool::LayerLock));
    on("LAYULK", tool(ActiveDrawTool::LayerUnlock));
    on("LAYISO", tool(ActiveDrawTool::LayerIsolate));
    on("LAYUNISO", tool(ActiveDrawTool::LayerUnisolate));
    on("LAYCUR", tool(ActiveDrawTool::ToCurrentLayer));
    on("LAYMCH", tool(ActiveDrawTool::MatchLayer));
    on("LAYMRG", tool(ActiveDrawTool::MergeLayers));
    on("LAYDEL", tool(ActiveDrawTool::DeleteLayers));
    on("COPYTOLAYER", tool(ActiveDrawTool::CopyToLayer));
    on("LAYVPI", tool(ActiveDrawTool::LayerIsolateInView));
    on("LAYWALK", [this] { openLayerWalk(); });
    on("LAYERSTATE", [this] { openLayerStates(); });
    on("LAYLOCKFADECTL", [this] {
        canvasWidget_->setLockedFaded(!canvasWidget_->isLockedFaded());
        appendHistory(
            canvasWidget_->isLockedFaded() ? tl("LAYLOCKFADECTL Objects on locked layers: FADED")
                                           : tl("LAYLOCKFADECTL Objects on locked layers: NORMAL")
        );
    });
    on("PROPERTIES", [this] { togglePropertiesPanel(); });
    on("LIBRARY", [this] { toggleLibrary(); });
    on("QUICKCALC", [this] { toggleCalculator(); });
    on("HISTORY", [this] { toggleHistory(); });
    on("SCRIPTEDITOR", [this] { toggleScriptEditor(); });
    on("MACRO", [this] { showMacros(); });
    on("COMMIT", [this] { toggleCommit(); });
    on("AICHAT", [this] { toggleChat(); });
    on("PACKAGE", [this] { makePackage(); });
    on("MARKETPLACE", [this] { openMarketplace(); });
    on("UCS", tool(ActiveDrawTool::Ucs));
    on("UCSORIGIN", tool(ActiveDrawTool::UcsOrigin));
    on("UCSOBJECT", tool(ActiveDrawTool::UcsObject));
    on("UCSROTATE", tool(ActiveDrawTool::UcsRotate));
    on("UCSAXISX", tool(ActiveDrawTool::UcsAxisX));
    on("UCSAXISY", tool(ActiveDrawTool::UcsAxisY));
    on("UCSVIEW", tool(ActiveDrawTool::UcsView));
    on("UCSSAVE", [this] { saveUcs(); });
    on("PLAN", [this] { showPlan(document_.ucs().angle); });
    on("PLANWORLD", [this] { showPlan({}); });
    on("UCSMAN", [this] { openNamedUcs(); });
    on("UCSPREVIOUS", tool(ActiveDrawTool::UcsPrevious));
    on("UCSWORLD", tool(ActiveDrawTool::UcsWorld));
    on("UNITS", [this] { openUnitsDialog(); });
    on("DWGPROPS", [this] { openProjectDialog(); });
    on("LINETYPE", [this] { openLinetypeDialog(false); });
    on("LTSCALE", [this] { openLinetypeDialog(true); });
    on("LWEIGHT", [this] {
        if (lineweightButton_) {
            lineweightButton_->toggle();
            appendHistory(lineweightButton_->isChecked() ? tl("LWEIGHT Lineweights: SHOWN")
                                                         : tl("LWEIGHT Lineweights: HIDDEN"));
        }
    });
    on("QSELECT", [this] { openQuickSelect(); });
    on("QUICKPROPERTIES", [this] {
        const bool next = !canvasWidget_->areQuickPropertiesShown();
        canvasWidget_->setQuickPropertiesShown(next);
        appendHistory(next ? tl("Quick properties: ON") : tl("Quick properties: OFF"));
    });
    on("FILTER", [this] { openObjectFilter(); });

    on("UNDO", [this] {
        if (isScriptShown() && editorRun_.isEmpty()) { // not in a drawing that is out of sight
            scriptEditor_->undo();
            return;
        }
        canvasWidget_->leaveSheetView();
        if (!undoStack_.canUndo()) {
            appendHistory(tl("There is nothing to undo."));
            return;
        }
        const QString desc = QString::fromUtf8(undoStack_.undoDescription());
        undoStack_.undo(document_);
        appendHistory(tl("Undone: %1").arg(desc.isEmpty() ? tl("operation") : tl(desc)));
    });
    on("REDO", [this] {
        if (isScriptShown() && editorRun_.isEmpty()) {
            scriptEditor_->redo();
            return;
        }
        if (!undoStack_.canRedo()) {
            appendHistory(tl("There is nothing to redo."));
            return;
        }
        const QString desc = QString::fromUtf8(undoStack_.redoDescription());
        undoStack_.redo(document_);
        appendHistory(tl("Redone: %1").arg(desc.isEmpty() ? tl("operation") : tl(desc)));
    });
    on("ERASE", [this] {
        if (canvasWidget_) {
            canvasWidget_->eraseSelection();
        }
    });
    on("EXPLODE", [this] {
        if (canvasWidget_) {
            canvasWidget_->explodeSelection();
        }
    });
    on("SELECTALL", [this] {
        if (canvasWidget_) {
            canvasWidget_->selectAll();
        }
    });
    on("GRID", [this] {
        if (canvasWidget_) {
            const bool next = !canvasWidget_->isGridVisible();
            canvasWidget_->setGridVisible(next);
            appendHistory(next ? tl("Grid: ON") : tl("Grid: OFF"));
        }
    });
    on("SNAP", [this] {
        const bool next = !canvasWidget_->isGridSnapEnabled();
        canvasWidget_->setGridSnapEnabled(next);
        appendHistory(next ? tl("Snap to grid: ON") : tl("Snap to grid: OFF"));
    });
    registerViewCommands();
    registerInsertCommands();
    registerFormatCommands();
    registerModifyCommands();
    registerToolsCommands();
}

} // namespace pongocad::ui

// --- PROPERTIES / QSELECT (stage 6) -------------------------------------

namespace pongocad::ui {

void MainWindow::setupPropertiesPanel() {
    propertiesPanel_ = new PropertiesPanel{this};
    addDockWidget(Qt::RightDockWidgetArea, propertiesPanel_);
    propertiesPanel_->hide();
    propertiesPanel_->setEditCallback([this](const auto& key, const auto& value) { changeProperty(key, value); });
    setupQuickProperties();
    setupSuggestions();
    followNotes();
    connect(propertiesPanel_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) {
            refreshPropertiesPanel();
        }
    });
    if (canvasWidget_) {
        connect(canvasWidget_, &CanvasWidget::selectionChanged, this, [this] {
            refreshPropertiesPanel();
            layerCombo_->setFrozenInView(layersFrozenInView());
        });
        connect(canvasWidget_, &CanvasWidget::toolEnded, this, [this](tools::ToolKind kind) {
            toolCommand_.clear();
            if (kind == tools::ToolKind::List) {
                showListing(QString::fromStdString(canvasWidget_->toolSettings().listing));
                return;
            }
            blockPickEnded(kind);
            arrayPickEnded(kind);
            referencePickEnded(kind);
            imagePickEnded(kind);
            fieldPickEnded(kind);
            selectionPicked(kind);
            pointPicked(kind);
            if (kind != tools::ToolKind::PickDirection || !unitsDraft_) {
                return;
            }
            auto draft = *std::exchange(unitsDraft_, std::nullopt);
            if (const auto direction = canvasWidget_->toolSettings().pickedDirection) {
                draft.zeroDirection = *direction * 180.0 / core::geometry::kPi;
            }
            // Not from within the click that ended the tool.
            QMetaObject::invokeMethod(this, [this, draft] { openUnitsDialog(draft); }, Qt::QueuedConnection);
        });
    }
}

void MainWindow::changeProperty(const std::string& key, const tools::PropertyValue& value) {
    if (const auto* set = std::get_if<std::string>(&value); set != nullptr && set->empty() && key == tools::kAddDataSetKey) {
        // Not from within the signal of the list, which goes away.
        QMetaObject::invokeMethod(this, [this] { openDataSets(); refreshPropertiesPanel(); }, Qt::QueuedConnection);
        return;
    }
    auto command = tools::makePropertyChange(document_, canvasWidget_->selectedEntityIds(), key, value);
    if (!command) {
        // Invalid value (e.g. negative radius): show the real values again.
        appendHistory(tl("PROPERTIES Invalid value: nothing was changed."));
        refreshPropertiesPanel();
        return;
    }
    undoStack_.executeAndPush(std::move(command), document_);
}

void MainWindow::setupQuickProperties() {
    quickProperties_ = new QuickPropertiesPanel{canvasWidget_};
    quickProperties_->setEditCallback([this](const auto& key, const auto& value) { changeProperty(key, value); });
    connect(quickProperties_, &QuickPropertiesPanel::closed, this, [this] { quickPropertiesClosed_ = true; });
    connect(canvasWidget_, &CanvasWidget::selectionChanged, this, [this] { quickPropertiesClosed_ = false; });
    connect(canvasWidget_, &CanvasWidget::preferencesChanged, this, [this] { refreshPropertiesPanel(); });
    // Commands begin in many ways, but all of them show on the canvas.
    connect(canvasWidget_, &CanvasWidget::repainted, this, [this] {
        if (wantsQuickProperties() == quickProperties_->isHidden()) {
            refreshPropertiesPanel();
        }
    });
}

void MainWindow::setupSuggestions() {
    suggestions_ = new SuggestionBar{canvasWidget_};
    connect(suggestions_, &SuggestionBar::chosen, this, &MainWindow::recordCommand);
    connect(suggestions_, &SuggestionBar::unwanted, this, [this] {
        auto preferences = canvasWidget_->preferences();
        preferences.suggestions = false;
        canvasWidget_->setPreferences(preferences);
        appendHistory(tl("The suggested commands are switched off. They can be switched on in the settings, on the page Appearance."));
    });
    connect(canvasWidget_, &CanvasWidget::selectionChanged, this, [this] { suggestedFor_ = {}; });
    connect(canvasWidget_, &CanvasWidget::repainted, this, &MainWindow::refreshSuggestions);
}

void MainWindow::refreshSuggestions() {
    const auto selected = canvasWidget_->selectedEntityIds();
    const auto area = canvasWidget_->preferences().suggestions && !selected.empty() && canvasWidget_->isResting() ? canvasWidget_->selectedArea() : QRect{};
    // What is outside the view was brought to its edge.
    const bool isSeen = !area.isNull() && area.right() > 0 && area.bottom() > 0 && area.left() < canvasWidget_->width() && area.top() < canvasWidget_->height();
    if (!isSeen) {
        suggestions_->hide();
        return;
    }
    const std::pair now{area, document_.revision()};
    if (now == suggestedFor_ && !suggestions_->isHidden()) {
        return;
    }
    suggestedFor_ = now;
    const auto commands = tools::suggestedCommands(document_, selected);
    suggestions_->setCommands(commands);
    if (commands.empty()) {
        suggestions_->hide();
    } else {
        suggestions_->showBy(area);
    }
}

bool MainWindow::wantsQuickProperties() const {
    return canvasWidget_->areQuickPropertiesShown() && !quickPropertiesClosed_ && !canvasWidget_->selectedEntityIds().empty()
        && canvasWidget_->activeDrawTool() == ActiveDrawTool::None && !canvasWidget_->isEditingText();
}

void MainWindow::refreshQuickProperties() {
    if (!wantsQuickProperties()) {
        quickProperties_->hide();
        return;
    }
    quickProperties_->showSheet(document_, tools::mostUsed(tools::describeSelection(document_, canvasWidget_->selectedEntityIds(), false)));
    quickProperties_->showBeside(canvasWidget_->selectedArea());
}

void MainWindow::togglePropertiesPanel() {
    if (!propertiesPanel_) {
        return;
    }
    if (propertiesPanel_->isHidden() || isBehindTab(propertiesPanel_)) {
        showPanel(*propertiesPanel_);
    } else {
        propertiesPanel_->hide();
    }
}

void MainWindow::refreshPropertiesPanel() {
    if (!propertiesPanel_ || propertiesRefreshQueued_) {
        return;
    }
    propertiesRefreshQueued_ = true;
    QMetaObject::invokeMethod(this, [this] {
        propertiesRefreshQueued_ = false;
        refreshQuickProperties();
        if (!propertiesPanel_ || !propertiesPanel_->isVisible() || !canvasWidget_) {
            return;
        }
        const auto selection = canvasWidget_->selectedEntityIds();
        auto sheet = tools::describeSelection(document_, selection);
        std::ranges::move(tools::dataSetRows(document_, selection), std::back_inserter(sheet.rows));
        propertiesPanel_->showSheet(document_, sheet);
    }, Qt::QueuedConnection);
}

void MainWindow::openLayerStates() {
    if (blockEdit_) {
        appendHistory(tl("LAYERSTATE Close the block editor first: layer states belong to the whole drawing."));
        return;
    }
    LayerStateDialog dialog{document_, this};
    dialog.exec();
    auto change = std::make_unique<core::commands::CompositeCommand>("LAYERSTATE");
    if (dialog.states() != document_.layerStates()) {
        change->add(std::make_unique<core::commands::SetLayerStatesCommand>(dialog.states()));
    }
    if (const auto& state = dialog.toRestore()) {
        const auto active = document_.activeLayerId();
        auto table = core::model::layersOfState(document_, *state, dialog.parts());
        if (table.active != active || table.layers != document_.layers()) {
            change->add(std::make_unique<core::commands::SetLayersCommand>(
                document_.layers(), active, std::move(table.layers), table.active, "LAYERSTATE"
            ));
        }
        appendHistory(tl("LAYERSTATE State “%1” restored.").arg(QString::fromStdString(state->name)));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openLayerWalk() {
    if (!canvasWidget_) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    canvasWidget_->clearSelection();
    LayerWalkDialog dialog{document_, [this](const auto& layers) { canvasWidget_->walkLayers(layers); }, this};
    // Beside the drawing rather than over its middle.
    const auto corner = canvasWidget_->mapToGlobal(QPoint{16, 40});
    dialog.move(corner);
    dialog.exec();
    canvasWidget_->walkLayers(std::nullopt);
    if (dialog.restores()) {
        return;
    }
    const auto shown = dialog.selected();
    auto layers = document_.layers();
    const auto active = document_.activeLayerId();
    for (auto& layer : layers) {
        layer.visible = std::ranges::contains(shown, layer.id);
        layer.frozen = layer.frozen && !layer.visible;
    }
    if (layers != document_.layers()) {
        undoStack_.executeAndPush(
            std::make_unique<core::commands::SetLayersCommand>(
                document_.layers(), active, std::move(layers), active, "LAYWALK"
            ),
            document_
        );
    }
}

void MainWindow::openQuickSelect() {
    if (!canvasWidget_) {
        return;
    }
    const auto current = canvasWidget_->selectedEntityIds();
    const std::vector<core::model::EntityId> before(current.begin(), current.end());
    QuickSelectDialog dialog{document_, !before.empty(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto found = tools::quickSelect(document_, dialog.query(), before);
    canvasWidget_->setSelection(found);
    appendHistory(tl("QSELECT Objects selected: %1").arg(found.size()));
}

void MainWindow::openGroups() {
    GroupsDialog dialog{document_, GroupsDialog::Use::Edit, this};
    dialog.exec();
    if (auto command = core::commands::changeGroups(document_, dialog.changes())) {
        undoStack_.executeAndPush(std::move(command), document_);
        canvasWidget_->syncWithDocument();
    }
    if (!dialog.chosen().empty()) {
        canvasWidget_->clearSelection();
        if (!canvasWidget_->selectToo(dialog.chosen())) {
            appendHistory(tl("CLASSICGROUP The objects of this group cannot be selected."));
        }
    }
}

void MainWindow::chooseGroup() {
    const auto groups = core::model::groupsOf(document_);
    const bool any = std::ranges::any_of(groups, [this](const auto& group) {
        return document_.findEntity(group.objects.front())->space == document_.currentSpace();
    });
    if (!any) {
        appendHistory(tl("CLASSICGROUP There are no groups to choose from."));
        return;
    }
    GroupsDialog dialog{document_, GroupsDialog::Use::ChooseOnly, this};
    if (dialog.exec() == QDialog::Accepted && !canvasWidget_->selectToo(dialog.chosen())) {
        appendHistory(tl("CLASSICGROUP The objects of this group cannot be selected."));
    }
}

void MainWindow::openObjectFilter() {
    const auto current = canvasWidget_->selectedEntityIds();
    FilterDialog dialog{document_, {current.begin(), current.end()}, this};
    if (dialog.exec() == QDialog::Accepted) {
        const auto found = dialog.found();
        canvasWidget_->setSelection(found);
        appendHistory(tl("FILTER Objects selected: %1").arg(found.size()));
    }
}

} // namespace pongocad::ui
