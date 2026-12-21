#include <opencad2d/ui/LayerManagerDialog.hpp>

#include <opencad2d/ui/CadIcons.hpp>

#include "LineStyleWidgets.hpp"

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
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace opencad2d::ui {

namespace {

constexpr int kColStatus = 0;
constexpr int kColName = 1;
constexpr int kColOn = 2;
constexpr int kColFreeze = 3;
constexpr int kColLock = 4;
constexpr int kColColor = 5;
constexpr int kColLinetype = 6;
constexpr int kColLineweight = 7;
constexpr int kColCount = 8;
constexpr int kColumnTotal = 9;

struct AciColor {
    const char* name;
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
};

// AutoCAD Color Index (ACI) 1..9 — standard palette shown in the colour popup
constexpr std::array<AciColor, 9> kAciPalette{{
    {"czerwony", 255, 0, 0},
    {"żółty", 255, 255, 0},
    {"zielony", 0, 255, 0},
    {"cyjan", 0, 255, 255},
    {"niebieski", 0, 0, 255},
    {"magenta", 255, 0, 255},
    {"biały", 255, 255, 255},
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
            return QString::fromUtf8(aci.name);
        }
    }
    return QStringLiteral("%1,%2,%3").arg(c.r).arg(c.g).arg(c.b);
}

[[nodiscard]] QPixmap makePixmap() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    return pix;
}

[[nodiscard]] QIcon bulbIcon(bool on) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor glass = on ? QColor{0xf5, 0xd0, 0x3b} : QColor{0x2e, 0x43, 0x6e};
    const QColor outline = on ? QColor{0xb8, 0x8d, 0x0b} : QColor{0x2f, 0x3a, 0x52};
    p.setPen(QPen{outline, 1.0});
    p.setBrush(glass);
    p.drawEllipse(QPointF{8.0, 6.5}, 4.6, 4.6);
    p.setBrush(QColor{0x9d, 0xa0, 0xa8});
    p.setPen(QPen{QColor{0x5a, 0x5d, 0x63}, 0.8});
    p.drawRect(QRectF{6.0, 10.5, 4.0, 3.5});
    return QIcon{pix};
}

[[nodiscard]] QIcon freezeIcon(bool frozen) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    if (frozen) {
        // Blue snowflake
        p.setPen(QPen{QColor{0x54, 0x8a, 0xf7}, 1.4});
        for (int i = 0; i < 3; ++i) {
            const double a = static_cast<double>(i) * 3.14159265358979 / 3.0;
            const double dx = std::cos(a) * 6.0;
            const double dy = std::sin(a) * 6.0;
            p.drawLine(QPointF{8.0 - dx, 8.0 - dy}, QPointF{8.0 + dx, 8.0 + dy});
        }
    } else {
        // Yellow sun
        p.setPen(QPen{QColor{0xf5, 0xc5, 0x2b}, 1.2});
        for (int i = 0; i < 8; ++i) {
            const double a = static_cast<double>(i) * 3.14159265358979 / 4.0;
            p.drawLine(
                QPointF{8.0 + std::cos(a) * 4.6, 8.0 + std::sin(a) * 4.6},
                QPointF{8.0 + std::cos(a) * 7.0, 8.0 + std::sin(a) * 7.0}
            );
        }
        p.setPen(QPen{QColor{0xc9, 0x96, 0x0c}, 1.0});
        p.setBrush(QColor{0xf7, 0xd3, 0x4a});
        p.drawEllipse(QPointF{8.0, 8.0}, 3.4, 3.4);
    }
    return QIcon{pix};
}

[[nodiscard]] QIcon lockIcon(bool locked) {
    QPixmap pix = makePixmap();
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor body = locked ? QColor{0xe0, 0xa8, 0x2e} : QColor{0xb4, 0xb8, 0xbf};
    p.setPen(QPen{QColor{0x6f, 0x73, 0x7a}, 1.4});
    p.setBrush(Qt::NoBrush);
    QPainterPath shackle;
    if (locked) {
        shackle.moveTo(5.0, 8.0);
        shackle.lineTo(5.0, 5.5);
        shackle.arcTo(QRectF{5.0, 2.0, 6.0, 7.0}, 180.0, -180.0);
        shackle.lineTo(11.0, 8.0);
    } else {
        shackle.moveTo(5.0, 8.0);
        shackle.lineTo(5.0, 4.5);
        shackle.arcTo(QRectF{5.0, 1.0, 6.0, 7.0}, 180.0, -180.0);
    }
    p.drawPath(shackle);
    p.setPen(QPen{QColor{0x5a, 0x4a, 0x22}, 0.8});
    p.setBrush(body);
    p.drawRoundedRect(QRectF{3.5, 8.0, 9.0, 6.5}, 1.2, 1.2);
    return QIcon{pix};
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
        p.setPen(QPen{QColor{0x86, 0x8a, 0x91}, 1.0});
        p.setBrush(QColor{0x43, 0x45, 0x4a});
        QPolygonF sheet;
        sheet << QPointF{2.0, 9.0} << QPointF{8.0, 6.0} << QPointF{14.0, 9.0} << QPointF{8.0, 12.0};
        p.drawPolygon(sheet);
    }
    return QIcon{pix};
}

QString dialogStyleSheet() {
    return QStringLiteral(R"(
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
    )");
}

} // namespace

LayerManagerDialog::LayerManagerDialog(
    const core::model::Document& document,
    ApplyCallback onApply,
    QWidget* parent
)
    : QDialog{parent}
    , document_{document}
    , onApply_{std::move(onApply)}
    , layers_{document.layers()}
    , activeLayer_{document.activeLayerId()} {
    for (const auto& l : layers_) {
        nextLayerId_ = std::max(nextLayerId_, l.id.value + 1);
    }

    setWindowTitle(QStringLiteral("Menedżer właściwości warstw"));
    setStyleSheet(dialogStyleSheet());
    resize(1080, 480);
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
    currentLayerLabel_->setStyleSheet(QStringLiteral("font-weight: 600; color: #ffffff;"));
    topRow->addWidget(currentLayerLabel_);
    topRow->addStretch();

    filterEdit_ = new QLineEdit{this};
    filterEdit_->setPlaceholderText(QStringLiteral("Szukaj warstwy"));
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
        QStringLiteral("Nowa warstwa"),
        QStringLiteral("Tworzy nową warstwę (Alt+N)")
    );
    newBtn->setShortcut(QKeySequence{QStringLiteral("Alt+N")});
    connect(newBtn, &QPushButton::clicked, this, &LayerManagerDialog::onNewLayer);

    auto* delBtn = makeToolBtn(
        CadIconId::LayerDelete,
        QStringLiteral("Usuń warstwę"),
        QStringLiteral("Usuwa zaznaczone warstwy. Nie można usunąć warstwy 0, bieżącej ani zawierającej obiekty (Alt+D)")
    );
    delBtn->setShortcut(QKeySequence{QStringLiteral("Alt+D")});
    connect(delBtn, &QPushButton::clicked, this, &LayerManagerDialog::onDeleteLayer);

    auto* curBtn = makeToolBtn(
        CadIconId::LayerMakeCurrent,
        QStringLiteral("Ustaw jako bieżącą"),
        QStringLiteral("Ustawia zaznaczoną warstwę jako bieżącą (Alt+C)")
    );
    curBtn->setShortcut(QKeySequence{QStringLiteral("Alt+C")});
    connect(curBtn, &QPushButton::clicked, this, &LayerManagerDialog::onSetCurrent);

    toolRow->addStretch();
    root->addLayout(toolRow);

    // --- Layer table -----------------------------------------------------------------
    table_ = new QTableWidget{0, kColumnTotal, this};
    table_->setHorizontalHeaderLabels({
        QStringLiteral("Stan"),
        QStringLiteral("Nazwa"),
        QStringLiteral("Wł."),
        QStringLiteral("Zamroź"),
        QStringLiteral("Zablokuj"),
        QStringLiteral("Kolor"),
        QStringLiteral("Rodzaj linii"),
        QStringLiteral("Szerokość"),
        QStringLiteral("Obiekty")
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
    header->setSectionResizeMode(kColCount, QHeaderView::Fixed);
    table_->setColumnWidth(kColStatus, 48);
    table_->setColumnWidth(kColOn, 46);
    table_->setColumnWidth(kColFreeze, 62);
    table_->setColumnWidth(kColLock, 70);
    table_->setColumnWidth(kColColor, 120);
    table_->setColumnWidth(kColLinetype, 160);
    table_->setColumnWidth(kColLineweight, 130);
    table_->setColumnWidth(kColCount, 70);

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
    statusLabel_->setStyleSheet(QStringLiteral("color: #9da0a8;"));
    bottomRow->addWidget(statusLabel_);
    bottomRow->addStretch();

    auto* okBtn = new QPushButton{QStringLiteral("OK"), this};
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        applyChanges();
        accept();
    });

    auto* cancelBtn = new QPushButton{QStringLiteral("Anuluj"), this};
    cancelBtn->setAutoDefault(false);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    applyBtn_ = new QPushButton{QStringLiteral("Zastosuj"), this};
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
        if (layer.id != core::model::LayerId{1}) {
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

        const auto count = document_.entityCountOnLayer(layer.id);
        table_->setItem(row, kColCount, makeItem(QIcon{}, QString::number(count)));
    }

    rebuilding_ = false;
    applyFilter();
    updateHeaderAndStatus();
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
        currentLayerLabel_->setText(QStringLiteral("Bieżąca warstwa: %1").arg(currentName));
    }

    int visibleRows = 0;
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (!table_->isRowHidden(row)) {
            ++visibleRows;
        }
    }
    if (statusLabel_) {
        statusLabel_->setText(
            QStringLiteral("Wszystkie: wyświetlono %1 z %2 warstw")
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
    infoLabel_->setStyleSheet(
        isError ? QStringLiteral("color: #ff7a6e;") : QStringLiteral("color: #8fd19e;")
    );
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
    std::string name = "Warstwa1";
    for (int i = 1; i < 100000; ++i) {
        name = "Warstwa" + std::to_string(i);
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
    showInfo(QStringLiteral("Utworzono warstwę \"%1\". Wpisz nową nazwę i naciśnij Enter.")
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
            refused << QStringLiteral("%1 (warstwa 0)").arg(name);
        } else if (layer->id == activeLayer_) {
            refused << QStringLiteral("%1 (warstwa bieżąca)").arg(name);
        } else if (document_.entityCountOnLayer(layer->id) > 0) {
            refused << QStringLiteral("%1 (zawiera obiekty)").arg(name);
        } else {
            toDelete.push_back(layer->id);
        }
    }

    if (toDelete.empty() && refused.isEmpty()) {
        showInfo(QStringLiteral("Zaznacz warstwę do usunięcia."), true);
        return;
    }

    std::erase_if(layers_, [&toDelete](const auto& l) {
        return std::find(toDelete.begin(), toDelete.end(), l.id) != toDelete.end();
    });

    if (!toDelete.empty()) {
        dirty_ = true;
        rebuildTable();
    }

    if (!refused.isEmpty()) {
        showInfo(
            QStringLiteral("Nie można usunąć: %1").arg(refused.join(QStringLiteral(", "))),
            true
        );
    } else {
        showInfo(QStringLiteral("Usunięto warstw: %1").arg(toDelete.size()));
    }
}

void LayerManagerDialog::onSetCurrent() {
    auto* layer = layerAtRow(table_->currentRow());
    if (!layer) {
        showInfo(QStringLiteral("Zaznacz warstwę, która ma zostać ustawiona jako bieżąca."), true);
        return;
    }
    if (layer->frozen) {
        showInfo(QStringLiteral("Nie można ustawić zamrożonej warstwy jako bieżącej."), true);
        return;
    }
    activeLayer_ = layer->id;
    dirty_ = true;
    const auto id = layer->id;
    rebuildTable();
    table_->setCurrentCell(rowOfLayer(id), kColName);
    showInfo(QStringLiteral("Bieżąca warstwa: %1").arg(QString::fromStdString(layer->name)));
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
                showInfo(QStringLiteral("Wyłączono warstwę bieżącą — nowe obiekty nie będą widoczne."), true);
            }
            break;
        case kColFreeze:
            if (layer->id == activeLayer_) {
                showInfo(QStringLiteral("Nie można zamrozić warstwy bieżącej."), true);
                return;
            }
            layer->frozen = !layer->frozen;
            break;
        case kColLock:
            layer->locked = !layer->locked;
            break;
        case kColColor:
            showColorMenu(row);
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
        showInfo(QStringLiteral("Nazwa warstwy nie może być pusta."), true);
    } else if (isNameTaken(newName, layer->id)) {
        showInfo(
            QStringLiteral("Warstwa o nazwie \"%1\" już istnieje.").arg(QString::fromStdString(newName)),
            true
        );
    } else if (newName.find_first_of("<>/\\\":;?*|,=`") != std::string::npos) {
        showInfo(QStringLiteral("Nazwa warstwy zawiera niedozwolone znaki: < > / \\ \" : ; ? * | , = `"), true);
    } else {
        showInfo(QStringLiteral("Zmieniono nazwę warstwy \"%1\" na \"%2\".")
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
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background-color: #393b40; color: #dfe1e5; border: 1px solid #5a5d63; }"
        "QMenu::item { padding: 4px 18px 4px 8px; }"
        "QMenu::item:selected { background-color: #2e436e; }"
    ));

    for (std::size_t i = 0; i < kAciPalette.size(); ++i) {
        const auto& aci = kAciPalette[i];
        const QColor qc{aci.r, aci.g, aci.b};
        auto* act = menu.addAction(
            CadIcons::colorSwatchIcon(qc),
            QStringLiteral("%1  %2").arg(i + 1).arg(QString::fromUtf8(aci.name))
        );
        connect(act, &QAction::triggered, this, [this, id, qc]() {
            const auto it = std::find_if(layers_.begin(), layers_.end(), [id](const auto& l) {
                return l.id == id;
            });
            if (it != layers_.end()) {
                it->color = fromQColor(qc);
                dirty_ = true;
                rebuildTable();
                table_->setCurrentCell(rowOfLayer(id), kColColor);
            }
        });
    }
    menu.addSeparator();
    auto* customAct = menu.addAction(QStringLiteral("Wybierz kolor..."));
    connect(customAct, &QAction::triggered, this, [this, id]() {
        const auto it = std::find_if(layers_.begin(), layers_.end(), [id](const auto& l) {
            return l.id == id;
        });
        if (it == layers_.end()) {
            return;
        }
        const QColor chosen = QColorDialog::getColor(
            toQColor(it->color),
            this,
            QStringLiteral("Wybierz kolor warstwy")
        );
        if (chosen.isValid()) {
            it->color = fromQColor(chosen);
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

void LayerManagerDialog::applyChanges() {
    if (!dirty_) {
        return;
    }
    if (onApply_) {
        onApply_(layers_, activeLayer_);
    }
    dirty_ = false;
    rebuildTable();
    showInfo(QStringLiteral("Zastosowano zmiany warstw."));
}

} // namespace opencad2d::ui
