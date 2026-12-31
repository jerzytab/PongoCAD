#include <pongocad/ui/MapPanel.hpp>

#include "DockTitle.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>

#include <QAction>
#include <QColorDialog>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

namespace model = core::model;

constexpr int kFoundRole = Qt::UserRole;

QToolButton* buttonOf(QAction* action, QWidget* parent) {
    auto* button = new QToolButton{parent};
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setIconSize({16, 16});
    return button;
}

QIcon colorIcon(const core::geometry::Rgb& rgb) {
    QPixmap out{14, 14};
    out.fill(Qt::transparent);
    QPainter painter{&out};
    painter.fillRect(QRect{1, 1, 12, 12}, QColor{rgb.r, rgb.g, rgb.b});
    return out;
}

QString stateOf(const MapStore::Reading& reading) {
    if (!reading.trouble.isEmpty()) {
        return tl("cannot be read");
    }
    return reading.map ? programLocale().toString(static_cast<qulonglong>(reading.map->features().size())) : tl("Loading...");
}

QString detailsOf(const model::MapLayer& layer, const MapStore::Reading& reading) {
    QStringList out{QDir::toNativeSeparators(QString::fromStdString(layer.file))};
    if (!layer.table.empty()) {
        out << tl("Layer in the file: %1").arg(QString::fromStdString(layer.table));
    }
    if (!reading.trouble.isEmpty()) {
        out << reading.trouble;
    } else if (reading.map && reading.map->leftOut() > 0) {
        out << tl("Objects that could not be read: %1").arg(reading.map->leftOut());
    }
    return out.join(QLatin1Char{'\n'});
}

QString shownValue(const model::DataField& field, const std::string& value) {
    if (field.kind == model::DataKind::Flag && !value.empty()) {
        return value == model::kDataYes ? tl("Yes") : tl("No");
    }
    return QString::fromStdString(value);
}

/// The first of its values that tells one from another.
QString titleOf(const FoundFeature& found) {
    const auto& values = found.map->features()[found.index].values;
    const auto told = std::ranges::find_if(values, [](const std::string& value) { return !value.empty(); });
    const auto layer = QString::fromStdString(found.layer);
    return told != values.end() ? QStringLiteral("%1: %2").arg(layer, QString::fromStdString(*told)) : layer;
}

} // namespace

MapPanel::MapPanel(Actions actions, QWidget* parent) : QDockWidget{tl("Map"), parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("MapPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto* splitter = new QSplitter{Qt::Vertical, this};
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(createLayers());
    splitter->addWidget(createFound());
    setWidget(splitter);
    setMinimumWidth(260);
    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) {
            refresh();
        } else if (isHidden()) {
            actions_.mark(nullptr);
        }
    });
    connect(&MapStore::instance(), &MapStore::loaded, this, &MapPanel::refresh);
    updateActions();
}

QAction* MapPanel::add(int icon, const QString& text, const char* name, std::function<void()> run) {
    auto* action = new QAction{CadIcons::icon(static_cast<CadIconId>(icon), 16), text, this};
    action->setObjectName(QLatin1String{name});
    connect(action, &QAction::triggered, this, [run = std::move(run)] { run(); });
    return action;
}

QWidget* MapPanel::createLayers() {
    auto* side = new QWidget{this};
    auto* layout = new QVBoxLayout{side};
    layout->setContentsMargins(8, 6, 8, 4);
    layout->setSpacing(6);
    const auto command = [this](CadIconId icon, const QString& text, const char* name) {
        return add(static_cast<int>(icon), text, name, [this, name] { actions_.run(name); });
    };
    const std::vector<QAction*> always{
        command(CadIconId::MapAdd, tl("Add Map Files..."), "MAPADD"),
        command(CadIconId::MapArea, tl("Project Area"), "MAPAREA"),
        command(CadIconId::MapIdentify, tl("Identify Objects"), "MAPIDENTIFY"),
        command(CadIconId::MapTake, tl("Take into the Drawing"), "MAPTAKE"),
        command(CadIconId::MapExport, tl("Export to a Map File..."), "MAPEXPORT"),
        command(CadIconId::MapSystem, tl("Coordinate System..."), "MAPSYSTEM"),
        command(CadIconId::MapConvert, tl("Convert to Another System..."), "MAPCONVERT"),
    };
    auto* top = new QHBoxLayout;
    top->setSpacing(2);
    for (auto* action : always) {
        top->addWidget(buttonOf(action, side));
    }
    top->addStretch(1);
    layout->addLayout(top);

    system_ = new QLabel{side};
    system_->setObjectName(QStringLiteral("mapSystem"));
    system_->setTextFormat(Qt::PlainText);
    system_->setWordWrap(true);
    layout->addWidget(system_);

    layers_ = new QTreeWidget{side};
    layers_->setObjectName(QStringLiteral("mapLayers"));
    layers_->setHeaderLabels({tl("Layer"), tl("Objects")});
    layers_->setRootIsDecorated(false);
    layers_->header()->setStretchLastSection(false);
    layers_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    layers_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layers_->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::DoubleClicked);
    layout->addWidget(layers_, 1);

    auto* zoom = command(CadIconId::ZoomExtents, tl("Zoom to Layer"), "MAPZOOM");
    auto* fields = command(CadIconId::MapFields, tl("Fields as a Data Set"), "MAPFIELDS");
    auto* color = add(static_cast<int>(CadIconId::ColorWheel), tl("Color..."), "mapColor", [this] { chooseColor(); });
    auto* again = add(static_cast<int>(CadIconId::Redraw), tl("Read the File Again"), "mapAgain", [this] {
        if (const auto at = chosenLayer()) {
            MapStore::instance().forget(QString::fromStdString(document_->mapContents().layers[*at].file));
        }
    });
    auto* remove = add(static_cast<int>(CadIconId::ModErase), tl("Remove Layer"), "mapRemove", [this] { removeChosen(); });
    up_ = new QAction{tl("Move Up"), this};
    down_ = new QAction{tl("Move Down"), this};
    connect(up_, &QAction::triggered, this, [this] { moveChosen(-1); });
    connect(down_, &QAction::triggered, this, [this] { moveChosen(1); });
    layerActions_ = {zoom, fields, color, again, remove};
    auto* row = new QHBoxLayout;
    row->setSpacing(2);
    for (auto* action : layerActions_) {
        row->addWidget(buttonOf(action, side));
    }
    row->addStretch(1);
    layout->addLayout(row);
    layers_->setContextMenuPolicy(Qt::ActionsContextMenu);
    layers_->addActions({zoom, fields, color, up_, down_, again, remove});

    connect(layers_, &QTreeWidget::itemChanged, this, &MapPanel::layerEdited);
    connect(layers_, &QTreeWidget::itemSelectionChanged, this, &MapPanel::updateActions);
    return side;
}

QWidget* MapPanel::createFound() {
    auto* side = new QWidget{this};
    auto* layout = new QVBoxLayout{side};
    layout->setContentsMargins(8, 4, 8, 8);
    layout->setSpacing(6);
    foundTitle_ = new QLabel{side};
    foundTitle_->setObjectName(QStringLiteral("mapFoundTitle"));
    foundTitle_->setWordWrap(true);
    layout->addWidget(foundTitle_);
    values_ = new QTreeWidget{side};
    values_->setObjectName(QStringLiteral("mapFound"));
    values_->setHeaderLabels({tl("Field"), tl("Value")});
    values_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    layout->addWidget(values_, 1);
    takeFound_ = add(static_cast<int>(CadIconId::MapTake), tl("Take This Object into the Drawing"), "mapTakeFound", [this] {
        if (const auto at = chosenFound()) {
            actions_.take({FoundFeature{found_[*at]}});
        }
    });
    auto* take = buttonOf(takeFound_, side);
    take->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    layout->addWidget(take);
    connect(values_, &QTreeWidget::itemSelectionChanged, this, &MapPanel::foundChosen);
    showFound({});
    return side;
}

void MapPanel::setDrawing(const model::Document* document) {
    const bool other = document != document_;
    document_ = document;
    if (other) {
        showFound({});
    }
    refresh();
}

void MapPanel::refresh() {
    if (document_ == nullptr || isHidden()) { // the files are read only when somebody looks
        if (document_ == nullptr) {
            layers_->clear();
            updateActions();
        }
        return;
    }
    const auto& contents = document_->mapContents();
    const auto& system = document_->coordinateSystem();
    if (contents.layers != shown_.layers || system.code != shownSystem_) {
        showFound({}); // it lies elsewhere now, or is no longer there
    }
    shown_ = contents;
    shownSystem_ = system.code;
    system_->setText(tl("Coordinate system: %1").arg(system.isSet() ? coordinateSystemName(system) : tl("none")));

    const QSignalBlocker quiet{layers_};
    const auto chosen = chosenLayer();
    while (layers_->topLevelItemCount() > static_cast<int>(contents.layers.size())) {
        delete layers_->takeTopLevelItem(layers_->topLevelItemCount() - 1);
    }
    for (std::size_t i = 0; i < contents.layers.size(); ++i) {
        const auto& layer = contents.layers[i];
        auto* row = layers_->topLevelItem(static_cast<int>(i));
        if (row == nullptr) {
            row = new QTreeWidgetItem{layers_};
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
        }
        // A hidden one is not read only to be counted.
        const auto reading = layer.visible ? MapStore::instance().map({*document_, layer}) : MapStore::Reading{};
        row->setText(0, QString::fromStdString(layer.name));
        row->setIcon(0, colorIcon(layer.color));
        row->setCheckState(0, layer.visible ? Qt::Checked : Qt::Unchecked);
        row->setText(1, layer.visible ? stateOf(reading) : tl("hidden"));
        for (int column = 0; column < 2; ++column) {
            row->setToolTip(column, detailsOf(layer, reading));
        }
    }
    if (layers_->topLevelItemCount() > 0 && !chosen) {
        layers_->setCurrentItem(layers_->topLevelItem(0));
    }
    updateActions();
}

std::optional<std::size_t> MapPanel::chosenLayer() const {
    const auto rows = layers_->selectedItems();
    if (document_ == nullptr || rows.isEmpty()) {
        return std::nullopt;
    }
    const auto at = static_cast<std::size_t>(layers_->indexOfTopLevelItem(rows.front()));
    return at < document_->mapContents().layers.size() ? std::optional{at} : std::nullopt;
}

void MapPanel::updateActions() {
    const auto at = chosenLayer();
    for (auto* action : layerActions_) {
        action->setEnabled(at.has_value());
    }
    up_->setEnabled(at && *at > 0);
    down_->setEnabled(at && *at + 1 < document_->mapContents().layers.size());
}

void MapPanel::changeChosen(const std::function<void(model::MapLayer&)>& edit) {
    if (const auto at = chosenLayer()) {
        auto contents = document_->mapContents();
        edit(contents.layers[*at]);
        actions_.change(std::move(contents));
    }
}

void MapPanel::layerEdited(QTreeWidgetItem* row, int column) {
    const auto at = static_cast<std::size_t>(layers_->indexOfTopLevelItem(row));
    if (document_ == nullptr || column != 0 || at >= document_->mapContents().layers.size()) {
        refresh();
        return;
    }
    auto contents = document_->mapContents();
    auto& layer = contents.layers[at];
    layer.visible = row->checkState(0) == Qt::Checked;
    if (const auto name = row->text(0).simplified(); model::isValidDataName(name.toStdString())) {
        layer.name = name.toStdString();
    }
    if (layer == document_->mapContents().layers[at]) {
        refresh();
        return;
    }
    // The rows change with the drawing, which the list is not ready for in the middle of editing.
    QMetaObject::invokeMethod(this, [this, contents = std::move(contents)] { actions_.change(contents); }, Qt::QueuedConnection);
}

void MapPanel::removeChosen() {
    if (const auto at = chosenLayer()) {
        auto contents = document_->mapContents();
        contents.layers.erase(contents.layers.begin() + static_cast<std::ptrdiff_t>(*at));
        actions_.change(std::move(contents));
    }
}

void MapPanel::moveChosen(int by) {
    const auto at = chosenLayer();
    if (!at) {
        return;
    }
    auto contents = document_->mapContents();
    const auto to = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(*at) + by);
    std::swap(contents.layers[*at], contents.layers[to]);
    actions_.change(std::move(contents));
    layers_->setCurrentItem(layers_->topLevelItem(static_cast<int>(to)));
}

void MapPanel::chooseColor() {
    const auto at = chosenLayer();
    if (!at) {
        return;
    }
    const auto now = document_->mapContents().layers[*at].color;
    const auto color = QColorDialog::getColor({now.r, now.g, now.b}, this, tl("Color of the Layer"));
    if (color.isValid()) {
        changeChosen([&](model::MapLayer& layer) {
            const auto part = [](int value) { return static_cast<std::uint8_t>(value); };
            layer.color = {part(color.red()), part(color.green()), part(color.blue())};
        });
    }
}

void MapPanel::showFound(std::vector<FoundFeature> found) {
    found_ = std::move(found);
    const QSignalBlocker quiet{values_};
    values_->clear();
    for (std::size_t i = 0; i < found_.size(); ++i) {
        const auto& one = found_[i];
        const auto& feature = one.map->features()[one.index];
        auto* row = new QTreeWidgetItem{values_, {titleOf(one)}};
        row->setData(0, kFoundRole, static_cast<qulonglong>(i));
        row->setFirstColumnSpanned(true);
        for (std::size_t k = 0; k < one.map->fields().size() && k < feature.values.size(); ++k) {
            const auto& field = one.map->fields()[k];
            new QTreeWidgetItem{row, {QString::fromStdString(field.name), shownValue(field, feature.values[k])}};
        }
        row->setExpanded(i == 0);
    }
    foundTitle_->setText(found_.empty() ? tl("Identify shows here what is known about an object of a map.") : tl("Objects found: %1").arg(found_.size()));
    if (!found_.empty()) {
        values_->setCurrentItem(values_->topLevelItem(0));
    }
    foundChosen();
}

std::optional<std::size_t> MapPanel::chosenFound() const {
    const auto rows = values_->selectedItems();
    if (rows.isEmpty()) {
        return std::nullopt;
    }
    const auto* row = rows.front()->parent() != nullptr ? rows.front()->parent() : rows.front();
    return static_cast<std::size_t>(row->data(0, kFoundRole).toULongLong());
}

void MapPanel::foundChosen() {
    const auto at = chosenFound();
    if (takeFound_ != nullptr) {
        takeFound_->setEnabled(at.has_value());
    }
    actions_.mark(at ? &found_[*at] : nullptr);
}

} // namespace pongocad::ui
