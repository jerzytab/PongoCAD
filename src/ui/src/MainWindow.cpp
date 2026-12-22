#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/AboutDialog.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/LayerCombo.hpp>
#include <microcad/ui/LayerManagerDialog.hpp>
#include <microcad/ui/LayerStateDialog.hpp>
#include <microcad/ui/LayerWalkDialog.hpp>
#include <microcad/ui/DimensionStyleDialog.hpp>
#include <microcad/ui/GradientDialog.hpp>
#include <microcad/ui/HatchDialog.hpp>
#include <microcad/ui/InsertBlockDialog.hpp>
#include <microcad/ui/LinetypeDialog.hpp>
#include <microcad/ui/UnitsDialog.hpp>
#include <microcad/ui/PropertiesPanel.hpp>
#include <microcad/ui/QuickSelectDialog.hpp>
#include <microcad/ui/TableDialog.hpp>
#include <microcad/ui/TableStyleDialog.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/QuickSelect.hpp>
#include <microcad/ui/TextStyleDialog.hpp>
#include <microcad/ui/Theme.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <QColorDialog>
#include <QPlainTextEdit>
#include <QGuiApplication>
#include <QDialogButtonBox>
#include <QClipboard>
#include <QAbstractButton>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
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

#include "LineStyleWidgets.hpp"
#include "MainWindowShared.hpp"

namespace microcad::ui {

namespace {

// Colour combo: index 0 = ByLayer, 1 = ByBlock, then the seven AutoCAD
// index colours in combo order.
constexpr std::array<core::model::ColorRgb, 7> kIndexColors{{
    {255, 70, 70},   // 1 Czerwony
    {255, 220, 50},  // 2 Żółty
    {70, 225, 95},   // 3 Zielony
    {0, 220, 255},   // 4 Cyjan
    {75, 145, 255},  // 5 Niebieski
    {235, 85, 235},  // 6 Magenta
    {235, 240, 246}, // 7 Biały
}};
constexpr int kFirstIndexColorItem = 2;

} // namespace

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


QString darkPopupMenuStyleSheet() {
    return QStringLiteral(R"(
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
    )");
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
    registerLayoutCommands();
    registerBlockCommands();

    setupTopToolbarsRow1();
    addToolBarBreak(Qt::TopToolBarArea);
    setupTopToolbarsRow2();
    setupLeftDrawToolbar();
    setupRightModifyToolbar();
    setupCentralWorkspace();
    setupCommandDock();
    setupPropertiesPanel();
    setupMenuBar();
    setupStatusBar();

    // Leader and plot styles come later.
    for (QComboBox* notYet : {mleaderStyleCombo_,
                              workspaceCombo_, plotStyleCombo_}) {
        if (notYet != nullptr) {
            notYet->setEnabled(false);
            notYet->setToolTip(comingSoonToolTip(notYet->currentText()));
        }
    }
    switchToDrawingTab(0);

    undoStack_.setChangeListener([this] { onDocumentChanged(); });
    refreshLayerControls();
    refreshColorControl();
    refreshLineControls();
    refreshTextStyles();
    refreshDimensionStyles();
    refreshTableStyles();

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
    if (canvasWidget_) {
        canvasWidget_->syncWithDocument();
    }
    refreshLayoutTabs();
    onCursorWorldPositionChanged(cursorWorld_.x, cursorWorld_.y); // perhaps in other units
}

void MainWindow::restorePreviousLayers() {
    auto before = layerHistory_.takePrevious(document_);
    if (!before) {
        appendHistory(QStringLiteral("WARSTWAPOPRZ Nie ma wcześniejszego stanu warstw."));
        return;
    }
    undoStack_.executeAndPush(
        std::make_unique<core::commands::SetLayersCommand>(
            document_.layers(), document_.activeLayerId(), std::move(before->layers), before->active, "WARSTWAPOPRZ"
        ),
        document_
    );
    appendHistory(QStringLiteral("WARSTWAPOPRZ Przywrócono poprzedni stan warstw."));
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
    const auto id = canvasWidget_ != nullptr ? canvasWidget_->currentSheetView() : std::nullopt;
    const auto* entity = id ? document_.findEntity(*id) : nullptr;
    const auto* view = entity != nullptr ? std::get_if<core::model::SheetView>(&entity->geometry) : nullptr;
    return view != nullptr ? std::optional{view->frozenLayers} : std::nullopt;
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
    if (edited->frozenInView && edited->frozenInView != layersFrozenInView()) {
        const auto id = canvasWidget_->currentSheetView();
        const auto* before = id ? document_.findEntity(*id) : nullptr;
        if (before != nullptr) {
            auto after = *before;
            std::get<core::model::SheetView>(after.geometry).frozenLayers = std::move(*edited->frozenInView);
            change.add(std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::vector{*before}, std::vector{std::move(after)}, "Warstwy w rzutni"
            ));
        }
    }
}

void MainWindow::applyLayerListChanges() {
    auto change = std::make_unique<core::commands::CompositeCommand>("Zmiana warstw z listy");
    addLayerListChanges(*change);
    if (change->empty()) {
        return;
    }
    undoStack_.executeAndPush(std::move(change), document_);
    const auto active = document_.activeLayerId();
    if (const auto* layer = document_.findLayer(active); layer != nullptr && !layer->visible) {
        appendHistory(QStringLiteral("Bieżąca warstwa „%1” jest wyłączona: nowych obiektów nie będzie widać.")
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
        QStringLiteral("Kolor warstwy „%1”").arg(QString::fromStdString(layer->name))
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
        std::make_unique<core::commands::SetLayersCommand>(document_.layers(), active, std::move(layers), active, "Kolor warstwy"),
        document_
    );
}

void MainWindow::refreshColorControl() {
    if (!colorCombo_) {
        return;
    }
    const QSignalBlocker blocker{colorCombo_};
    colorCombo_->setCurrentIndex(colorComboIndexFor(document_.activeColor()));
}

void MainWindow::applyCurrentLayer(core::model::LayerId layerId) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Warstwa bieżąca");
    const auto isFrozen = [&](const auto& layers) {
        const auto it = std::ranges::find(layers, layerId, &core::model::Layer::id);
        return it != layers.end() && it->frozen;
    };
    const bool frozen = isFrozen(layerCombo_ != nullptr ? layerCombo_->layers() : document_.layers());
    if (frozen) {
        const auto* layer = document_.findLayer(layerId);
        appendHistory(QStringLiteral("Warstwa „%1” jest zamrożona, więc nie może być bieżąca.")
                          .arg(QString::fromStdString(layer != nullptr ? layer->name : std::string{})));
    }
    addLayerListChanges(*change);
    if (!change->empty() && canvasWidget_ && canvasWidget_->currentSheetView()) {
        // The view may change here and its layer below: one after the other.
        undoStack_.executeAndPush(std::exchange(change, std::make_unique<core::commands::CompositeCommand>("Warstwa bieżąca")), document_);
    }
    if (!frozen && layerId != document_.activeLayerId()) {
        change->add(std::make_unique<core::commands::SetActiveLayerCommand>(layerId));
    }
    if (!frozen && canvasWidget_ && !canvasWidget_->isInSheetView()) { // else only the view itself is selected
        change->add(canvasWidget_->makeSelectionLayerChange(layerId));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    } else {
        refreshLayerControls(); // back to the current one
    }
}

void MainWindow::applyCurrentColor(core::model::ColorRgb color) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Kolor bieżący");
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
    // Linetypes are only ever added; "JakWarstwa" is the one extra item. A
    // different document may also have the same number of other ones.
    const auto& linetypes = document_.linetypes();
    bool current = linetypeCombo_->count() == static_cast<int>(linetypes.size()) + 1;
    for (std::size_t i = 0; current && i < linetypes.size(); ++i) {
        current = linetypeCombo_->itemText(static_cast<int>(i) + 1) == QString::fromStdString(linetypes[i].name);
    }
    if (!current) {
        fillLinetypeCombo(linetypeCombo_, document_);
    }
    selectLinetype(linetypeCombo_, settings.linetype);
    selectLineweight(lineweightCombo_, settings.lineweight);
}

void MainWindow::applyCurrentLinetype(core::model::LinetypeId linetype) {
    auto change = std::make_unique<core::commands::CompositeCommand>("Rodzaj linii");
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
    auto change = std::make_unique<core::commands::CompositeCommand>("Szerokość linii");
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
        listingWindow_->setWindowTitle(QStringLiteral("Lista"));
        listingWindow_->resize(460, 520);
        auto* layout = new QVBoxLayout{listingWindow_};
        auto* edit = new QPlainTextEdit{listingWindow_};
        edit->setReadOnly(true);
        layout->addWidget(edit);
        auto* buttons = new QDialogButtonBox{listingWindow_};
        auto* copy = buttons->addButton(QStringLiteral("Kopiuj"), QDialogButtonBox::ActionRole);
        auto* close = buttons->addButton(QStringLiteral("Zamknij"), QDialogButtonBox::RejectRole);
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
        appendHistory(QStringLiteral("JEDN Najpierw zamknij edycję bloku: jednostki ma cały rysunek."));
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
    auto change = std::make_unique<core::commands::CompositeCommand>("Styl tekstu");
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
            std::make_unique<core::commands::SetTextStylesCommand>(dialog.styles(), "STYL", dialog.renames()), document_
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
    auto change = std::make_unique<core::commands::CompositeCommand>("Styl wymiaru");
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
            std::make_unique<core::commands::SetDimensionStylesCommand>(dialog.styles(), "STYLWYM", dialog.renames()), document_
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
    auto change = std::make_unique<core::commands::CompositeCommand>("Styl tabeli");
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
            std::make_unique<core::commands::SetTableStylesCommand>(dialog.styles(), "STYLTABELI", dialog.renames()), document_
        );
    }
}

void MainWindow::startHatching() {
    if (!canvasWidget_) {
        return;
    }
    HatchDialog dialog{canvasWidget_->toolSettings(), this, document_.units()};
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
    const bool any = std::ranges::any_of(document_.blocks(), [](const auto& b) { return !b->name.starts_with('*'); });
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
    TableDialog dialog{document_, std::move(table), TableDialog::Purpose::Place, this};
    if (dialog.exec() == QDialog::Accepted) {
        settings.table = std::make_shared<const core::geometry::Table>(dialog.table());
        canvasWidget_->startDrawTool(ActiveDrawTool::Table);
    }
}

void MainWindow::editTable(core::model::EntityId id) {
    const auto* entity = document_.findEntity(id);
    const auto* table = entity != nullptr ? std::get_if<core::geometry::Table>(&entity->geometry) : nullptr;
    if (table == nullptr) {
        return;
    }
    TableDialog dialog{document_, *table, TableDialog::Purpose::Edit, this};
    if (dialog.exec() != QDialog::Accepted || dialog.table() == *table) {
        return;
    }
    auto after = *entity;
    after.geometry = dialog.table();
    undoStack_.executeAndPush(
        std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{*entity}, std::vector{std::move(after)}, "TABEDYCJA"
        ),
        document_
    );
}

void MainWindow::editSelectedText() {
    if (canvasWidget_) {
        const std::vector<core::model::EntityId> selected{std::from_range, canvasWidget_->selectedEntityIds()};
        if (std::ranges::any_of(selected, [this](auto id) { return canvasWidget_->editText(id); })) {
            return;
        }
    }
    appendHistory(QStringLiteral("TEKSTEDYCJA Zaznacz tekst albo kliknij go dwukrotnie."));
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
    appendHistory(QStringLiteral("TABEDYCJA Zaznacz tabelę albo kliknij ją dwukrotnie."));
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event && event->type() == QEvent::KeyPress) {
        if (centralStack_ &&
            centralStack_->currentWidget() == drawingPageWidget_ &&
            canvasWidget_ &&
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
            if (qobject_cast<QLineEdit*>(focused) == nullptr && watched != canvasWidget_) {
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
        "<div style='max-width: 310px; color: #393b40;'>"
        "<div style='font-weight: bold; font-size: 12px; color: #1e1f22; margin-bottom: 6px;'>%1</div>"
        "<div style='font-size: 12px; margin-bottom: 8px;'>%2</div>"
    ).arg(title.toHtmlEscaped(), summary.toHtmlEscaped());

    if (!details.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 11px; color: #43454a; line-height: 1.35;'>%1</div>"
        ).arg(details.toHtmlEscaped());
    }
    if (!commandName.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 10px; color: #6f737a; margin-top: 6px;'>Polecenie: <b>%1</b></div>"
        ).arg(commandName.toHtmlEscaped());
    }
    html += QStringLiteral("</div>");
    return html;
}

void MainWindow::recordCommand(const QString& commandName) {
    if (commandName.isEmpty()) {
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
    onCommandSubmitted(commandName);
}

void MainWindow::switchToStartTab() {
    if (!centralStack_ || !startPageWidget_) {
        return;
    }
    refreshStartPage();
    centralStack_->setCurrentWidget(startPageWidget_);

    const QString activeTabStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #2b2d30;"
        "  color: #dfe1e5;"
        "  font-weight: normal;"
        "  border: none; border-bottom: 2px solid #3574f0;"
        "  padding: 0 12px;"
        "  font-size: 12px;"
        "}"
    );
    const QString inactiveTabStyle = QStringLiteral(
        "QToolButton { background-color: #2b2d30; color: #9da0a8; border: none; padding: 0 10px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #393b40; }"
    );

    if (startTabBtn_) {
        startTabBtn_->setStyleSheet(activeTabStyle);
    }
    for (QToolButton* btn : docTabButtons_) {
        if (btn) {
            btn->setStyleSheet(inactiveTabStyle);
        }
    }

    // On Start ("Początek") tab, only Plik, Okno, Pomoc menus are visible (1:1 as in Screenshot!)
    for (QAction* act : drawingOnlyMenuActions_) {
        if (act) {
            act->setVisible(false);
        }
    }
    for (QToolBar* tb : {
        standardToolbar_, stylesToolbar_, workspacesToolbar_,
        drawOrderToolbar_, layersToolbar_, propertiesToolbar_,
        drawToolbar_, modifyToolbar_
    }) {
        if (tb) {
            tb->setVisible(false);
        }
    }
    if (commandDock_) {
        commandDock_->setVisible(false);
    }
    if (statusBar()) {
        statusBar()->setVisible(false);
    }
}

void MainWindow::switchToDrawingTab(int docIndex) {
    if (!centralStack_ || !drawingPageWidget_) {
        return;
    }
    if (docIndex >= 0 && docIndex < static_cast<int>(docTabButtons_.size())) {
        activeDocTabIndex_ = docIndex;
    }
    centralStack_->setCurrentWidget(drawingPageWidget_);

    const QString activeTabStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #2b2d30;"
        "  color: #dfe1e5;"
        "  font-weight: normal;"
        "  border: none; border-bottom: 2px solid #3574f0;"
        "  padding: 0 10px;"
        "  font-size: 12px;"
        "}"
    );
    const QString inactiveTabStyle = QStringLiteral(
        "QToolButton { background-color: #2b2d30; color: #9da0a8; border: none; padding: 0 10px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #393b40; }"
    );

    if (startTabBtn_) {
        startTabBtn_->setStyleSheet(inactiveTabStyle);
    }
    for (std::size_t i = 0; i < docTabButtons_.size(); ++i) {
        if (docTabButtons_[i]) {
            docTabButtons_[i]->setStyleSheet(
                static_cast<int>(i) == activeDocTabIndex_ ? activeTabStyle : inactiveTabStyle
            );
        }
    }

    for (QAction* act : drawingOnlyMenuActions_) {
        if (act) {
            act->setVisible(true);
        }
    }
    for (QToolBar* tb : {
        standardToolbar_, stylesToolbar_, workspacesToolbar_,
        drawOrderToolbar_, layersToolbar_, propertiesToolbar_,
        drawToolbar_, modifyToolbar_
    }) {
        if (tb) {
            tb->setVisible(true);
        }
    }
    if (commandDock_) {
        commandDock_->setVisible(true);
    }
    if (statusBar()) {
        statusBar()->setVisible(true);
    }

    updateDocumentTitle();
}

void MainWindow::setupCentralWorkspace() {
    auto* wrapper = new QWidget{this};
    auto* vLayout = new QVBoxLayout{wrapper};
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    auto* docTabsBar = new QWidget{wrapper};
    docTabsBar->setFixedHeight(26);
    docTabsBar->setStyleSheet(QStringLiteral(
        "background-color: #1e1f22; border-bottom: 1px solid #393b40;"
    ));
    auto* tabsLayout = new QHBoxLayout{docTabsBar};
    tabsLayout->setContentsMargins(6, 0, 6, 0);
    tabsLayout->setSpacing(2);

    auto* menuBtn = new QToolButton{docTabsBar};
    menuBtn->setText(QStringLiteral("☰"));
    menuBtn->setStyleSheet(QStringLiteral("color: #b4b8bf; border: none; padding: 2px 6px;"));
    connect(menuBtn, &QToolButton::clicked, this, [this, menuBtn]() {
        QMenu m{this};
        m.setStyleSheet(darkPopupMenuStyleSheet());
        auto* aStart = m.addAction(QStringLiteral("Początek"));
        connect(aStart, &QAction::triggered, this, &MainWindow::switchToStartTab);
        m.addSeparator();
        for (int i = 0; i < docTabNames_.size(); ++i) {
            auto* aDoc = m.addAction(docTabNames_[i]);
            connect(aDoc, &QAction::triggered, this, [this, i]() {
                switchToDrawingTab(i);
            });
        }
        m.exec(menuBtn->mapToGlobal(QPoint{0, menuBtn->height()}));
    });
    tabsLayout->addWidget(menuBtn);

    startTabBtn_ = new QToolButton{docTabsBar};
    startTabBtn_->setText(QStringLiteral("  Początek  "));
    startTabBtn_->setFixedHeight(24);
    startTabBtn_->setCursor(Qt::PointingHandCursor);
    connect(startTabBtn_, &QToolButton::clicked, this, &MainWindow::switchToStartTab);
    tabsLayout->addWidget(startTabBtn_);

    docTabButtons_.clear();
    for (int i = 0; i < docTabNames_.size(); ++i) {
        auto* tabBtn = new QToolButton{docTabsBar};
        tabBtn->setText(QStringLiteral("  %1  ").arg(docTabNames_[i]));
        tabBtn->setFixedHeight(24);
        tabBtn->setCursor(Qt::PointingHandCursor);
        connect(tabBtn, &QToolButton::clicked, this, [this, i]() { switchToDrawingTab(i); });
        docTabButtons_.push_back(tabBtn);
        tabsLayout->addWidget(tabBtn);
    }

    auto* newDocPlus = new QToolButton{docTabsBar};
    newDocPlus->setText(QStringLiteral("+"));
    newDocPlus->setCursor(Qt::PointingHandCursor);
    newDocPlus->setToolTip(formatRichToolTip(
        QStringLiteral("Nowy rysunek"),
        QStringLiteral("Otwiera nową kartę rysunku 2D"),
        QStringLiteral("Tworzy nową zakładkę dokumentu na podstawie domyślnego szablonu.")
    ));
    newDocPlus->setFixedSize(22, 22);
    newDocPlus->setStyleSheet(QStringLiteral("color: #ced0d6; font-size: 14px; border: none;"));
    connect(newDocPlus, &QToolButton::clicked, this, [this]() { recordCommand(QStringLiteral("NOWY")); });
    tabsLayout->addWidget(newDocPlus);
    tabsLayout->addStretch();

    centralStack_ = new QStackedWidget{wrapper};
    startPageWidget_ = createStartPageWidget(centralStack_);

    drawingPageWidget_ = new QWidget{centralStack_};
    auto* grid = new QGridLayout{drawingPageWidget_};
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);

    canvasWidget_ = new CanvasWidget{drawingPageWidget_};
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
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
    connect(
        canvasWidget_,
        &CanvasWidget::dynamicCommandSubmitted,
        this,
        [this](const QString& cmd) {
            if (commandDock_ && !cmd.isEmpty()) {
                commandDock_->clearPrompt();
                commandDock_->appendHistory(QStringLiteral("Polecenie: %1").arg(cmd));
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
    cornerBox->setStyleSheet(QStringLiteral("background-color: #2b2d30;"));

    grid->addWidget(createBlockEditBar(drawingPageWidget_), 0, 0, 1, 2);
    grid->addWidget(canvasWidget_, 1, 0);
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
    switchToDrawingTab(0);
}

void MainWindow::setupCommandDock() {
    commandDock_ = new CommandLineDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, commandDock_);
    connect(commandDock_, &CommandLineDock::commandSubmitted, this, [this](const QString& text) {
        // Coordinates, options and text belong to the running command.
        if (canvasWidget_ == nullptr || !canvasWidget_->submitToolInput(text)) {
            if (!text.isEmpty()) {
                commandDock_->clearPrompt();
                commandDock_->appendHistory(QStringLiteral("Polecenie: %1").arg(text));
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
        coordsLabel_->setText(QStringLiteral("%1, %2, %3").arg(shown(worldX), shown(worldY), shown(0.0)));
    }
}

void MainWindow::onCommandSubmitted(const QString& commandText) {
    if (canvasWidget_) {
        canvasWidget_->finishTextEditing();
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
        lastCommand_ = upper;
        recentCommands_.removeAll(upper);
        recentCommands_.prepend(upper);
    }

    const auto* info = tools::findCommand(tools::standardCommands(), upper.toStdString());
    if (info != nullptr) {
        const auto handler = commandHandlers_.find(std::string{info->name});
        if (handler != commandHandlers_.end()) {
            if (commandDock_) {
                commandDock_->setCommand(QString::fromUtf8(info->name.data(), static_cast<qsizetype>(info->name.size())));
            }
            handler->second();
            return;
        }
    }
    if (info == nullptr) {
        appendHistory(QStringLiteral("Nieznane polecenie „%1”. Wpisz nazwę polecenia, np. LINIA lub L.").arg(upper));
    } else {
        appendHistory(QStringLiteral("%1: tego polecenia nie ma jeszcze w MicroCAD (wkrótce).")
                          .arg(QString::fromUtf8(info->name.data(), static_cast<qsizetype>(info->name.size()))));
    }
}

bool MainWindow::isCommandAvailable(const QString& commandName) const {
    const auto* info = tools::findCommand(tools::standardCommands(), commandName.trimmed().toUpper().toStdString());
    return info != nullptr && commandHandlers_.contains(std::string{info->name});
}

QString MainWindow::comingSoonToolTip(const QString& title) {
    return formatRichToolTip(
        title.isEmpty() ? QStringLiteral("Wkrótce") : title,
        QStringLiteral("Wkrótce w MicroCAD"),
        QStringLiteral("Ta funkcja nie jest jeszcze dostępna.")
    );
}

namespace {

/// Menu text without the "&" mnemonic marker and the "..." suffix.
QString plainTitle(QString text) {
    text.remove(QLatin1Char('&'));
    if (text.endsWith(QStringLiteral("..."))) {
        text.chop(3);
    }
    return text.trimmed();
}

} // namespace

void MainWindow::bindCommand(QAction* action, const QString& commandName) {
    action->setProperty("mcadCommand", commandName);
    if (!isCommandAvailable(commandName)) {
        action->setEnabled(false);
        action->setToolTip(comingSoonToolTip(plainTitle(action->text())));
        action->setStatusTip(QStringLiteral("Wkrótce w MicroCAD"));
        if (auto* menu = qobject_cast<QMenu*>(action->parent())) {
            menu->setToolTipsVisible(true);
        }
        return;
    }
    connect(action, &QAction::triggered, this, [this, commandName] { recordCommand(commandName); });
}

void MainWindow::bindCommand(QAbstractButton* button, const QString& commandName) {
    button->setProperty("mcadCommand", commandName);
    if (!isCommandAvailable(commandName)) {
        button->setEnabled(false);
        button->setToolTip(comingSoonToolTip(plainTitle(button->text())));
        return;
    }
    connect(button, &QAbstractButton::clicked, this, [this, commandName] { recordCommand(commandName); });
}

void MainWindow::openLayerManager() {
    LayerManagerDialog dialog{
        document_,
        [this](const std::vector<core::model::Layer>& layers, core::model::LayerId active) {
            undoStack_.executeAndPush(
                std::make_unique<core::commands::SetLayersCommand>(
                    document_.layers(),
                    document_.activeLayerId(),
                    layers,
                    active
                ),
                document_
            );
        },
        this,
    };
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

    on("LINIA", tool(ActiveDrawTool::Line, QStringLiteral("LINIA Określ pierwszy punkt:")));
    on("OKRĄG", tool(ActiveDrawTool::Circle, QStringLiteral("OKRĄG Określ środek okręgu:")));
    on("PLINIA", tool(ActiveDrawTool::Polyline, QStringLiteral("PLINIA Określ punkt początkowy:")));
    on("PROSTA", tool(ActiveDrawTool::ConstructionLine));
    on("PÓŁPROSTA", tool(ActiveDrawTool::Ray));
    on("WIELOBOK", tool(ActiveDrawTool::Polygon, QStringLiteral("WIELOBOK Określ środek wieloboku:")));
    on("PROSTOKĄT", tool(ActiveDrawTool::Rectangle, QStringLiteral("PROSTOKĄT Określ pierwszy narożnik:")));
    on("ŁUK", tool(ActiveDrawTool::Arc, QStringLiteral("ŁUK Określ punkt początkowy łuku:")));
    on("PUNKT", tool(ActiveDrawTool::Point));
    on("PUNKTYWIELE", tool(ActiveDrawTool::PointMultiple));
    on("ELIPSA", tool(ActiveDrawTool::Ellipse));
    on("ELIPSAŚRODEK", tool(ActiveDrawTool::EllipseCenter));
    on("ŁUKELIPT", tool(ActiveDrawTool::EllipseArc));
    on("SPLAJN", tool(ActiveDrawTool::Spline));
    on("CHMURKA", tool(ActiveDrawTool::RevisionCloud));
    on("TEKST", tool(ActiveDrawTool::TextSingle));
    on("WTEKST", tool(ActiveDrawTool::TextMultiline));
    on("DEFATR", tool(ActiveDrawTool::DefineAttribute));
    on("KRESKOWANIE", [this] { startHatching(); });
    on("GRADIENT", [this] { startGradient(); });
    on("OBWIEDNIA", tool(ActiveDrawTool::Boundary));
    on("PODZIEL", tool(ActiveDrawTool::Divide));
    on("ZMIERZ", tool(ActiveDrawTool::Measure));
    on("ZMIERZGEOM", tool(ActiveDrawTool::MeasureGeometry));
    on("ODLEG", tool(ActiveDrawTool::Distance));
    on("POLE", tool(ActiveDrawTool::Area));
    on("ZMIERZPROMIEŃ", tool(ActiveDrawTool::MeasureRadius));
    on("ZMIERZKĄT", tool(ActiveDrawTool::MeasureAngle));
    on("ID", tool(ActiveDrawTool::PointCoordinates));
    on("LISTA", tool(ActiveDrawTool::List));
    on("PORZĄDEKRYS", tool(ActiveDrawTool::DrawOrder));
    on("NAWIERZCH", tool(ActiveDrawTool::BringToFront));
    on("NASPÓD", tool(ActiveDrawTool::SendToBack));
    on("NADOBIEKT", tool(ActiveDrawTool::BringAbove));
    on("PODOBIEKT", tool(ActiveDrawTool::SendBelow));
    on("REGION", tool(ActiveDrawTool::MakeRegion));
    on("SUMA", tool(ActiveDrawTool::UniteRegions));
    on("RÓŻNICA", tool(ActiveDrawTool::SubtractRegions));
    on("ILOCZYN", tool(ActiveDrawTool::IntersectRegions));
    on("BLOK", tool(ActiveDrawTool::MakeBlock));
    on("WSTAW", [this] { startInsertingBlock(); });
    on("TABELA", [this] { startInsertingTable(); });
    on("TABEDYCJA", [this] { editSelectedTable(); });
    on("TEKSTEDYCJA", [this] { editSelectedText(); });
    on("RZUTNIA", tool(ActiveDrawTool::SheetView));
    on("WYMIAR", tool(ActiveDrawTool::Dimension));
    on("WYMLINIOWY", tool(ActiveDrawTool::DimLinear));
    on("WYMNORMALNY", tool(ActiveDrawTool::DimAligned));
    on("WYMPROMIEŃ", tool(ActiveDrawTool::DimRadius));
    on("WYMŚREDNICA", tool(ActiveDrawTool::DimDiameter));
    on("WYMKĄT", tool(ActiveDrawTool::DimAngular));
    on("WLODN", tool(ActiveDrawTool::Leader));
    on("WYMBAZA", tool(ActiveDrawTool::DimBaseline));
    on("WYMSZEREG", tool(ActiveDrawTool::DimContinue));
    on("O_PROGRAMIE", [this] { AboutDialog{this}.exec(); });
    on("STYL", [this] { openTextStyleDialog(); });
    on("STYLTABELI", [this] { openTableStyleDialog(); });
    on("STYLWYM", [this] { openDimensionStyleDialog(); });
    on("PRZESUŃ", tool(ActiveDrawTool::Move));
    on("KOPIUJ", tool(ActiveDrawTool::Copy));
    on("OBRÓĆ", tool(ActiveDrawTool::Rotate));
    on("SKALA", tool(ActiveDrawTool::Scale));
    on("ODSUNIĘCIE", tool(ActiveDrawTool::Offset));
    on("LUSTRO", tool(ActiveDrawTool::Mirror));
    on("PRZETNIJ", tool(ActiveDrawTool::Trim));
    on("WYDŁUŻ", tool(ActiveDrawTool::Extend));
    on("ZAOKRĄGL", tool(ActiveDrawTool::Fillet));
    on("FAZUJ", tool(ActiveDrawTool::Chamfer));
    on("PRZERWIJ", tool(ActiveDrawTool::Break));
    on("PRZERWIJPUNKT", tool(ActiveDrawTool::BreakAtPoint));
    on("POŁĄCZ", tool(ActiveDrawTool::Join));
    on("ROZCIĄGNIJ", tool(ActiveDrawTool::Stretch));
    on("DOPASUJ", tool(ActiveDrawTool::MatchProperties));
    on("SZYK", tool(ActiveDrawTool::Array));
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
    on("KOPIUJSCHOWEK", clip(ActiveDrawTool::CopyClip));
    on("WYTNIJ", clip(ActiveDrawTool::CutClip));
    on("KOPIUJBAZ", clip(ActiveDrawTool::CopyBase));
    on("WKLEJ", paste(CanvasWidget::PasteMode::AtPoint));
    on("WKLEJBLOK", paste(CanvasWidget::PasteMode::AsBlock));
    on("WKLEJORYG", paste(CanvasWidget::PasteMode::InPlace));

    on("PAN", [this] { appendHistory(QStringLiteral("PAN Naciśnij i przeciągnij środkowym przyciskiem myszy (scrollem), aby przesunąć widok.")); });
    on("WARSTWA", [this] { openLayerManager(); });
    on("WARSTWAPOPRZ", [this] { restorePreviousLayers(); });
    on("WARSTWABIEŻ", tool(ActiveDrawTool::LayerMakeCurrent));
    on("WYŁĄCZWARSTWĘ", tool(ActiveDrawTool::LayerOff));
    on("WŁĄCZWSZYSTKIE", tool(ActiveDrawTool::LayersOn));
    on("ZAMROŹWARSTWĘ", tool(ActiveDrawTool::LayerFreeze));
    on("ROZMROŹWSZYSTKIE", tool(ActiveDrawTool::LayersThaw));
    on("ZABLOKUJWARSTWĘ", tool(ActiveDrawTool::LayerLock));
    on("ODBLOKUJWARSTWĘ", tool(ActiveDrawTool::LayerUnlock));
    on("IZOLUJWARSTWĘ", tool(ActiveDrawTool::LayerIsolate));
    on("ODIZOLUJWARSTWĘ", tool(ActiveDrawTool::LayerUnisolate));
    on("ZMIEŃNAWARSTWĘBIEŻ", tool(ActiveDrawTool::ToCurrentLayer));
    on("DOPASUJWARSTWĘ", tool(ActiveDrawTool::MatchLayer));
    on("SCALWARSTWY", tool(ActiveDrawTool::MergeLayers));
    on("USUŃWARSTWĘ", tool(ActiveDrawTool::DeleteLayers));
    on("KOPIUJNAWARSTWĘ", tool(ActiveDrawTool::CopyToLayer));
    on("IZOLUJWRZUTNI", tool(ActiveDrawTool::LayerIsolateInView));
    on("SPACERWARSTW", [this] { openLayerWalk(); });
    on("STANWARSTW", [this] { openLayerStates(); });
    on("PRZYGASZANIE", [this] {
        canvasWidget_->setLockedFaded(!canvasWidget_->isLockedFaded());
        appendHistory(
            canvasWidget_->isLockedFaded() ? QStringLiteral("PRZYGASZANIE Obiekty na zablokowanych warstwach: PRZYGASZONE")
                                           : QStringLiteral("PRZYGASZANIE Obiekty na zablokowanych warstwach: ZWYKŁE")
        );
    });
    on("WŁAŚCIWOŚCI", [this] { togglePropertiesPanel(); });
    on("JEDN", [this] { openUnitsDialog(); });
    on("RODZAJLINII", [this] { openLinetypeDialog(false); });
    on("SKALARL", [this] { openLinetypeDialog(true); });
    on("SZERLINII", [this] {
        if (lineweightButton_) {
            lineweightButton_->toggle();
            appendHistory(lineweightButton_->isChecked() ? QStringLiteral("SZERLINII Szerokości linii: WIDOCZNE")
                                                         : QStringLiteral("SZERLINII Szerokości linii: UKRYTE"));
        }
    });
    on("SZYBKIWYBÓR", [this] { openQuickSelect(); });

    on("COFNIJ", [this] {
        canvasWidget_->leaveSheetView();
        if (!undoStack_.canUndo()) {
            appendHistory(QStringLiteral("Brak operacji do cofnięcia."));
            return;
        }
        const QString desc = QString::fromUtf8(undoStack_.undoDescription());
        undoStack_.undo(document_);
        appendHistory(QStringLiteral("Cofnięto: %1").arg(desc.isEmpty() ? QStringLiteral("operację") : desc));
    });
    on("PONÓW", [this] {
        if (!undoStack_.canRedo()) {
            appendHistory(QStringLiteral("Brak operacji do ponowienia."));
            return;
        }
        const QString desc = QString::fromUtf8(undoStack_.redoDescription());
        undoStack_.redo(document_);
        appendHistory(QStringLiteral("Ponowiono: %1").arg(desc.isEmpty() ? QStringLiteral("operację") : desc));
    });
    on("WYMAŻ", [this] {
        if (canvasWidget_) {
            canvasWidget_->eraseSelection();
        }
    });
    on("ROZBIJ", [this] {
        if (canvasWidget_) {
            canvasWidget_->explodeSelection();
        }
    });
    on("WYBIERZWSZYSTKO", [this] {
        if (canvasWidget_) {
            canvasWidget_->selectAll();
        }
    });
    on("SIATKA", [this] {
        if (canvasWidget_) {
            const bool next = !canvasWidget_->isGridVisible();
            canvasWidget_->setGridVisible(next);
            appendHistory(next ? QStringLiteral("Siatka: WŁĄCZONA") : QStringLiteral("Siatka: WYŁĄCZONA"));
        }
    });
    on("ZOOM", [this] {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
            appendHistory(QStringLiteral("Zoom Zakres wykonany."));
        }
    });
}

} // namespace microcad::ui

// --- WŁAŚCIWOŚCI / SZYBKIWYBÓR (stage 6) -------------------------------------

namespace microcad::ui {

void MainWindow::setupPropertiesPanel() {
    propertiesPanel_ = new PropertiesPanel{this};
    addDockWidget(Qt::RightDockWidgetArea, propertiesPanel_);
    propertiesPanel_->hide();
    propertiesPanel_->setEditCallback([this](const std::string& key, const tools::PropertyValue& value) {
        if (!canvasWidget_) {
            return;
        }
        auto command = tools::makePropertyChange(document_, canvasWidget_->selectedEntityIds(), key, value);
        if (!command) {
            // Invalid value (e.g. negative radius): show the real values again.
            appendHistory(QStringLiteral("WŁAŚCIWOŚCI Nieprawidłowa wartość — nic nie zmieniono."));
            refreshPropertiesPanel();
            return;
        }
        undoStack_.executeAndPush(std::move(command), document_);
    });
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
            if (kind == tools::ToolKind::List) {
                showListing(QString::fromStdString(canvasWidget_->toolSettings().listing));
                return;
            }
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

void MainWindow::togglePropertiesPanel() {
    if (!propertiesPanel_) {
        return;
    }
    propertiesPanel_->setVisible(!propertiesPanel_->isVisible());
    if (propertiesPanel_->isVisible()) {
        propertiesPanel_->raise();
    }
}

void MainWindow::refreshPropertiesPanel() {
    if (!propertiesPanel_ || propertiesRefreshQueued_) {
        return;
    }
    propertiesRefreshQueued_ = true;
    QMetaObject::invokeMethod(this, [this] {
        propertiesRefreshQueued_ = false;
        if (!propertiesPanel_ || !propertiesPanel_->isVisible() || !canvasWidget_) {
            return;
        }
        const auto selection = canvasWidget_->selectedEntityIds();
        propertiesPanel_->showSheet(document_, tools::describeSelection(document_, selection));
    }, Qt::QueuedConnection);
}

void MainWindow::openLayerStates() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("STANWARSTW Najpierw zamknij edycję bloku: stany warstw ma cały rysunek."));
        return;
    }
    LayerStateDialog dialog{document_, this};
    dialog.exec();
    auto change = std::make_unique<core::commands::CompositeCommand>("STANWARSTW");
    if (dialog.states() != document_.layerStates()) {
        change->add(std::make_unique<core::commands::SetLayerStatesCommand>(dialog.states()));
    }
    if (const auto& state = dialog.toRestore()) {
        const auto active = document_.activeLayerId();
        auto table = core::model::layersOfState(document_, *state, dialog.parts());
        if (table.active != active || table.layers != document_.layers()) {
            change->add(std::make_unique<core::commands::SetLayersCommand>(
                document_.layers(), active, std::move(table.layers), table.active, "STANWARSTW"
            ));
        }
        appendHistory(QStringLiteral("STANWARSTW Przywrócono stan „%1”.").arg(QString::fromStdString(state->name)));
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
                document_.layers(), active, std::move(layers), active, "SPACERWARSTW"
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
    appendHistory(QStringLiteral("SZYBKIWYBÓR Wybrano obiektów: %1").arg(found.size()));
}

} // namespace microcad::ui
