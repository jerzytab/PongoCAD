#include <pongocad/ui/LayerManagerDialog.hpp>
#include <pongocad/ui/Theme.hpp>

#include <pongocad/core/model/References.hpp>

#include <pongocad/core/commands/LayerCommands.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include "LayerIcons.hpp"
#include "LineStyleWidgets.hpp"
#include "Translated.hpp"

#include <QAbstractItemView>
#include <QColorDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kColStatus = 0;
constexpr int kColName = 1;
constexpr int kColOn = 2;
constexpr int kColFreeze = 3;
constexpr int kColLock = 4;
constexpr int kColColor = 5;
constexpr int kColLinetype = 6;
constexpr int kColLineweight = 7;
constexpr int kColPrint = 8;
constexpr int kColCount = 9;
// Only for a sheet view; in the order of the columns of the layer.
constexpr int kColViewFreeze = 10;
constexpr int kColViewColor = 11;
constexpr int kColViewLinetype = 12;
constexpr int kColViewLineweight = 13;
constexpr int kColumnTotal = 14;

struct AciColor {
    const char* name;
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
};

// AutoCAD Color Index (ACI) 1..9 — standard palette shown in the colour popup
constexpr std::array<AciColor, 9> kAciPalette{{
    {"red", 255, 0, 0},
    {"yellow", 255, 255, 0},
    {"green", 0, 255, 0},
    {"cyan", 0, 255, 255},
    {"blue", 0, 0, 255},
    {"magenta", 255, 0, 255},
    {"white", 255, 255, 255},
    {"8", 128, 128, 128},
    {"9", 192, 192, 192},
}};

[[nodiscard]] QColor toQColor(const core::model::ColorRgb& c) {
    return QColor{c.r, c.g, c.b};
}

[[nodiscard]] core::model::ColorRgb fromQColor(const QColor& c) {
    return core::model::ColorRgb{
        static_cast<std::uint8_t>(c.red()),
        static_cast<std::uint8_t>(c.green()),
        static_cast<std::uint8_t>(c.blue()),
        false
    };
}

[[nodiscard]] QString colorDisplayName(const core::model::ColorRgb& c) {
    for (const auto& aci : kAciPalette) {
        if (aci.r == c.r && aci.g == c.g && aci.b == c.b) {
            return tl(aci.name);
        }
    }
    return QStringLiteral("%1,%2,%3").arg(c.r).arg(c.g).arg(c.b);
}

[[nodiscard]] QPixmap makePixmap() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    return pix;
}

[[nodiscard]] QIcon currentIcon(bool isCurrent) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    if (isCurrent) {
        p.setPen(QPen{QColor{0x4c, 0xd9, 0x64}, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
        p.drawLine(QPointF{3.0, 8.5}, QPointF{6.5, 12.0});
        p.drawLine(QPointF{6.5, 12.0}, QPointF{13.0, 4.0});
    } else {
        // Small "layer sheet" glyph
        p.setPen(QPen{QColor{Shade{0xff868a91}}, 1.0});
        p.setBrush(QColor{Shade{0xff43454a}});
        QPolygonF sheet;
        sheet << QPointF{2.0, 9.0} << QPointF{8.0, 6.0} << QPointF{14.0, 9.0} << QPointF{8.0, 12.0};
        p.drawPolygon(sheet);
    }
    return QIcon{pix};
}

QString colorMenuStyleSheet() {
    return Theme::css(QStringLiteral(
        "QMenu { background-color: #393b40; color: #dfe1e5; border: 1px solid #5a5d63; }"
        "QMenu::item { padding: 4px 18px 4px 8px; }"
        "QMenu::item:selected { background-color: #2e436e; }"
    ));
}

QString dialogStyleSheet() {
    return Theme::css(QStringLiteral(R"(
        QDialog {
            background-color: #2b2d30;
            color: #dfe1e5;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }
        QLabel { color: #dfe1e5; background: transparent; }
        QLineEdit {
            background-color: #1e1f22;
            color: #dfe1e5;
            border: 1px solid #4e5157;
            padding: 3px 6px;
        }
        QLineEdit:focus { border: 1px solid #3574f0; }
        QPushButton {
            background-color: #43454a;
            color: #eef2f7;
            border: 1px solid #5a5d63;
            padding: 4px 14px;
            min-height: 20px;
        }
        QPushButton:hover { background-color: #3574f0; border-color: #3574f0; }
        QPushButton:pressed { background-color: #2e436e; }
        QPushButton:disabled { color: #868a91; background-color: #393b40; }
        QPushButton#toolBtn {
            padding: 3px 8px;
            text-align: left;
        }
        QTableWidget {
            background-color: #2b2d30;
            alternate-background-color: #2b2d30;
            color: #dfe1e5;
            gridline-color: #393b40;
            border: 1px solid #43454a;
            selection-background-color: #2e436e;
            selection-color: #ffffff;
        }
        QHeaderView::section {
            background-color: #393b40;
            color: #dfe1e5;
            border: none;
            border-right: 1px solid #2b2d30;
            border-bottom: 1px solid #2b2d30;
            padding: 4px 6px;
            font-weight: 600;
        }
        QTableWidget QLineEdit {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #3574f0;
        }
    )"));
}

} // namespace

LayerManagerDialog::LayerManagerDialog(
    const core::model::Document& document,
    ApplyCallback onApply,
    QWidget* parent,
    std::optional<core::model::SheetView> view
)
    : QDialog{parent}
    , document_{document}
    , onApply_{std::move(onApply)}
    , view_{std::move(view)}
    , layers_{document.layers()}
    , activeLayer_{document.activeLayerId()} {
    nextLayerId_ = core::commands::freeLayerId(document).value;
    setWindowTitle(tl("Layer Properties Manager"));
    setStyleSheet(dialogStyleSheet());
    resize(view_ ? std::min(1500, screen()->availableGeometry().width() - 40) : 1080, 480);
    buildUi();
    rebuildTable();
}

void LayerManagerDialog::buildUi() {
    auto* root = new QVBoxLayout{this};
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    // --- Top row: current layer label + search ------------------------------------
    auto* topRow = new QHBoxLayout{};
    currentLayerLabel_ = new QLabel{this};
    currentLayerLabel_->setStyleSheet(Theme::css(QStringLiteral("font-weight: 600; color: #ffffff;")));
    topRow->addWidget(currentLayerLabel_);
    topRow->addStretch();

    filterEdit_ = new QLineEdit{this};
    filterEdit_->setPlaceholderText(tl("Search layers"));
    filterEdit_->setFixedWidth(220);
    filterEdit_->setClearButtonEnabled(true);
    connect(filterEdit_, &QLineEdit::textChanged, this, [this]() { applyFilter(); });
    topRow->addWidget(filterEdit_);
    root->addLayout(topRow);

    // --- Tool buttons row -----------------------------------------------------------
    auto* toolRow = new QHBoxLayout{};
    toolRow->setSpacing(4);

    auto makeToolBtn = [this, toolRow](CadIconId icon, const QString& text, const QString& tip) {
        auto* btn = new QPushButton{CadIcons::icon(icon, 16), text, this};
        btn->setObjectName(QStringLiteral("toolBtn"));
        btn->setIconSize(QSize{16, 16});
        btn->setToolTip(tip);
        btn->setAutoDefault(false);
        toolRow->addWidget(btn);
        return btn;
    };

    auto* newBtn = makeToolBtn(
        CadIconId::LayerProps,
        tl("New Layer"),
        tl("Creates a new layer (Alt+N)")
    );
    newBtn->setShortcut(QKeySequence{QStringLiteral("Alt+N")});
    connect(newBtn, &QPushButton::clicked, this, &LayerManagerDialog::onNewLayer);

    auto* delBtn = makeToolBtn(
        CadIconId::LayerDelete,
        tl("Delete Layer"),
        tl("Deletes the selected layers. Layer 0, the current layer and layers with objects cannot be deleted (Alt+D)")
    );
    delBtn->setShortcut(QKeySequence{QStringLiteral("Alt+D")});
    connect(delBtn, &QPushButton::clicked, this, &LayerManagerDialog::onDeleteLayer);

    auto* curBtn = makeToolBtn(
        CadIconId::LayerMakeCurrent,
        tl("Set Current"),
        tl("Makes the selected layer current (Alt+C)")
    );
    curBtn->setShortcut(QKeySequence{QStringLiteral("Alt+C")});
    connect(curBtn, &QPushButton::clicked, this, &LayerManagerDialog::onSetCurrent);

    toolRow->addStretch();
    if (!document_.currentSpace().isModel()) {
        auto* hint = new QLabel{
            view_ ? tl("The columns \"In viewport\" change only the current viewport.")
                  : tl("To change layers in one viewport only, select it or open it with a double-click first."),
            this
        };
        hint->setObjectName(QStringLiteral("viewHint"));
        hint->setStyleSheet(Theme::css(QStringLiteral("color: #9da0a8;")));
        toolRow->addWidget(hint);
    }
    root->addLayout(toolRow);

    // --- Layer table -----------------------------------------------------------------
    table_ = new QTableWidget{0, kColumnTotal, this};
    table_->setObjectName(QStringLiteral("layers"));
    table_->setHorizontalHeaderLabels({
        tl("Status"),
        tl("Name"),
        tl("On"),
        tl("Freeze"),
        tl("Lock"),
        tl("Color"),
        tl("Linetype"),
        tl("Lnwt."),
        tl("Plot"),
        tl("Objects"),
        tl("In viewport: freeze"),
        tl("In viewport: color"),
        tl("In viewport: linetype"),
        tl("In viewport: lnwt.")
    });
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setDefaultSectionSize(24);
    table_->setAlternatingRowColors(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    table_->setIconSize(QSize{44, 16}); // wide enough for the line samples
    table_->setShowGrid(true);

    auto* header = table_->horizontalHeader();
    header->setSectionResizeMode(kColName, QHeaderView::Stretch);
    header->setSectionResizeMode(kColStatus, QHeaderView::Fixed);
    header->setSectionResizeMode(kColOn, QHeaderView::Fixed);
    header->setSectionResizeMode(kColFreeze, QHeaderView::Fixed);
    header->setSectionResizeMode(kColLock, QHeaderView::Fixed);
    header->setSectionResizeMode(kColColor, QHeaderView::Fixed);
    header->setSectionResizeMode(kColLinetype, QHeaderView::Fixed);
    header->setSectionResizeMode(kColLineweight, QHeaderView::Fixed);
    header->setSectionResizeMode(kColPrint, QHeaderView::Fixed);
    header->setSectionResizeMode(kColCount, QHeaderView::Fixed);
    table_->setColumnWidth(kColStatus, 48);
    table_->setColumnWidth(kColOn, 46);
    table_->setColumnWidth(kColFreeze, 62);
    table_->setColumnWidth(kColLock, 70);
    table_->setColumnWidth(kColColor, 120);
    table_->setColumnWidth(kColLinetype, 160);
    table_->setColumnWidth(kColLineweight, 130);
    table_->setColumnWidth(kColPrint, 60);
    table_->setColumnWidth(kColCount, 70);
    for (const auto& [column, width] : {std::pair{kColViewFreeze, 130}, std::pair{kColViewColor, 130}, std::pair{kColViewLinetype, 160},
                                       std::pair{kColViewLineweight, 140}}) {
        header->setSectionResizeMode(column, QHeaderView::Fixed);
        table_->setColumnWidth(column, width);
        table_->setColumnHidden(column, !view_);
    }
    if (view_) { // the table is wider than the window may be
        header->setSectionResizeMode(kColName, QHeaderView::Interactive);
        table_->setColumnWidth(kColName, 150);
        table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    }

    connect(table_, &QTableWidget::cellClicked, this, &LayerManagerDialog::onCellClicked);
    connect(table_, &QTableWidget::cellDoubleClicked, this, &LayerManagerDialog::onCellDoubleClicked);
    connect(table_, &QTableWidget::cellChanged, this, &LayerManagerDialog::onNameEdited);
    root->addWidget(table_, 1);

    // --- Info / error line -----------------------------------------------------------
    infoLabel_ = new QLabel{this};
    infoLabel_->setMinimumHeight(18);
    root->addWidget(infoLabel_);

    // --- Bottom row: status + OK / Anuluj / Zastosuj ---------------------------------
    auto* bottomRow = new QHBoxLayout{};
    statusLabel_ = new QLabel{this};
    statusLabel_->setStyleSheet(Theme::css(QStringLiteral("color: #9da0a8;")));
    bottomRow->addWidget(statusLabel_);
    bottomRow->addStretch();

    auto* okBtn = new QPushButton{QStringLiteral("OK"), this};
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        applyChanges();
        accept();
    });

    auto* cancelBtn = new QPushButton{tl("Cancel"), this};
    cancelBtn->setAutoDefault(false);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    applyBtn_ = new QPushButton{tl("Apply"), this};
    applyBtn_->setAutoDefault(false);
    applyBtn_->setEnabled(false);
    connect(applyBtn_, &QPushButton::clicked, this, &LayerManagerDialog::applyChanges);

    bottomRow->addWidget(okBtn);
    bottomRow->addWidget(cancelBtn);
    bottomRow->addWidget(applyBtn_);
    root->addLayout(bottomRow);
}

void LayerManagerDialog::rebuildTable() {
    rebuilding_ = true;
    table_->setRowCount(static_cast<int>(layers_.size()));

    for (std::size_t i = 0; i < layers_.size(); ++i) {
        const auto& layer = layers_[i];
        const int row = static_cast<int>(i);
        const bool isCurrent = (layer.id == activeLayer_);

        auto makeItem = [](const QIcon& icon, const QString& text) {
            auto* item = new QTableWidgetItem{icon, text};
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            item->setTextAlignment(Qt::AlignCenter);
            return item;
        };

        table_->setItem(row, kColStatus, makeItem(currentIcon(isCurrent), QString{}));

        auto* nameItem = new QTableWidgetItem{QString::fromStdString(layer.name)};
        Qt::ItemFlags nameFlags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (layer.id != core::model::LayerId{1} && !core::model::isReferenceLayer(document_, layer.name)) {
            nameFlags |= Qt::ItemIsEditable;
        }
        nameItem->setFlags(nameFlags);
        nameItem->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(layer.id.value));
        if (isCurrent) {
            QFont f = nameItem->font();
            f.setBold(true);
            nameItem->setFont(f);
        }
        table_->setItem(row, kColName, nameItem);

        table_->setItem(row, kColOn, makeItem(bulbIcon(layer.visible), QString{}));
        table_->setItem(row, kColFreeze, makeItem(freezeIcon(layer.frozen), QString{}));
        table_->setItem(row, kColLock, makeItem(lockIcon(layer.locked), QString{}));

        auto* colorItem = new QTableWidgetItem{
            CadIcons::colorSwatchIcon(toQColor(layer.color)),
            colorDisplayName(layer.color)
        };
        colorItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        table_->setItem(row, kColColor, colorItem);

        const auto* linetype = document_.findLinetype(layer.linetype);
        auto* linetypeItem = new QTableWidgetItem{
            linetypeIcon(linetype != nullptr ? *linetype : core::model::Linetype{}),
            linetypeName(document_, layer.linetype)
        };
        linetypeItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        table_->setItem(row, kColLinetype, linetypeItem);
        auto* weightItem = new QTableWidgetItem{lineweightIcon(layer.lineweight), lineweightName(layer.lineweight)};
        weightItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        table_->setItem(row, kColLineweight, weightItem);
        table_->setItem(row, kColPrint, makeItem(printerIcon(layer.printed), QString{}));

        const auto count = document_.entityCountOnLayer(layer.id);
        table_->setItem(row, kColCount, makeItem(QIcon{}, QString::number(count)));
        if (view_) {
            fillViewColumns(row, layer);
        }
    }

    rebuilding_ = false;
    applyFilter();
    updateHeaderAndStatus();
}

void LayerManagerDialog::fillViewColumns(int row, const core::model::Layer& layer) {
    const auto put = [&](int column, const QIcon& icon, const QString& text, bool own) {
        auto* item = new QTableWidgetItem{icon, text};
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (own) {
            item->setBackground(QColor{Shade{0xff35486e}});
            item->setToolTip(tl("Different from the layer, only in this viewport"));
        } else {
            item->setForeground(QColor{Shade{0xff868a91}});
            item->setToolTip(tl("As in the layer"));
        }
        table_->setItem(row, column, item);
        return item;
    };
    const auto* look = core::model::findLook(view_->looks, layer.id);
    const bool frozen = std::ranges::contains(view_->frozenLayers, layer.id);
    put(kColViewFreeze, viewFreezeIcon(frozen), {}, frozen)->setToolTip(frozen ? tl("Not shown in this viewport") : tl("Shown in this viewport"));
    const bool ownColor = look != nullptr && look->color;
    const auto color = ownColor ? *look->color : layer.color;
    put(kColViewColor, CadIcons::colorSwatchIcon(toQColor(color)), colorDisplayName(color), ownColor);
    const bool ownLinetype = look != nullptr && look->linetype;
    const auto linetype = ownLinetype ? *look->linetype : layer.linetype;
    const auto* definition = document_.findLinetype(linetype);
    put(kColViewLinetype, linetypeIcon(definition != nullptr ? *definition : core::model::Linetype{}), linetypeName(document_, linetype), ownLinetype);
    const bool ownWeight = look != nullptr && look->lineweight;
    const auto weight = ownWeight ? *look->lineweight : layer.lineweight;
    put(kColViewLineweight, lineweightIcon(weight), lineweightName(weight), ownWeight);
}

void LayerManagerDialog::applyFilter() {
    const QString query = filterEdit_ ? filterEdit_->text().trimmed() : QString{};
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto* nameItem = table_->item(row, kColName);
        const bool match = query.isEmpty() ||
            (nameItem && nameItem->text().contains(query, Qt::CaseInsensitive));
        table_->setRowHidden(row, !match);
    }
    updateHeaderAndStatus();
}

void LayerManagerDialog::updateHeaderAndStatus() {
    QString currentName = QStringLiteral("0");
    for (const auto& l : layers_) {
        if (l.id == activeLayer_) {
            currentName = QString::fromStdString(l.name);
            break;
        }
    }
    if (currentLayerLabel_) {
        currentLayerLabel_->setText(tl("Current layer: %1").arg(currentName));
    }

    int visibleRows = 0;
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (!table_->isRowHidden(row)) {
            ++visibleRows;
        }
    }
    if (statusLabel_) {
        statusLabel_->setText(
            tl("All: %1 of %2 layers shown")
                .arg(visibleRows)
                .arg(table_->rowCount())
        );
    }
    if (applyBtn_) {
        applyBtn_->setEnabled(dirty_);
    }
}

void LayerManagerDialog::showInfo(const QString& message, bool isError) {
    if (!infoLabel_) {
        return;
    }
    infoLabel_->setStyleSheet(Theme::css(
        isError ? QStringLiteral("color: #ff7a6e;") : QStringLiteral("color: #8fd19e;")
    ));
    infoLabel_->setText(message);
}

core::model::Layer* LayerManagerDialog::layerAtRow(int row) noexcept {
    if (row < 0 || row >= table_->rowCount()) {
        return nullptr;
    }
    const auto* nameItem = table_->item(row, kColName);
    if (!nameItem) {
        return nullptr;
    }
    const auto idValue = static_cast<std::uint64_t>(nameItem->data(Qt::UserRole).toULongLong());
    const auto it = std::find_if(layers_.begin(), layers_.end(), [idValue](const auto& l) {
        return l.id.value == idValue;
    });
    return it != layers_.end() ? &(*it) : nullptr;
}

int LayerManagerDialog::rowOfLayer(core::model::LayerId id) const noexcept {
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto* nameItem = table_->item(row, kColName);
        if (nameItem && nameItem->data(Qt::UserRole).toULongLong() == id.value) {
            return row;
        }
    }
    return -1;
}

core::model::LayerId LayerManagerDialog::allocateLayerId() noexcept {
    return core::model::LayerId{nextLayerId_++};
}

bool LayerManagerDialog::isNameTaken(const std::string& name, core::model::LayerId except) const noexcept {
    return std::any_of(layers_.begin(), layers_.end(), [&](const auto& l) {
        return l.id != except && l.name == name;
    });
}

void LayerManagerDialog::onNewLayer() {
    const auto word = tl("Layer").toStdString();
    std::string name;
    for (int i = 1; i < 100000; ++i) {
        name = word + std::to_string(i);
        if (!isNameTaken(name, core::model::LayerId{})) {
            break;
        }
    }

    // AutoCAD copies the properties of the currently selected layer to the new one
    core::model::Layer created;
    created.color = {255, 255, 255, false};
    if (const auto* sel = layerAtRow(table_->currentRow())) {
        created.color = sel->color;
        created.linetype = sel->linetype;
        created.lineweight = sel->lineweight;
    }

    const auto id = allocateLayerId();
    created.id = id;
    created.name = name;
    layers_.push_back(std::move(created));
    dirty_ = true;
    rebuildTable();

    const int row = rowOfLayer(id);
    if (row >= 0) {
        table_->setCurrentCell(row, kColName);
        table_->editItem(table_->item(row, kColName));
    }
    showInfo(tl("Layer \"%1\" created. Type a new name and press Enter.")
                 .arg(QString::fromStdString(name)));
}

void LayerManagerDialog::onDeleteLayer() {
    std::vector<core::model::LayerId> toDelete;
    QStringList refused;

    const auto selectedRanges = table_->selectionModel()->selectedRows();
    for (const auto& index : selectedRanges) {
        const auto* layer = layerAtRow(index.row());
        if (!layer) {
            continue;
        }
        const QString name = QString::fromStdString(layer->name);
        if (layer->id == core::model::LayerId{1}) {
            refused << tl("%1 (layer 0)").arg(name);
        } else if (layer->id == activeLayer_) {
            refused << tl("%1 (current layer)").arg(name);
        } else if (document_.entityCountOnLayer(layer->id) > 0) {
            refused << tl("%1 (has objects)").arg(name);
        } else {
            toDelete.push_back(layer->id);
        }
    }

    if (toDelete.empty() && refused.isEmpty()) {
        showInfo(tl("Select the layer to delete."), true);
        return;
    }

    std::erase_if(layers_, [&toDelete](const auto& l) {
        return std::find(toDelete.begin(), toDelete.end(), l.id) != toDelete.end();
    });

    if (!toDelete.empty()) {
        if (view_) {
            for (const auto id : toDelete) {
                std::erase(view_->frozenLayers, id);
                view_->setLook({id, {}, {}, {}});
            }
        }
        dirty_ = true;
        rebuildTable();
    }

    if (!refused.isEmpty()) {
        showInfo(
            tl("Cannot delete: %1").arg(refused.join(QStringLiteral(", "))),
            true
        );
    } else {
        showInfo(tl("Layers deleted: %1").arg(toDelete.size()));
    }
}

void LayerManagerDialog::onSetCurrent() {
    auto* layer = layerAtRow(table_->currentRow());
    if (!layer) {
        showInfo(tl("Select the layer to make current."), true);
        return;
    }
    if (layer->frozen) {
        showInfo(tl("A frozen layer cannot be made current."), true);
        return;
    }
    if (core::model::isReferenceLayer(document_, layer->name)) {
        showInfo(tl("A layer of an underlay cannot be current."), true);
        return;
    }
    activeLayer_ = layer->id;
    dirty_ = true;
    const auto id = layer->id;
    rebuildTable();
    table_->setCurrentCell(rowOfLayer(id), kColName);
    showInfo(tl("Current layer: %1").arg(QString::fromStdString(layer->name)));
}

void LayerManagerDialog::onCellClicked(int row, int column) {
    auto* layer = layerAtRow(row);
    if (!layer) {
        return;
    }

    switch (column) {
        case kColOn:
            layer->visible = !layer->visible;
            if (!layer->visible && layer->id == activeLayer_) {
                showInfo(tl("The current layer is off: new objects will not be visible."), true);
            }
            break;
        case kColFreeze:
            if (layer->id == activeLayer_) {
                showInfo(tl("The current layer cannot be frozen."), true);
                return;
            }
            layer->frozen = !layer->frozen;
            break;
        case kColLock:
            layer->locked = !layer->locked;
            break;
        case kColPrint:
            layer->printed = !layer->printed;
            showInfo(
                layer->printed ? tl("The layer will be plotted.")
                               : tl("The layer stays on screen but is not printed or saved to PDF.")
            );
            break;
        case kColColor:
            showColorMenu(row);
            return;
        case kColViewFreeze:
            if (std::erase(view_->frozenLayers, layer->id) == 0) {
                view_->frozenLayers.insert(std::ranges::lower_bound(view_->frozenLayers, layer->id), layer->id);
            }
            break;
        case kColViewColor:
        case kColViewLinetype:
        case kColViewLineweight:
            showViewMenu(row, column);
            return;
        case kColLinetype:
        case kColLineweight:
            showLineStyleMenu(row, column);
            return;
        default:
            return;
    }

    dirty_ = true;
    const auto id = layer->id;
    rebuildTable();
    table_->setCurrentCell(rowOfLayer(id), column);
}

void LayerManagerDialog::onCellDoubleClicked(int row, int column) {
    if (column == kColStatus) {
        table_->setCurrentCell(row, kColName);
        onSetCurrent();
    } else if (column == kColName) {
        if (auto* item = table_->item(row, kColName); item && (item->flags() & Qt::ItemIsEditable)) {
            table_->editItem(item);
        }
    }
}

void LayerManagerDialog::onNameEdited(int row, int column) {
    if (rebuilding_ || column != kColName) {
        return;
    }
    auto* layer = layerAtRow(row);
    auto* item = table_->item(row, kColName);
    if (!layer || !item) {
        return;
    }

    const std::string newName = item->text().trimmed().toStdString();
    if (newName == layer->name) {
        return;
    }

    if (newName.empty()) {
        showInfo(tl("The layer name cannot be empty."), true);
    } else if (isNameTaken(newName, layer->id)) {
        showInfo(
            tl("A layer named \"%1\" already exists.").arg(QString::fromStdString(newName)),
            true
        );
    } else if (newName.find_first_of("<>/\\\":;?*|,=`") != std::string::npos) {
        showInfo(tl("The layer name contains characters that are not allowed: < > / \\ \" : ; ? * | , = `"), true);
    } else {
        showInfo(tl("Layer \"%1\" renamed to \"%2\".")
                     .arg(QString::fromStdString(layer->name), QString::fromStdString(newName)));
        layer->name = newName;
        dirty_ = true;
    }

    // Rebuild deferred via a single-shot to avoid modifying the table inside cellChanged
    const auto id = layer->id;
    QMetaObject::invokeMethod(this, [this, id]() {
        rebuildTable();
        table_->setCurrentCell(rowOfLayer(id), kColName);
    }, Qt::QueuedConnection);
}

void LayerManagerDialog::showColorMenu(int row) {
    auto* layer = layerAtRow(row);
    if (!layer) {
        return;
    }
    const auto id = layer->id;

    QMenu menu{this};
    menu.setStyleSheet(colorMenuStyleSheet());

    addColorActions(menu, layer->color, [this, id](core::model::ColorRgb color) {
        const auto it = std::ranges::find(layers_, id, &core::model::Layer::id);
        if (it != layers_.end()) {
            it->color = color;
            dirty_ = true;
            rebuildTable();
            table_->setCurrentCell(rowOfLayer(id), kColColor);
        }
    });

    const QRect cellRect = table_->visualItemRect(table_->item(row, kColColor));
    menu.exec(table_->viewport()->mapToGlobal(cellRect.bottomLeft()));
}

void LayerManagerDialog::showLineStyleMenu(int row, int column) {
    const auto* clicked = layerAtRow(row);
    if (!clicked) {
        return;
    }
    const auto change = [this, id = clicked->id, column](const auto& assign) {
        const auto it = std::ranges::find(layers_, id, &core::model::Layer::id);
        if (it != layers_.end()) {
            assign(*it);
            dirty_ = true;
            rebuildTable();
            table_->setCurrentCell(rowOfLayer(id), column);
        }
    };
    QMenu menu{this};
    if (column == kColLinetype) {
        addLinetypeActions(menu, document_, [change](core::model::LinetypeId linetype) {
            change([linetype](core::model::Layer& layer) { layer.linetype = linetype; });
        });
    } else {
        addLineweightActions(menu, [change](core::model::Lineweight weight) {
            change([weight](core::model::Layer& layer) { layer.lineweight = weight; });
        });
    }
    const QRect cell = table_->visualItemRect(table_->item(row, column));
    menu.exec(table_->viewport()->mapToGlobal(cell.bottomLeft()));
}

void LayerManagerDialog::addColorActions(
    QMenu& menu, const core::model::ColorRgb& current, const std::function<void(core::model::ColorRgb)>& choose
) {
    for (std::size_t i = 0; i < kAciPalette.size(); ++i) {
        const auto& aci = kAciPalette[i];
        const QColor color{aci.r, aci.g, aci.b};
        auto* action = menu.addAction(CadIcons::colorSwatchIcon(color), QStringLiteral("%1  %2").arg(i + 1).arg(tl(aci.name)));
        connect(action, &QAction::triggered, this, [choose, color] { choose(fromQColor(color)); });
    }
    menu.addSeparator();
    connect(menu.addAction(tl("Select Color...")), &QAction::triggered, this, [this, choose, current] {
        const QColor chosen = QColorDialog::getColor(toQColor(current), this, tl("Select Layer Color"));
        if (chosen.isValid()) {
            choose(fromQColor(chosen));
        }
    });
}

template <typename Change>
void LayerManagerDialog::changeLook(core::model::LayerId layer, int column, Change change) {
    const auto* known = core::model::findLook(view_->looks, layer);
    auto look = known != nullptr ? *known : core::model::LayerLook{layer, {}, {}, {}};
    change(look);
    view_->setLook(look);
    dirty_ = true;
    rebuildTable();
    table_->setCurrentCell(rowOfLayer(layer), column);
}

void LayerManagerDialog::showViewMenu(int row, int column) {
    using core::model::LayerLook;
    const auto* layer = layerAtRow(row);
    if (layer == nullptr) {
        return;
    }
    const auto id = layer->id;
    const auto* look = core::model::findLook(view_->looks, id);
    QMenu menu{this};
    menu.setObjectName(QStringLiteral("viewMenu"));
    auto* same = menu.addAction(tl("As in the layer"));
    menu.addSeparator();
    if (column == kColViewColor) {
        menu.setStyleSheet(colorMenuStyleSheet());
        same->setEnabled(look != nullptr && look->color);
        connect(same, &QAction::triggered, this, [this, id, column] { changeLook(id, column, [](LayerLook& its) { its.color.reset(); }); });
        addColorActions(menu, look != nullptr && look->color ? *look->color : layer->color, [this, id, column](core::model::ColorRgb color) {
            changeLook(id, column, [color](LayerLook& its) { its.color = color; });
        });
    } else if (column == kColViewLinetype) {
        same->setEnabled(look != nullptr && look->linetype);
        connect(same, &QAction::triggered, this, [this, id, column] { changeLook(id, column, [](LayerLook& its) { its.linetype.reset(); }); });
        addLinetypeActions(menu, document_, [this, id, column](core::model::LinetypeId linetype) {
            changeLook(id, column, [linetype](LayerLook& its) { its.linetype = linetype; });
        });
    } else {
        same->setEnabled(look != nullptr && look->lineweight);
        connect(same, &QAction::triggered, this, [this, id, column] { changeLook(id, column, [](LayerLook& its) { its.lineweight.reset(); }); });
        addLineweightActions(menu, [this, id, column](core::model::Lineweight weight) {
            changeLook(id, column, [weight](LayerLook& its) { its.lineweight = weight; });
        });
    }
    const QRect cell = table_->visualItemRect(table_->item(row, column));
    menu.exec(table_->viewport()->mapToGlobal(cell.bottomLeft()));
}

void LayerManagerDialog::applyChanges() {
    if (!dirty_) {
        return;
    }
    if (onApply_) {
        onApply_(layers_, activeLayer_);
    }
    dirty_ = false;
    rebuildTable();
    showInfo(tl("Layer changes applied."));
}

} // namespace pongocad::ui
